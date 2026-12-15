"""Runs the sync against a pretend Google. Run: python3 test_calendar_sync.py"""
import contextlib
import datetime
import http.server
import io
import json
import os
import tempfile
import threading
import time
import unittest
import urllib.parse
import urllib.request
import zoneinfo
from unittest import mock

import calendar_sync as cs


class FakeGoogle(http.server.ThreadingHTTPServer):
    def __init__(self):
        super().__init__(("127.0.0.1", 0), Handler)
        self.calendars = {}          # events and changes for each calendar, by id
        self.add_calendar("primary")
        self.listed = [{"id": "me@example.com", "summary": "Me", "primary": True, "selected": True,
                        "accessRole": "owner", "backgroundColor": "#0088aa"}]
        self.calls = []              # except for the list of calendars
        self.gone = set()            # calendars that give a 404
        self.broken = None           # a (status, reason) to give every API call
        self.refuse = set()          # titles that get a 403
        self.drop_reply_to = None    # do what this method asks, but hang up instead of answering
        self.before_reply = None     # called once, after a change but before answering
        self.oldest_token, self.page_size, self.dead_login, self.access = 0, 100, False, "good"
        self.scope = " ".join(cs.SCOPES)

    events = property(lambda self: self.calendars["primary"][0])
    changes = property(lambda self: self.calendars["primary"][1])

    def add_calendar(self, calendar, **listing):
        self.calendars[calendar] = ({}, [])
        if listing:
            self.listed.append({"id": calendar, "summary": calendar, "selected": True, "accessRole": "owner", **listing})
            return self.listed[-1]

    def put(self, event_id, updated=None, calendar="primary", **fields):
        events, changes = self.calendars[calendar]
        event = {"id": event_id, "iCalUID": event_id + "@google.com", "status": "confirmed", "start": {"dateTime": "2026-12-16T10:00:00Z"},
                 "end": {"dateTime": "2026-12-16T11:00:00Z"}, **events.get(event_id, {}), **fields}
        for end in ("start", "end"):
            event[end] = {k: v for k, v in event[end].items() if v is not None}
            if "timeZone" in event[end]:  # the real one always answers with an offset
                when = datetime.datetime.fromisoformat(event[end]["dateTime"])
                if when.tzinfo is None:
                    event[end]["dateTime"] = when.replace(tzinfo=zoneinfo.ZoneInfo(event[end]["timeZone"])).isoformat()
        changes.append(event_id)
        event["etag"] = '"%d"' % len(changes)
        event["updated"] = cs.to_stamp(updated if updated is not None else time.time() + 1)
        events[event_id] = event
        if "recurrence" in event and calendar == "primary":
            self.repeat(event, fields)
        return event

    def repeat(self, series, changed):
        """Does what the real one was seen to do in December 2026: a new title or place replaces those of every
        occurrence, and a new time gives them all new ids and undoes any moves and deletions."""
        zone = zoneinfo.ZoneInfo(series["start"]["timeZone"])
        start, end = (datetime.datetime.fromisoformat(series[e]["dateTime"]).replace(tzinfo=None) for e in ("start", "end"))
        old = {i: e for i, e in self.events.items() if e.get("recurringEventId") == series["id"]}
        ids = set()
        for week in range(series["weeks"]):
            times = [(when + datetime.timedelta(weeks=week)).replace(tzinfo=zone) for when in (start, end)]
            event_id = series["id"].split("_R")[0] + "_" + cs.to_short_stamp(times[0].timestamp())
            ids.add(event_id)
            fresh = event_id not in old or "start" in changed
            fields = {"iCalUID": series["iCalUID"], "recurringEventId": series["id"]}
            fields.update({name: series.get(name, "") for name in ("summary", "location") if fresh or name in changed})
            if fresh:
                fields["status"] = "confirmed"
                fields.update({e: {"dateTime": when.isoformat(), "timeZone": zone.key} for e, when in zip(("start", "end"), times)})
            self.put(event_id, **fields)
        for event_id in old.keys() - ids:
            self.put(event_id, status="cancelled")

    def put_series(self, weeks=4, start="2027-03-16T10:00:00", end="2027-03-16T11:00:00", zone="Europe/London", series="s", **fields):
        """Weekly, and by default the clocks change before the third."""
        self.put(series, **{"weeks": weeks, "recurrence": ["RRULE:FREQ=WEEKLY;COUNT=%d" % weeks], "summary": "old", "location": "",
                         "start": {"dateTime": start, "timeZone": zone}, "end": {"dateTime": end, "timeZone": zone}, **fields})


