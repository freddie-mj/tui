"""Keeps a local copy of your Google calendars, and sends back changes made to them.

Which ones, and their colours, are whatever is ticked at the side of Google Calendar.

Run once:  python3 calendar_sync.py login client_secret.json
Then:      python3 calendar_sync.py sync

The app starts `sync` in the background and reads the one line it prints:

    synced <unix time> <waiting>    partly <unix time> <waiting>
    offline 0 <waiting>    signin 0 <waiting>    failed 0 <waiting>

where <waiting> is how many local changes Google doesn't have yet. It is partly instead of synced
if some calendars couldn't be fetched. Anything else goes to stderr.

To change an event, write it to the events table, described at EVENTS, and run `sync` again.
"""
import base64
import contextlib
import datetime
import fcntl
import hashlib
import http.client
import http.server
import json
import os
import secrets
import sqlite3
import sys
import time
import traceback
import urllib.error
import urllib.parse
import urllib.request
import webbrowser
from pathlib import Path

API = "https://www.googleapis.com/calendar/v3"
AUTH_URL = "https://accounts.google.com/o/oauth2/v2/auth"
TOKEN_URL = "https://oauth2.googleapis.com/token"
SCOPES = ("https://www.googleapis.com/auth/calendar.events",
          "https://www.googleapis.com/auth/calendar.calendarlist.readonly")

TIMEOUT_S = 10
LOGIN_TIMEOUT_S = 300
DAY_S = 86400
# A series can repeat for ever, so only this much is fetched. Google can't move the window of an
# existing sync token, so now and then everything is fetched again to bring it up to date.
PAST_S, FUTURE_S = 365 * DAY_S, 730 * DAY_S
REFETCH_S = 30 * DAY_S

# Your main calendar goes by this name rather than its id, which Google accepts too.
PRIMARY = "primary"

# To add an event, insert it with id = new_id() and no etag. To edit one, change its fields.
# To delete one, set deleted = 1. Each time, also set pending = 1 and edited = now in milliseconds.
# Never clear pending or touch etag or the google_ columns: this file does that once Google has the change.
# Only do this in calendars that are writable.
VERSION = 3
EVENTS = """
CREATE TABLE events (
    calendar TEXT NOT NULL DEFAULT 'primary',
    id TEXT NOT NULL,                  -- the same event can be in several calendars
    uid TEXT,                          -- the same for every copy, and every occurrence of a series
    title TEXT NOT NULL,
    place TEXT NOT NULL DEFAULT '',
    all_day INTEGER NOT NULL,          -- start and end are days since 1970 if 1, unix seconds if 0
    start INTEGER NOT NULL,
    end INTEGER NOT NULL,              -- the first day or second after it
    series TEXT,                       -- the repeating event this is one occurrence of
    etag TEXT,                         -- Google's name for the version we last saw
    pending INTEGER NOT NULL DEFAULT 0,
    deleted INTEGER NOT NULL DEFAULT 0,
    edited INTEGER NOT NULL DEFAULT 0,
    google_title TEXT,                 -- these are as Google last sent them, so that only what has
    google_place TEXT,                 -- changed here is sent back. All are null if it never has
    google_all_day INTEGER,
    google_start INTEGER,
    google_end INTEGER,
    PRIMARY KEY (calendar, id)
)"""
# What is compared and sent as one. A start means nothing without its end.
PARTS = {"title": ("title",), "place": ("place",), "time": ("all_day", "start", "end")}
FIELDS = [field for fields in PARTS.values() for field in fields]
CALENDARS = """
CREATE TABLE calendars (
    id TEXT PRIMARY KEY,
    name TEXT NOT NULL,
    colour INTEGER,                    -- 0xRRGGBB
    writable INTEGER NOT NULL,
    shown INTEGER NOT NULL,            -- only these have events here
    token TEXT,                        -- asks for what has changed since the last fetch
    fetched_all INTEGER                -- when everything was last fetched
)"""


class Offline(Exception):
    """Google can't be reached, or asked us to slow down. Worth trying again later."""