class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def reply(self, status, body=None):
        google = self.server
        if status < 300 and google.before_reply and self.command in ("PATCH", "DELETE"):
            hook, google.before_reply = google.before_reply, None
            hook()
        if status < 300 and google.drop_reply_to == self.command and self.path != "/token":
            self.close_connection = True
            return
        data = b"" if body is None else json.dumps(body).encode()
        self.send_response(status)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def refuse(self, status, reason):
        self.reply(status, {"error": {"errors": [{"reason": reason}]}})

    def handle_any(self):
        google = self.server
        raw = self.rfile.read(int(self.headers.get("Content-Length", 0)))
        if self.path == "/token":
            form = dict(urllib.parse.parse_qsl(raw.decode()))
            google.calls.append(("TOKEN", form))
            if google.dead_login:
                return self.reply(400, {"error": "invalid_grant"})
            google.access = "good"
            return self.reply(200, {"access_token": "good", "expires_in": 3600, "refresh_token": "r",
                                    "scope": google.scope})
        url = urllib.parse.urlsplit(self.path)
        query = dict(urllib.parse.parse_qsl(url.query))
        if url.path == "/users/me/calendarList":
            if google.broken:
                return self.refuse(*google.broken)
            if self.headers["Authorization"] != "Bearer " + google.access:
                return self.refuse(401, "authError")
            return self.reply(200, {"items": google.listed, "nextSyncToken": "unused"})
        _, _, calendar, _, *event_id = map(urllib.parse.unquote, url.path.split("/"))
        event_id = event_id[0] if event_id else ""
        events = google.calendars[calendar][0]
        body = json.loads(raw) if raw else {}
        google.calls.append((self.command, event_id, query or body))
        if google.broken:
            return self.refuse(*google.broken)
        if self.headers["Authorization"] != "Bearer " + google.access:
            return self.refuse(401, "authError")
        if calendar in google.gone:
            return self.refuse(404, "notFound")
        if self.command == "GET" and not event_id:
            return self.list(query, *google.calendars[calendar])
        if body.get("summary") in google.refuse:
            return self.refuse(403, "forbidden")
        if self.command == "POST":
            if body["id"] in events:
                return self.refuse(409, "duplicate")
            return self.reply(200, google.put(body.pop("id"), calendar=calendar, **body))
        event = events.get(event_id)
        if event is None:
            return self.refuse(404, "notFound")
        if self.command == "GET":
            return self.reply(200, event)
        if self.headers["If-Match"] not in (None, event["etag"]):
            return self.refuse(412, "conditionNotMet")
        if self.command == "DELETE":
            if event["status"] == "cancelled":
                return self.refuse(410, "deleted")
            google.put(event_id, calendar=calendar, status="cancelled")
            return self.reply(204)
        return self.reply(200, google.put(event_id, calendar=calendar, **body))

    do_GET = do_POST = do_PATCH = do_DELETE = handle_any

    def list(self, query, events, changes):
        google = self.server
        if "syncToken" in query:
            assert not {"timeMin", "timeMax"} & set(query)
            since = int(query["syncToken"])
            if since < google.oldest_token:
                return self.refuse(410, "fullSyncRequired")
            items = [events[i] for i in dict.fromkeys(changes[since:]) if "recurrence" not in events[i]]
        else:
            items = [e for e in events.values() if e["status"] != "cancelled" and "recurrence" not in e
                     and e["start"].get("dateTime", "0") < query["timeMax"]]
        at = int(query.get("pageToken", 0))
        page = {"items": items[at:at + google.page_size]}
        if at + google.page_size < len(items):
            page["nextPageToken"] = str(at + google.page_size)
        else:
            page["nextSyncToken"] = str(len(changes))
        self.reply(200, page)


class SyncTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.google = FakeGoogle()
        threading.Thread(target=self.google.serve_forever, kwargs={"poll_interval": .01}, daemon=True).start()
        self.addCleanup(self.google.server_close)
        self.addCleanup(self.google.shutdown)
        base = "http://127.0.0.1:%d" % self.google.server_port
        for patch in (mock.patch.dict(os.environ, XDG_DATA_HOME=folder.name),
                      mock.patch.multiple(cs, API=base, TOKEN_URL=base + "/token", TIMEOUT_S=2)):
            patch.start()
            self.addCleanup(patch.stop)
        cs.save_account({"client_id": "c", "client_secret": "s", "refresh_token": "r",
                         "access_token": "good", "expires": time.time() + 3600})
        self.db = cs.open_db()
        self.addCleanup(self.db.close)

    def sync(self, state="synced", waiting=0):
        with contextlib.redirect_stderr(io.StringIO()) as errors:
            line = cs.sync().split()
        self.assertEqual((line[0], int(line[2])), (state, waiting), errors.getvalue())

    def rows(self):
        return {row["id"]: dict(row) for row in self.db.execute("SELECT * FROM events")}

    def token(self, calendar="primary"):
        return self.db.execute("SELECT token FROM calendars WHERE id = ?", (calendar,)).fetchone()[0]

    def titles(self):
        return sorted(row["title"] for row in self.rows().values())

    def edit(self, event_id, when=None, **fields):
        fields.update(pending=1, edited=int((when or time.time()) * 1000))
        self.db.execute("UPDATE events SET %s WHERE id = ?" % ", ".join(k + " = ?" for k in fields),
                        (*fields.values(), event_id))

    def create(self, title="new", start=1797415200):
        event_id = cs.new_id()
        self.db.execute("INSERT INTO events (id, title, all_day, start, end, pending, edited) VALUES"
                        " (?, ?, 0, ?, ?, 1, ?)", (event_id, title, start, start + 3600, int(time.time() * 1000)))
        return event_id

    # ---- Fetching ----

    def test_fetches_all_pages_then_only_changes(self):
        self.google.page_size = 2
        for i in range(5):
            self.google.put("event%d" % i, summary="t%d" % i)
        self.sync()
        self.assertEqual(self.titles(), ["t0", "t1", "t2", "t3", "t4"])
        self.google.put("event1", summary="renamed")
        self.google.put("event2", status="cancelled")
        self.google.calls.clear()
        self.sync()
        self.assertEqual(self.titles(), ["renamed", "t0", "t3", "t4"])
        self.assertIn("syncToken", self.google.calls[0][2])

    def test_times(self):
        self.google.put("offset", start={"dateTime": "2026-12-16T10:00:00+02:00"},
                        end={"dateTime": "2026-12-16T11:30:00+02:00"})
        self.google.put("allday", start={"date": "1970-01-02"}, end={"date": "1970-01-04"})
        self.sync()
        rows = self.rows()
        want = int(datetime.datetime(2026, 12, 16, 8, tzinfo=datetime.timezone.utc).timestamp())
        self.assertEqual((rows["offset"]["start"], rows["offset"]["end"]), (want, want + 5400))
        self.assertEqual((rows["allday"]["all_day"], rows["allday"]["start"], rows["allday"]["end"]), (1, 1, 3))

    def test_expired_token_fetches_everything_and_keeps_edits(self):
        self.google.put("gone", summary="gone")
        self.google.put("kept", summary="kept")
        self.sync()
        del self.google.events["gone"]
        self.google.oldest_token = 99
        self.google.refuse.add("mine")
        self.edit("kept", title="mine")
        self.sync(waiting=1)
        self.assertEqual(self.titles(), ["mine"])

    def test_old_window_is_fetched_again_without_losing_far_events(self):
        far = self.create("far", int(time.time()) + cs.FUTURE_S + 999)
        self.sync()
        self.db.execute("UPDATE calendars SET fetched_all = fetched_all - ?", (cs.REFETCH_S + 1,))
        self.google.calls.clear()
        self.sync()
        self.assertIn("timeMin", self.google.calls[0][2])
        self.assertIn(far, self.rows())

    def test_interrupted_fetch_changes_nothing(self):
        self.google.put("event", summary="old")
        self.sync()
        token = self.token()
        self.google.put("event", summary="new")
        self.google.put("event2", summary="second")
        real = cs.store
        with mock.patch.object(cs, "store", side_effect=lambda db, c, i: real(db, c, i) if i["id"] == "event" else 1 / 0):
            self.sync("failed")
        self.assertEqual((self.titles(), self.token()), (["old"], token))
        self.sync()
        self.assertEqual(self.titles(), ["new", "second"])

    # ---- Sending ----

    def test_add_edit_delete(self):
        event_id = self.create()
        self.sync()
        self.assertEqual(self.google.events[event_id]["summary"], "new")
        self.edit(event_id, title="edited", all_day=1, start=20803, end=20804)
        self.sync()
        self.assertEqual(self.google.events[event_id]["start"], {"date": "2026-12-16"})
        self.edit(event_id, deleted=1)
        self.sync()
        self.assertEqual(self.google.events[event_id]["status"], "cancelled")
        self.assertEqual(self.rows(), {})

    def test_deleting_one_occurrence_leaves_the_series(self):
        self.google.put("series_1", summary="a", recurringEventId="series")
        self.google.put("series_2", summary="b", recurringEventId="series")
        self.sync()
        self.edit("series_1", deleted=1)
        self.google.calls.clear()
        self.sync()
        self.assertEqual(self.google.calls[0], ("PATCH", "series_1", {"status": "cancelled"}))
        self.assertEqual(self.titles(), ["b"])

    def test_lost_reply_does_not_add_twice(self):
        event_id = self.create()
        self.google.drop_reply_to = "POST"
        self.sync("offline", 1)
        self.google.drop_reply_to = None
        self.edit(event_id, when=time.time() + 60, title="edited meanwhile")
        self.sync()
        self.assertEqual([e["summary"] for e in self.google.events.values()], ["edited meanwhile"])

    def test_lost_replies_to_edit_and_delete(self):
        self.google.put("event", summary="old")
        self.sync()
        self.edit("event", title="mine")
        self.google.drop_reply_to = "PATCH"
        self.sync("offline", 1)
        self.google.drop_reply_to = None
        self.sync()
        self.assertEqual(self.titles(), ["mine"])
        self.edit("event", deleted=1)
        self.google.drop_reply_to = "DELETE"
        self.sync("offline", 1)
        self.google.drop_reply_to = None
        self.sync()
        self.assertEqual(self.rows(), {})

    def test_edit_made_while_sending_is_kept(self):
        self.google.put("event", summary="old")
        self.sync()
        self.edit("event", title="first")
        self.google.before_reply = lambda: self.edit_elsewhere("event", "second")
        self.sync(waiting=1)
        self.assertEqual(self.titles(), ["second"])
        self.sync()
        self.assertEqual(self.google.events["event"]["summary"], "second")

    def edit_elsewhere(self, event_id, title):
        db = cs.open_db()
        db.execute("UPDATE events SET title = ?, pending = 1, edited = ? WHERE id = ?",
                   (title, int((time.time() + 60) * 1000), event_id))
        db.close()

    def test_one_refusal_does_not_stop_the_rest(self):
        self.google.refuse.add("bad")
        self.create("bad")
        self.create("good")
        self.sync(waiting=1)
        self.assertEqual([e["summary"] for e in self.google.events.values()], ["good"])
        self.assertEqual(self.titles(), ["bad", "good"])

    # ---- Both sides changed ----

    def conflict(self, theirs_after, **mine):
        self.google.put("event", summary="old")
        self.sync()
        now = time.time()
        self.edit("event", when=now, **mine)
        return now + theirs_after

    def test_newer_edit_wins(self):
        for after, winner in ((-60, "mine"), (60, "theirs")):
            with self.subTest(winner):
                self.google.put("event", updated=self.conflict(after, title="mine"), summary="theirs")
                self.sync()
                self.assertEqual((self.titles(), self.google.events["event"]["summary"]), ([winner], winner))

    def test_changes_to_different_parts_are_both_kept(self):
        for after in (-60, 60):
            with self.subTest(after):
                self.google.put("event", start={"dateTime": "2026-12-16T10:00:00Z"}, location="")
                updated = self.conflict(after, start=1797422400, end=1797426000)
                self.google.put("event", updated=updated, summary="renamed", location="moved")
                self.google.calls.clear()
                self.sync()
                row = self.rows()["event"]
                self.assertEqual((row["title"], row["place"], row["start"], row["pending"]), ("renamed", "moved", 1797422400, 0))
                event = self.google.events["event"]
                self.assertEqual((event["summary"], event["start"]["dateTime"]), ("renamed", cs.to_stamp(1797422400)))
                sent = [body for method, _, body in self.google.calls if method == "PATCH"]
                self.assertTrue(all(set(body) == {"start", "end"} for body in sent), sent)

    def test_later_change_wins_only_where_both_changed(self):
        updated = self.conflict(60, title="mine", place="my place")
        self.google.put("event", updated=updated, summary="theirs")
        self.sync()
        event = self.google.events["event"]
        self.assertEqual((event["summary"], event["location"]), ("theirs", "my place"))
        self.assertEqual(self.titles(), ["theirs"])

    def test_changing_it_back_sends_nothing(self):
        self.google.put("event", updated=self.conflict(-60, title="old"), summary="theirs")
        self.google.calls.clear()
        self.sync()
        self.assertEqual({call[0] for call in self.google.calls}, {"GET"})
        self.assertEqual(self.titles(), ["theirs"])

    def test_edit_made_while_sending_keeps_their_other_changes(self):
        self.google.put("event", updated=self.conflict(-60, title="first"), location="their place")
        self.google.before_reply = lambda: self.edit_elsewhere("event", "second")
        self.sync(waiting=1)
        row = self.rows()["event"]
        self.assertEqual((row["title"], row["place"], row["google_title"]), ("second", "their place", "first"))
        self.google.calls.clear()
        self.sync()
        self.assertEqual(self.google.calls[0], ("PATCH", "event", {"summary": "second"}))

    def test_edit_against_their_delete(self):
        for after, left in ((-60, ["mine"]), (60, [])):
            with self.subTest(left):
                self.google.put("event", status="confirmed")
                self.google.put("event", updated=self.conflict(after, title="mine"), status="cancelled")
                self.sync()
                self.assertEqual(self.titles(), left)
                self.assertEqual(self.google.events["event"]["status"], "confirmed" if left else "cancelled")

    def test_delete_against_their_edit(self):
        for after, left in ((60, ["theirs"]), (-60, [])):
            with self.subTest(left):
                self.google.put("event", updated=self.conflict(after, deleted=1), summary="theirs")
                self.sync()
                self.assertEqual(self.titles(), left)

    def test_edit_to_an_event_google_has_forgotten(self):
        self.google.put("event", summary="old")
        self.sync()
        del self.google.events["event"]
        self.google.changes.clear()
        self.db.execute("UPDATE calendars SET token = '0'")
        self.edit("event", title="mine")
        self.sync()
        self.assertEqual(self.titles(), ["mine"])
        self.assertEqual([e["summary"] for e in self.google.events.values()], ["mine"])

    # ---- Whole series ----

    OLD = ["s_20270316T100000Z", "s_20270323T100000Z", "s_20270330T090000Z", "s_20270406T090000Z"]
    NEW = ["s_20270316T140000Z", "s_20270323T140000Z", "s_20270330T130000Z", "s_20270406T130000Z"]

    def start_series(self, **fields):
        self.google.put_series(**fields)
        self.sync()
        self.google.calls.clear()

    def edit_series(self, when=None, at=None, occurrence=OLD[0], **fields):
        """As the app does, with at for new times of day in London, as hours."""
        with contextlib.closing(cs.open_db()) as db:  # not self.db, as this may be called from another thread
            row = db.execute("SELECT * FROM events WHERE id = ?", (occurrence,)).fetchone()
        if at:
            midnight = datetime.datetime.fromtimestamp(row["google_start"], zoneinfo.ZoneInfo("Europe/London")).replace(hour=0, minute=0)
            fields["start"], fields["end"] = (int((midnight + datetime.timedelta(hours=hour)).timestamp()) for hour in at)
        fields.update({"google_" + name: row["google_" + name] for name in list(fields)})
        fields.update(calendar="primary", id=row["series"], edited=int((when or time.time()) * 1000))
        with contextlib.closing(cs.open_db()) as db:
            db.execute("INSERT INTO series (%s) VALUES (%s) ON CONFLICT DO UPDATE SET %s" % (
                ", ".join(fields), ", ".join(":" + name for name in fields), ", ".join("%s = :%s" % (n, n) for n in fields)), fields)

    def clocks(self):
        zone = zoneinfo.ZoneInfo("Europe/London")
        return [datetime.datetime.fromtimestamp(r["start"], zone).strftime("%d %H:%M") + datetime.datetime.fromtimestamp(r["end"], zone).strftime("-%H:%M")
                for r in sorted(self.rows().values(), key=lambda r: r["start"])]

    def sent(self):
        return [(event_id, body) for method, event_id, body in self.google.calls if method not in ("GET", "TOKEN")]

    def test_series_title_and_place(self):
        self.start_series()
        self.edit_series(title="new", place="there")
        self.sync()
        self.assertEqual(self.sent(), [("s", {"summary": "new", "location": "there"})])
        self.assertEqual({(r["title"], r["place"], r["google_title"]) for r in self.rows().values()}, {("new", "there", "new")})

    def test_series_time_is_the_same_after_the_clocks_change(self):
        self.start_series()
        for occurrence, hours, ids in ((self.OLD[0], (14, 15.5), self.NEW), (self.NEW[3], (10, 11), self.OLD)):
            with self.subTest(hours):
                self.edit_series(occurrence=occurrence, at=hours)  # from either side of the change
                self.sync()
                times = "%02d:00-%02d:%02d" % (hours[0], int(hours[1]), hours[1] % 1 * 60)
                self.assertEqual(self.clocks(), [day + " " + times for day in ("16", "23", "30", "06")])
                self.assertEqual(sorted(self.rows()), ids)
                self.assertEqual(self.google.events["s"]["start"], {"dateTime": "2027-03-16T%d:00:00+00:00" % hours[0], "timeZone": "Europe/London"})

    def test_series_time_keeps_its_own_zone(self):
        self.start_series(start="2027-03-09T10:00:00", end="2027-03-09T11:00:00", zone="America/New_York")  # they change on the 14th
        first = min(self.rows())
        self.edit_series(occurrence=first, at=(17, 18))  # from 15:00
        self.sync()
        self.assertEqual(self.google.events["s"]["start"], {"dateTime": "2027-03-09T12:00:00-05:00", "timeZone": "America/New_York"})
        self.assertEqual(self.clocks(), ["09 17:00-18:00", "16 16:00-17:00", "23 16:00-17:00", "30 17:00-18:00"])

    def test_series_time_that_is_another_day_in_its_zone_waits(self):
        self.start_series(start="2027-03-09T20:30:00", end="2027-03-09T21:30:00", zone="America/New_York")  # 01:30 the next day
        self.edit_series(occurrence=min(self.rows()), at=(9, 10))
        self.sync(waiting=1)
        self.assertEqual(self.sent(), [])

    def test_series_past_midnight(self):
        self.start_series()
        self.edit_series(at=(23, 25))
        self.sync()
        self.assertEqual(self.google.events["s"]["end"]["dateTime"], "2027-03-17T01:00:00+00:00")
        self.assertEqual(self.clocks()[2], "30 23:00-01:00")

    def test_series_keeps_its_last_day(self):
        ten, nine, two = datetime.time(10), datetime.time(9), datetime.time(14)
        zone = zoneinfo.ZoneInfo("Europe/London")
        for until, old, new, want in (("20270406T090000Z", ten, two, "20270406T130000Z"),   # ends with the last one
                                      ("20270406T085959Z", ten, nine, "20270406T075959Z"),  # ends just before the next
                                      ("20270406T225959Z", ten, two, "20270406T225959Z"),   # ends with the day
                                      ("20270406T090000Z", ten, nine, "20270406T090000Z")):
            with self.subTest(until=until, new=new):
                self.assertEqual(cs.keep_last("RRULE:FREQ=WEEKLY;UNTIL=%s;BYDAY=TU" % until, zone, old, new),
                                 "RRULE:FREQ=WEEKLY;UNTIL=%s;BYDAY=TU" % want)
        self.start_series(recurrence=["RRULE:FREQ=WEEKLY;UNTIL=20270406T090000Z"])
        self.edit_series(at=(14, 15))
        self.sync()
        self.assertEqual(self.google.events["s"]["recurrence"], ["RRULE:FREQ=WEEKLY;UNTIL=20270406T130000Z"])

    def test_series_changed_offline_then_one_of_it(self):
        self.start_series()
        self.edit_series(title="all", at=(14, 15))
        self.edit(self.OLD[1], title="one")
        self.edit(self.OLD[2], deleted=1)
        self.google.broken = (503, "backendError")
        self.sync("offline", 3)
        self.google.broken = None
        self.sync()
        rows = self.rows()
        self.assertEqual({i: r["title"] for i, r in rows.items()}, {self.NEW[0]: "all", self.NEW[1]: "one", self.NEW[3]: "all"})
        self.assertEqual(self.clocks(), ["16 14:00-15:00", "23 14:00-15:00", "06 14:00-15:00"])
        self.assertEqual(self.google.events[self.NEW[2]]["status"], "cancelled")
        self.assertEqual(self.google.events[self.NEW[1]]["summary"], "one")

    def test_putting_one_back_by_changing_all(self):
        self.google.put_series(updated=time.time() - 60)
        moved = {"start": {"dateTime": "2027-03-24T12:00:00Z"}, "end": {"dateTime": "2027-03-24T13:00:00Z"}}
        self.google.put(self.OLD[1], summary="odd", updated=time.time() - 60, **moved)
        self.sync()
        self.google.calls.clear()
        self.edit_series(occurrence=self.OLD[1], title="old", at=(10, 11))  # as the series already is
        self.sync()
        self.assertEqual([event_id for event_id, _ in self.sent()], [self.OLD[1]])
        event = self.google.events[self.OLD[1]]
        self.assertEqual((event["summary"], cs.from_google_time(event["start"])), ("old", cs.from_short_stamp("20270323T100000Z")))
        self.assertEqual(self.clocks(), ["16 10:00-11:00", "23 10:00-11:00", "30 10:00-11:00", "06 10:00-11:00"])

    def test_series_split_from_another(self):
        self.start_series(series="s_R20270316T100000")  # its occurrences are still named after the first one
        self.assertEqual(sorted(self.rows()), self.OLD)
        self.edit_series(at=(14, 15))
        self.edit(self.OLD[1], title="one")
        self.sync()
        self.assertEqual((sorted(self.rows()), self.titles()), (self.NEW, ["old", "old", "old", "one"]))
        self.assertEqual(self.google.events[self.NEW[1]]["summary"], "one")

    def test_one_of_a_series_waits_for_the_rest(self):
        self.start_series()
        self.google.refuse.add("all")
        self.edit_series(title="all")
        self.edit(self.OLD[1], title="one")
        self.sync(waiting=2)
        self.assertEqual([event_id for event_id, _ in self.sent()], ["s"])
        self.google.refuse.clear()
        self.sync()
        self.assertEqual(self.titles(), ["all", "all", "all", "one"])

    def test_series_changed_on_both_sides(self):
        for after, title in ((-60, "mine"), (60, "theirs")):
            with self.subTest(title):
                self.google.put_series(location="")
                self.sync()
                now = time.time()
                self.edit_series(when=now, title="mine", at=(14, 15))
                self.google.put("s", updated=now + after, summary="theirs", location="their place")
                self.sync()
                # the time only changed here and the place only there, so both are kept
                self.assertEqual({(r["title"], r["place"]) for r in self.rows().values()}, {(title, "their place")})
                self.assertEqual(self.clocks()[3], "06 14:00-15:00")
                self.edit_series(occurrence=self.NEW[0], at=(10, 11))
                self.sync()

    def test_later_series_time_in_google_wins(self):
        self.start_series()
        now = time.time()
        self.edit_series(when=now, title="mine", at=(14, 15))
        london = {"timeZone": "Europe/London"}
        self.google.put("s", updated=now + 60, start={"dateTime": "2027-03-16T09:00:00", **london}, end={"dateTime": "2027-03-16T10:00:00", **london})
        self.sync()
        self.assertEqual(self.clocks(), ["16 09:00-10:00", "23 09:00-10:00", "30 09:00-10:00", "06 09:00-10:00"])
        self.assertEqual(set(self.titles()), {"mine"})

    def test_lost_reply_to_a_series(self):
        self.start_series()
        self.edit_series(title="mine", at=(14, 15))
        self.google.drop_reply_to = "PATCH"
        self.sync("offline", 1)
        self.google.drop_reply_to = None
        self.google.calls.clear()
        self.sync()
        self.assertEqual(self.sent(), [])
        self.assertEqual((sorted(self.rows()), set(self.titles())), (self.NEW, {"mine"}))

    def test_series_changed_again_while_sending(self):
        self.start_series()
        self.edit_series(title="first", place="there", at=(14, 15))
        self.google.before_reply = lambda: self.edit_series(when=time.time() - 60, title="second", at=(16, 17))
        self.sync(waiting=1)
        self.google.calls.clear()
        self.sync()
        self.assertEqual([set(body) for _, body in self.sent()], [{"summary", "start", "end"}])
        self.assertEqual({(r["title"], r["place"]) for r in self.rows().values()}, {("second", "there")})
        self.assertEqual(self.clocks()[3], "06 16:00-17:00")

    def test_series_deleted_in_google(self):
        self.start_series()
        self.edit_series(title="mine")
        self.google.put("s", status="cancelled", weeks=0)
        self.sync()
        self.assertEqual((self.rows(), self.sent()), ({}, []))

    # ---- Several calendars ----

    def test_shows_what_is_ticked(self):
        for name, listing in (("ticked", {"summaryOverride": "Mine"}), ("unticked", {"selected": False}),
                              ("hidden", {"hidden": True}), ("busy", {"accessRole": "freeBusyReader"}),
                              ("en.uk#holiday@group", {"accessRole": "reader", "backgroundColor": "#ff0010"})):
            self.google.add_calendar(name, **listing)
            self.google.put("e", calendar=name, summary=name)
        self.google.put("e", summary="main")
        self.google.listed[0]["selected"] = False  # the main one shows whatever happens
        self.sync()
        self.assertEqual([r["title"] for r in self.db.execute("SELECT title FROM events ORDER BY title")],
                         ["en.uk#holiday@group", "main", "ticked"])
        calendars = {row["id"]: row for row in self.db.execute("SELECT * FROM calendars")}
        self.assertEqual(calendars["ticked"]["name"], "Mine")
        holidays = calendars["en.uk#holiday@group"]
        self.assertEqual((holidays["writable"], holidays["colour"]), (0, 0xff0010))
        self.assertEqual((calendars["primary"]["writable"], calendars["primary"]["colour"]), (1, 0x0088aa))

    def test_changes_go_to_their_own_calendar(self):
        self.google.add_calendar("work", accessRole="writer")
        self.google.put("e", summary="mine")
        self.google.put("e", calendar="work", summary="theirs")
        self.sync()
        self.db.execute("UPDATE events SET title = 'edited', pending = 1, edited = ? WHERE calendar = 'work'",
                        (int(time.time() * 1000),))
        self.sync()
        self.assertEqual(self.google.events["e"]["summary"], "mine")
        self.assertEqual(self.google.calendars["work"][0]["e"]["summary"], "edited")
        self.db.execute("UPDATE events SET deleted = 1, pending = 1 WHERE calendar = 'primary'")
        self.sync()
        self.assertEqual(self.google.calendars["work"][0]["e"]["status"], "confirmed")
        self.assertEqual(self.titles(), ["edited"])

    def test_unticking_sends_changes_then_clears_it(self):
        listing = self.google.add_calendar("work", accessRole="writer")
        self.google.put("e", calendar="work", summary="old")
        self.google.put("f", calendar="work", summary="other")
        self.sync()
        self.edit("e", title="edited")
        listing["selected"] = False
        self.google.refuse.add("edited")
        self.sync(waiting=1)
        self.assertEqual(self.titles(), ["edited"])
        self.google.refuse.clear()
        self.sync()
        self.assertEqual(self.google.calendars["work"][0]["e"]["summary"], "edited")
        self.assertEqual(self.titles(), [])
        listing["selected"] = True
        self.sync()
        self.assertEqual(self.titles(), ["edited", "other"])

    def test_change_to_a_calendar_that_has_gone_is_kept_until_deleted(self):
        self.google.add_calendar("work", accessRole="writer")
        self.google.put("e", calendar="work", summary="old")
        self.sync()
        self.edit("e", title="edited")
        del self.google.listed[1]
        self.google.gone.add("work")
        self.sync(waiting=1)
        (kept,) = self.rows()
        self.sync(waiting=1)
        self.assertEqual(list(self.rows()), [kept])
        self.edit(kept, deleted=1)
        self.sync()
        self.assertEqual(self.rows(), {})

    def test_one_calendar_failing_does_not_stop_the_rest(self):
        for name in ("a", "b"):
            self.google.add_calendar(name, accessRole="reader")
            self.google.put(name, calendar=name, summary=name)
        self.google.gone.add("a")
        self.sync("partly")
        self.assertEqual(self.titles(), ["b"])
        self.google.gone.clear()
        self.sync()
        self.assertEqual(self.titles(), ["a", "b"])

    def test_upgrade_keeps_changes(self):
        self.google.put("e", summary="old")
        self.google.put("f", summary="other")
        self.db.executescript("""
            DROP TABLE events; DROP TABLE calendars; DROP TABLE series; PRAGMA user_version = 0;
            CREATE TABLE events (id TEXT PRIMARY KEY, title TEXT NOT NULL, place TEXT NOT NULL DEFAULT '',
                all_day INTEGER NOT NULL, start INTEGER NOT NULL, end INTEGER NOT NULL, series TEXT, etag TEXT,
                pending INTEGER NOT NULL DEFAULT 0, deleted INTEGER NOT NULL DEFAULT 0, edited INTEGER NOT NULL DEFAULT 0);
            CREATE TABLE sync (key TEXT PRIMARY KEY, value TEXT NOT NULL);
            INSERT INTO sync VALUES ('token', '2'), ('fetched_all', '1');
            INSERT INTO events VALUES ('e', 'mine', '', 0, 1797415200, 1797418800, NULL, '"1"', 1, 0, 9999999999999);
            INSERT INTO events VALUES ('stale', 'stale', '', 0, 1797415200, 1797418800, NULL, '"1"', 0, 0, 0);""")
        self.sync()
        self.assertEqual(self.titles(), ["mine", "other"])
        self.assertEqual(self.google.events["e"]["summary"], "mine")

    def test_upgrade_remembers_what_google_had(self):
        self.google.put("e", summary="old")
        self.google.put("f", summary="other")
        self.sync()
        self.edit("e", title="mine")
        for field in cs.FIELDS:
            self.db.execute("ALTER TABLE events DROP COLUMN google_" + field)
        self.db.execute("DROP TABLE series")
        self.db.execute("PRAGMA user_version = 2")
        cs.open_db().close()
        rows = self.rows()
        self.assertEqual((rows["e"]["google_title"], rows["f"]["google_title"]), (None, "other"))
        self.assertEqual(rows["f"]["google_start"], rows["f"]["start"])
        self.sync()
        self.assertEqual(self.google.events["e"]["summary"], "mine")

    # ---- Trouble ----

    def test_offline_keeps_changes(self):
        self.create()
        with mock.patch.object(cs, "API", "http://127.0.0.1:1"):
            self.sync("offline", 1)
        for trouble in ((503, "backendError"), (429, "x"), (403, "rateLimitExceeded")):
            self.google.broken = trouble
            self.sync("offline", 1)
        self.google.broken = None
        self.sync()

    def test_sign_in(self):
        self.google.access = "changed"  # ours stopped working early, so it is refreshed
        self.sync()
        self.google.access, self.google.dead_login = "changed", True
        self.sync("signin")
        (cs.data_dir() / "google.json").unlink()
        self.sync("signin")

    def test_old_permission(self):
        self.google.broken = (403, "insufficientPermissions")
        self.sync("signin")

    def test_login(self):
        client = cs.data_dir() / "client.json"
        client.write_text(json.dumps({"installed": {"client_id": "id", "client_secret": "secret"}}))
        asked = {}

        def browser(url):
            asked.update(urllib.parse.parse_qsl(urllib.parse.urlsplit(url).query))

            def visit():
                for state in ("forged", asked["state"]):
                    with contextlib.suppress(urllib.error.HTTPError):
                        query = urllib.parse.urlencode({"state": state, "code": state})
                        urllib.request.urlopen(asked["redirect_uri"] + "/?" + query).close()
            threading.Thread(target=visit).start()

        with mock.patch.object(cs.webbrowser, "open", browser), contextlib.redirect_stdout(io.StringIO()):
            cs.login(str(client))
        sent = self.google.calls[-1][1]
        self.assertEqual(sent["code"], asked["state"])  # not the forged one
        digest = cs.hashlib.sha256(sent["code_verifier"].encode()).digest()
        self.assertEqual(cs.base64.urlsafe_b64encode(digest).decode().rstrip("="), asked["code_challenge"])
        self.assertEqual((cs.data_dir() / "google.json").stat().st_mode & 0o777, 0o600)
        self.sync()


if __name__ == "__main__":
    unittest.main()