class SignInNeeded(Exception):
    pass


class Refused(Exception):
    def __init__(self, status, reason):
        super().__init__("%s %s" % (status, reason))
        self.status, self.reason = status, reason


# ---- Files ----

def data_dir():
    base = os.environ.get("XDG_DATA_HOME", "")
    path = (Path(base) if base.startswith("/") else Path.home() / ".local/share") / "tui"
    path.mkdir(mode=0o700, parents=True, exist_ok=True)
    return path


def load_account():
    try:
        return json.loads((data_dir() / "google.json").read_text())
    except FileNotFoundError:
        raise SignInNeeded("not signed in yet") from None


def save_account(account):
    path = data_dir() / "google.json"
    fresh = path.with_suffix(".new")
    fresh.unlink(missing_ok=True)
    with open(os.open(fresh, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "w") as file:
        json.dump(account, file)
    fresh.replace(path)


@contextlib.contextmanager
def only_one():
    """Two copies of the app may be open, but only one sync runs at a time."""
    with open(data_dir() / "calendar.lock", "w") as file:
        fcntl.flock(file, fcntl.LOCK_EX)
        yield


def open_db():
    db = sqlite3.connect(data_dir() / "calendar.db", timeout=10, isolation_level=None)
    db.row_factory = sqlite3.Row
    db.execute("PRAGMA journal_mode = WAL")  # so the app can read while this writes
    with transaction(db):
        version = db.execute("PRAGMA user_version").fetchone()[0]
        if version < 2:
            # version 1 only had the main calendar, and didn't number itself
            old = db.execute("SELECT 1 FROM sqlite_master WHERE name = 'events'").fetchone()
            if old:
                db.execute("ALTER TABLE events RENAME TO old")
            db.execute(EVENTS)
            db.execute(CALENDARS)
            if old:
                same = "id, title, place, all_day, start, end, series, etag, pending, deleted, edited"
                db.execute("INSERT INTO events (%s) SELECT %s FROM old" % (same, same))
                db.execute("DROP TABLE old")
                db.execute("DROP TABLE sync")
        if version == 2:
            for field in FIELDS:
                kind = "TEXT" if field in ("title", "place") else "INTEGER"
                db.execute("ALTER TABLE events ADD COLUMN google_%s %s" % (field, kind))
        if version < 3:
            # what Google had before a change that is still waiting was never written down
            db.execute("UPDATE events SET %s WHERE NOT pending" % ", ".join("google_%s = %s" % (f, f) for f in FIELDS))
        if version < VERSION:
            db.execute("PRAGMA user_version = %d" % VERSION)
    return db


@contextlib.contextmanager
def transaction(db):
    db.execute("BEGIN IMMEDIATE")
    try:
        yield
    except BaseException:
        db.execute("ROLLBACK")
        raise
    db.execute("COMMIT")


# ---- Google ----

def http_json(request):
    try:
        with urllib.request.urlopen(request, timeout=TIMEOUT_S) as response:
            body = response.read()
    except urllib.error.HTTPError as error:
        try:
            details = json.loads(error.read())["error"]
            reason = details if isinstance(details, str) else details["errors"][0]["reason"]
        except (ValueError, LookupError, TypeError, OSError, http.client.HTTPException):
            reason = error.reason
        if error.code == 429 or error.code >= 500 or reason in ("rateLimitExceeded", "userRateLimitExceeded"):
            raise Offline("%s %s" % (error.code, reason)) from None
        raise Refused(error.code, reason) from None
    except (OSError, http.client.HTTPException) as error:
        raise Offline(str(error)) from None
    return json.loads(body) if body else {}


def ask_for_token(account, **fields):
    form = {"client_id": account["client_id"], "client_secret": account["client_secret"], **fields}
    answer = http_json(urllib.request.Request(TOKEN_URL, urllib.parse.urlencode(form).encode()))
    account["access_token"] = answer["access_token"]
    account["expires"] = time.time() + answer["expires_in"] - 60
    account["refresh_token"] = answer.get("refresh_token", account.get("refresh_token"))
    return answer


class Google:
    def __init__(self, account):
        self.account = account

    def refresh(self):
        try:
            ask_for_token(self.account, grant_type="refresh_token", refresh_token=self.account["refresh_token"])
        except Refused as error:
            raise SignInNeeded(str(error)) from None
        save_account(self.account)

    def call(self, method, path, query=None, body=None, etag=None):
        url = API + path
        if query:
            url += "?" + urllib.parse.urlencode(query)
        data = None if body is None else json.dumps(body).encode()
        if self.account["expires"] < time.time():
            self.refresh()
        for last_try in (False, True):
            request = urllib.request.Request(url, data, method=method)
            request.add_header("Authorization", "Bearer " + self.account["access_token"])
            if data is not None:
                request.add_header("Content-Type", "application/json")
            if etag:
                request.add_header("If-Match", etag)  # refused with 412 if it changed since
            try:
                return http_json(request)
            except Refused as error:
                if error.reason == "insufficientPermissions" or (error.status == 401 and last_try):
                    raise SignInNeeded(str(error)) from None
                if error.status != 401:
                    raise
            self.refresh()

    def list(self, path, fields, **query):
        """Every page of a list, and the token that asks for what changes after it."""
        query["fields"] = "nextPageToken,nextSyncToken,items(%s)" % fields
        items = []
        while True:
            page = self.call("GET", path, query)
            items += page.get("items", [])
            if "nextPageToken" not in page:
                return items, page.get("nextSyncToken")
            query["pageToken"] = page["nextPageToken"]



# ---- Events ----

def path_to(calendar, event_id=None):
    path = "/calendars/%s/events" % urllib.parse.quote(calendar, safe="")
    return path if event_id is None else path + "/" + urllib.parse.quote(event_id, safe="")


def new_id():
    """Choosing the id here means that sending an event twice can't make two of it."""
    return secrets.token_hex(16)


def from_stamp(text):
    return datetime.datetime.fromisoformat(text.replace("Z", "+00:00")).timestamp()


def to_stamp(seconds):
    return datetime.datetime.fromtimestamp(seconds, datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


EPOCH = datetime.date(1970, 1, 1)


def from_google_time(when):
    if "date" in when:
        return (datetime.date.fromisoformat(when["date"]) - EPOCH).days
    return int(from_stamp(when["dateTime"]))


def to_google_time(all_day, value):
    # the nulls clear what was there if an event changes between all day and timed
    if all_day:
        return {"date": (EPOCH + datetime.timedelta(days=value)).isoformat(), "dateTime": None, "timeZone": None}
    return {"dateTime": to_stamp(value), "date": None}


def to_google(row, parts=tuple(PARTS)):
    body = {}
    if "title" in parts:
        body["summary"] = row["title"]
    if "place" in parts:
        body["location"] = row["place"]
    if "time" in parts:
        body["start"] = to_google_time(row["all_day"], row["start"])
        body["end"] = to_google_time(row["all_day"], row["end"])
    return body


def from_google(item):
    return {"title": item.get("summary", ""), "place": item.get("location", ""), "all_day": int("date" in item["start"]),
            "start": from_google_time(item["start"]), "end": from_google_time(item["end"])}


def differs(part, one, two):
    return any(one[field] != two[field] for field in PARTS[part])


def as_google_had_it(row):
    return {field: row["google_" + field] for field in FIELDS}


def store(db, calendar, item):
    """Makes the local copy match Google's."""
    if item["status"] == "cancelled":
        db.execute("DELETE FROM events WHERE calendar = ? AND id = ?", (calendar, item["id"]))
        return
    fields = from_google(item)
    row = {"calendar": calendar, "id": item["id"], "uid": item.get("iCalUID"), "series": item.get("recurringEventId"),
           "etag": item["etag"], **fields, **{"google_" + field: value for field, value in fields.items()}}
    db.execute("INSERT OR REPLACE INTO events (%s) VALUES (%s)" % (", ".join(row), ", ".join(":" + name for name in row)), row)


# ---- Sending ----

def settle(db, row, item):
    """Google has answered about row. If the app has changed it again since, keep that change for
    next time, and take the rest from Google."""
    with transaction(db):
        now = db.execute("SELECT * FROM events WHERE calendar = ? AND id = ?", (row["calendar"], row["id"])).fetchone()
        if now["edited"] == row["edited"]:
            store(db, row["calendar"], item)
        elif item["status"] != "cancelled":  # if it is, the old etag makes send() look at it again
            theirs = from_google(item)
            new = {"etag": item["etag"], **{"google_" + field: value for field, value in theirs.items()}}
            for part, fields in PARTS.items():
                if not differs(part, now, row):
                    new.update({field: theirs[field] for field in fields})
            db.execute("UPDATE events SET %s WHERE calendar = :calendar AND id = :id" % ", ".join("%s = :%s" % (n, n) for n in new),
                       {**new, "calendar": row["calendar"], "id": row["id"]})


def forget(db, row):
    db.execute("DELETE FROM events WHERE calendar = ? AND id = ? AND edited = ?",
               (row["calendar"], row["id"], row["edited"]))


def add(db, google, row):
    body = to_google(row)
    for end in ("start", "end"):
        body[end] = {key: value for key, value in body[end].items() if value is not None}
    settle(db, row, google.call("POST", path_to(row["calendar"]), body={"id": row["id"], **body}))


def change(db, google, row, etag, parts, revive=False):
    path = path_to(row["calendar"], row["id"])
    if not row["deleted"]:
        body = to_google(row, parts)
        if revive:
            body["status"] = "confirmed"
        # with nothing to send, it was changed and then changed back
        settle(db, row, google.call("PATCH", path, body=body, etag=etag) if body else google.call("GET", path))
        return
    if row["series"]:
        google.call("PATCH", path, body={"status": "cancelled"}, etag=etag)  # only this occurrence
    else:
        google.call("DELETE", path, etag=etag)
    forget(db, row)


def send(db, google, row):
    adding = row["etag"] is None and not row["deleted"]
    before = as_google_had_it(row)
    changed = [part for part in PARTS if differs(part, row, before)]
    try:
        if adding:
            add(db, google, row)
        else:
            change(db, google, row, row["etag"], changed)
        return
    except Refused as error:
        # 409: an earlier run added it but stopped before hearing back. 412: it changed there too.
        if error.status not in (404, 409, 410, 412) or (adding and error.status != 409):
            raise

    try:
        theirs = google.call("GET", path_to(row["calendar"], row["id"]))
    except Refused as error:
        if error.status not in (404, 410):
            raise
        theirs = None

    if theirs is None and not row["deleted"]:
        # Google has no trace of it, so there is nothing to compare with. Keep the edit, as a new event.
        fresh = new_id()
        db.execute("UPDATE events SET id = ?, etag = NULL, series = NULL, uid = NULL, %s WHERE calendar = ? AND id = ?"
                   % ", ".join("google_%s = NULL" % field for field in FIELDS), (fresh, row["calendar"], row["id"]))
        add(db, google, db.execute("SELECT * FROM events WHERE id = ?", (fresh,)).fetchone())
        return
    if theirs is None or (row["deleted"] and theirs["status"] == "cancelled"):
        forget(db, row)
        return

    they_were_later = from_stamp(theirs["updated"]) * 1000 > row["edited"]
    if row["deleted"] or theirs["status"] == "cancelled":
        # one side deleted it, so there are no parts to choose between
        if they_were_later:
            settle(db, row, theirs)
        else:
            change(db, google, row, theirs["etag"], PARTS, revive=theirs["status"] == "cancelled")
        return
    if they_were_later:
        now = from_google(theirs)
        changed = [part for part in changed if not differs(part, now, before)]
    if changed:
        change(db, google, row, theirs["etag"], changed)
    else:
        settle(db, row, theirs)


def send_all(db, google):
    for row in db.execute("SELECT * FROM events WHERE pending").fetchall():
        try:
            send(db, google, row)
        except Refused as error:  # one that Google won't take shouldn't hold up the others
            print("Google refused %r: %s" % (row["title"], error), file=sys.stderr)


# ---- Fetching ----

def fetch_calendars(db, google):
    """Which calendars there are, and which of them to show."""
    items, _ = google.list("/users/me/calendarList",
                           "id,summary,summaryOverride,backgroundColor,selected,hidden,accessRole,primary",
                           showHidden="true", maxResults=250)
    rows = []
    for item in items:
        primary, role = item.get("primary", False), item["accessRole"]
        ticked = item.get("selected", False) and not item.get("hidden", False)
        colour = item.get("backgroundColor")
        rows.append({
            "id": PRIMARY if primary else item["id"],
            "name": item.get("summaryOverride") or item.get("summary", ""),
            "colour": int(colour.lstrip("#"), 16) if colour else None,
            "writable": role in ("owner", "writer", "writerWithoutPrivateAccess"),
            # new events go in the main one, so they would vanish if it weren't shown
            "shown": primary or (ticked and role != "freeBusyReader")})  # those have no titles
    with transaction(db):
        listed = {row["id"] for row in rows}
        for old in db.execute("SELECT id FROM calendars").fetchall():
            if old["id"] not in listed:
                db.execute("DELETE FROM calendars WHERE id = ?", (old["id"],))
        db.executemany("INSERT INTO calendars (id, name, colour, writable, shown)"
                       " VALUES (:id, :name, :colour, :writable, :shown) ON CONFLICT (id) DO UPDATE SET"
                       " name = :name, colour = :colour, writable = :writable, shown = :shown", rows)


def drop_unshown(db):
    """Clears out calendars that aren't shown any more, except for changes that still have to be sent."""
    with transaction(db):
        db.execute("DELETE FROM events WHERE NOT pending"
                   " AND calendar NOT IN (SELECT id FROM calendars WHERE shown)")
        db.execute("UPDATE calendars SET token = NULL, fetched_all = NULL WHERE NOT shown")


def fetch_events(db, google, calendar):
    now = int(time.time())
    name, token = calendar["id"], calendar["token"]

    def ask(**query):
        return google.list(path_to(name), "id,iCalUID,status,summary,location,start,end,etag,updated,recurringEventId",
                           singleEvents="true", maxResults=2500, **query)

    if token and now - calendar["fetched_all"] < REFETCH_S:
        try:
            items, token = ask(syncToken=token)
            everything = False
        except Refused as error:
            if error.status != 410:  # the token is too old, so start again
                raise
            token = None
    else:
        token = None
    if token is None:
        items, token = ask(timeMin=to_stamp(now - PAST_S), timeMax=to_stamp(now + FUTURE_S))
        everything = True

    # All at once, so stopping partway can't save the token without the events it stands for
    with transaction(db):
        # An event with a change waiting is left alone. Its etag is then out of date, so sending
        # the change gets a 412 and send() compares the two.
        pending = {row["id"] for row in db.execute("SELECT id FROM events WHERE pending AND calendar = ?", (name,))}
        if everything:
            # past the window only the app can have added it, so not being listed means nothing
            db.execute("DELETE FROM events WHERE calendar = ? AND NOT pending"
                       " AND CASE WHEN all_day THEN start * 86400 ELSE start END < ?", (name, now + FUTURE_S))
            db.execute("UPDATE calendars SET fetched_all = ? WHERE id = ?", (now, name))
        for item in items:
            if item["id"] not in pending:
                store(db, name, item)
        db.execute("UPDATE calendars SET token = ? WHERE id = ?", (token, name))


def fetch_all(db, google):
    """Returns whether every calendar could be fetched."""
    ok = True
    for calendar in db.execute("SELECT * FROM calendars WHERE shown").fetchall():
        try:
            fetch_events(db, google, calendar)
        except Refused as error:  # one that has gone wrong shouldn't hold up the others
            print("Couldn't fetch %r: %s" % (calendar["name"], error), file=sys.stderr)
            ok = False
    return ok



# ---- Commands ----

def sync():
    with only_one():
        db = open_db()
        when = 0
        try:
            google = Google(load_account())
            fetch_calendars(db, google)
            send_all(db, google)
            drop_unshown(db)
            state = "synced" if fetch_all(db, google) else "partly"
            when = int(time.time())
        except Offline as error:
            state = "offline"
            print("Can't reach Google: %s" % error, file=sys.stderr)
        except SignInNeeded as error:
            state = "signin"
            print("Run the login command: %s" % error, file=sys.stderr)
        except Exception:
            state = "failed"
            traceback.print_exc()
        waiting = db.execute("SELECT count(*) FROM events WHERE pending").fetchone()[0]
        db.close()
    return "%s %d %d" % (state, when, waiting)


def wait_for_code(server, state):
    """Serves the page that Google sends the browser back to, and returns what it was sent."""
    answer = {}

    class Handler(http.server.BaseHTTPRequestHandler):
        timeout = 5

        def do_GET(self):
            query = dict(urllib.parse.parse_qsl(urllib.parse.urlsplit(self.path).query))
            ours = secrets.compare_digest(query.get("state", "").encode(), state.encode())
            if ours:
                answer.update(query)
            self.send_response(200 if ours else 404)
            self.send_header("Content-Type", "text/plain")
            self.end_headers()
            self.wfile.write(b"You can close this and go back to the terminal." if ours else b"Not found")

        def log_message(self, *_):
            pass

    server.RequestHandlerClass = Handler
    server.timeout = 1
    give_up = time.monotonic() + LOGIN_TIMEOUT_S
    while not answer:
        if time.monotonic() > give_up:
            sys.exit("Gave up waiting for the browser")
        server.handle_request()
    return answer


def login(client_file=None):
    if client_file:
        client = json.loads(Path(client_file).read_text()).get("installed")
        if client is None:
            sys.exit("That isn't a client of the type \"Desktop app\"")
    else:
        try:
            client = load_account()
        except SignInNeeded:
            sys.exit("The first time, give the client file: calendar_sync.py login client_secret.json")
    account = {key: client[key] for key in ("client_id", "client_secret")}

    state, verifier = secrets.token_urlsafe(32), secrets.token_urlsafe(64)
    challenge = base64.urlsafe_b64encode(hashlib.sha256(verifier.encode()).digest()).rstrip(b"=").decode()
    with http.server.HTTPServer(("127.0.0.1", 0), None) as server:
        redirect = "http://127.0.0.1:%d" % server.server_port
        url = AUTH_URL + "?" + urllib.parse.urlencode({
            "client_id": account["client_id"], "redirect_uri": redirect, "response_type": "code",
            "scope": " ".join(SCOPES), "state": state, "code_challenge": challenge, "code_challenge_method": "S256",
            "access_type": "offline", "prompt": "consent"})
        print("Opening your browser. If nothing happens, go to:\n\n%s\n" % url, flush=True)
        webbrowser.open(url)
        answer = wait_for_code(server, state)
    if "code" not in answer:
        sys.exit("Google didn't sign you in: %s" % answer.get("error"))

    try:
        granted = ask_for_token(account, grant_type="authorization_code", code=answer["code"],
                                code_verifier=verifier, redirect_uri=redirect)
    except (Offline, Refused) as error:
        sys.exit("Google didn't sign you in: %s" % error)
    if not set(SCOPES) <= set(granted.get("scope", "").split()):
        sys.exit("Both kinds of calendar access need to be ticked. Please run this again.")

    with only_one():
        save_account(account)
        db = open_db()
        db.execute("DELETE FROM calendars")  # it may be a different account, so fetch everything
        db.close()
    print("Signed in.")


def main(arguments):
    os.umask(0o077)
    if arguments == ["sync"]:
        line = sync()
        try:
            print(line, flush=True)
        except BrokenPipeError:  # the app has quit, but the sync was still worth finishing
            os.dup2(os.open(os.devnull, os.O_WRONLY), sys.stdout.fileno())
    elif arguments[:1] == ["login"] and len(arguments) <= 2:
        login(*arguments[1:])
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main(sys.argv[1:])
