"""Draws the fullscreen Calendar states in every theme and mode, and writes the page and the grids.

Run: python3 calendar_view.py
"""
import calendar as months
from datetime import date
from fullscreen import Screen, publish
from mockups import BOLD, UNDER, DECOR

TODAY = date(2026, 12, 15)
# date: [time, title, place, length]. A * after the title means Google doesn't have it yet.
EVENTS = {
    date(2026, 12, 14): [("18:00", "Food shop", "", "1h")],
    date(2026, 12, 15): [("09:30", "Standup", "Video call", "15m"), ("11:00", "Dentist", "Elm Street", "30m"),
                         ("17:30", "Climbing with Sam", "The Depot", "1h 30m")],
    date(2026, 12, 16): [("09:30", "Standup", "Video call", "15m"), ("13:00", "Lunch with Priya", "Canteen", "1h")],
    date(2026, 12, 17): [("09:30", "Standup", "Video call", "15m"), ("19:00", "Carol concert", "St Mary's", "2h")],
    date(2026, 12, 18): [("15:00", "Demo", "Room 4", "1h")],
    date(2026, 12, 19): [("all day", "Mum's birthday", "", "")],
    date(2026, 12, 20): [("10:30", "Long run", "Canal path", "2h")],
    date(2026, 12, 21): [("18:00", "Food shop", "", "1h")],
    date(2026, 12, 24): [("16:00", "Train to Leeds", "Platform 3", "2h 10m")],
    date(2026, 12, 25): [("all day", "Christmas Day", "", "")],
    date(2026, 12, 26): [("all day", "Boxing Day", "", ""), ("12:00", "Walk with the cousins", "Roundhay Park", "2h")],
}
BROWSE = [("↑↓", "move"), ("←→", "day"), ("g", "today"), ("a", "add"), ("e", "edit"), ("d", "delete")]
TYPING = [("Tab", "next field"), ("Enter", "save")]
ON_TIME = TYPING + [("", "14:00, 14-15:30, or blank")]
DETAIL = 9  # titles and form fields both start here
CLIMB, LUNCH = (date(2026, 12, 15), "Climbing with Sam"), (date(2026, 12, 16), "Lunch with Priya")

STATES = {
    "normal": ("Normal", "The same rows and highlight as To-do. The month on the left marks the selected day, and underlines days with events.",
               dict(select=CLIMB)),
    "another-day": ("On another day", "The highlight in the month follows you. Today keeps its gold block.", dict(select=(date(2026, 12, 17), "Carol concert"))),
    "adding": ("Adding", "The form opens under the event you were on, with that day's date filled in. What it understood appears beside each field.",
               dict(after=CLIMB, form=("Phone Grandma", "today", "Tue 15 Dec", "20-20:30", "30m", "", "time"), keys=ON_TIME, esc="Esc cancel")),
    "editing": ("Editing", "The same form, in place of the event's own row.",
                dict(replace=LUNCH, form=("Lunch with Priya and Jo", "16 dec", "Wed 16 Dec", "13:00-14:00", "1h", "Canteen", "title"), keys=TYPING, esc="Esc cancel")),
    "bad-time": ("A time it can't read", "As in To-do, Enter won't save until it is fixed or cleared.",
                 dict(after=CLIMB, form=("Phone Grandma", "today", "Tue 15 Dec", "25:00", None, "", "time"), keys=ON_TIME, esc="Esc cancel")),
    "delete": ("Confirming a delete", "The same pink row as To-do. The key line says that Google's copy goes too.",
               dict(delete=LUNCH, keys=[("y", "delete, here and in Google"), ("n", "keep")], esc="Esc keep")),
    "empty-day": ("A day with nothing on", "Days with no events are left out, unless you move to one.", dict(start=date(2026, 12, 21), select=(date(2026, 12, 22), None))),
    "loading": ("Loading", "Only seen the first time. After that, saved events show at once and the corner says syncing.", dict(loading=True, note="syncing", keys=[])),
    "offline": ("Offline", "Everything still works. A * marks changes that Google doesn't have yet.",
                dict(select=CLIMB, note="offline, * 2 waiting to sync", waiting=("Climbing with Sam", "Carol concert"))),
    "small": ("80 columns by 24 rows", "The month goes and the agenda keeps its full width.", dict(select=CLIMB, size=(80, 24))),
}


def day_name(d): return f"{d:%a} {d.day} {d:%b}"


def draw(theme, mode, select=None, after=None, replace=None, delete=None, form=None, start=TODAY, note="synced 15:40",
         keys=BROWSE, esc="Esc back", loading=False, waiting=(), size=(100, 30)):
    wide = size[0] >= 100
    s = Screen(theme, mode, "Calendar", note, keys, esc, size, *((28, 68) if wide else (0, 72)))
    g, left = s.g, s.left
    on = select or after or replace or delete or (TODAY, None)
    if wide: month(s, on[0], loading)
    if loading:
        for r, w in ((2, 16), (4, 34), (5, 26), (6, 40), (8, 16), (10, 30), (11, 38)):
            for x in range(w): g.c[r][left + x][2] = s.p["field"]
        g.put(14, left, "Getting your events from Google.", "text", BOLD)
        g.put(15, left, "After this, saved events show straight away.", "muted")
        return g

    lines = []
    shown_days = sorted(d for d in set(EVENTS) | ({on[0]} if select and not select[1] else set()) if d >= start)
    for d in shown_days:
        if lines: lines.append(("gap",))
        lines.append(("head", d))
        now_due = d == TODAY
        for e in EVENTS.get(d, []):
            if now_due and e[0] > "15:42": lines.append(("now",)); now_due = False
            here = (d, e[1])
            if here == replace: lines += [("form", i) for i in range(4)]; continue
            lines.append(("event", d, *e))
            if here == after: lines += [("form", i) for i in range(4)]
        if d not in EVENTS: lines.append(("none", d))
    more = len(lines) > s.last - s.first + 1
    lines = lines[:s.last - s.first + 1]
    while lines[-1][0] in ("head", "gap"): lines.pop()
    s.above("earlier")
    if more: s.below("later")

    for r, line in enumerate(lines, s.first):
        kind = line[0]
        if kind == "head":
            d = line[1]
            name = {0: "Today", 1: "Tomorrow"}.get((d - TODAY).days)
            if name: g.put(r, left, name, "gold" if name == "Today" else "text", BOLD); g.put(r, left + len(name) + 1, day_name(d), "muted")
            else: g.put(r, left, day_name(d), "text", BOLD)
        elif kind == "now":
            g.put(r, left, "15:42", "rose", BOLD); g.put(r, left + DETAIL, "─" * (s.width - DETAIL), "rose", DECOR)
        elif kind == "none":
            s.row(r, True)(DETAIL, "Nothing planned")
        elif kind == "event":
            _, d, when, title, place, long = line
            if (d, title) == delete: s.confirm(r, when, DETAIL, title); continue
            past = d < TODAY or (d == TODAY and when < "15:42")
            put = s.row(r, (d, title) == select)
            put(0, when, "muted" if past else "lilac")
            put(DETAIL, s.cut(title, 30), "muted" if past else "text")
            if title in waiting and d in (CLIMB[0], date(2026, 12, 17)): put(DETAIL + len(title) + 1, "*", "gold", True)
            put(s.width - 26, s.cut(place, 17), "muted")
            put(s.width - len(long), long, "muted")
        elif kind == "form":
            title, day, day_read, time, length, place, active = form
            s.bar(r)
            label, name, w, text, prompt = (("Title", "title", 43, title, "What's happening?"), ("Date", "date", 12, day, "date"),
                                            ("Time", "time", 12, time, "all day"), ("Place", "place", 43, place, "optional"))[line[1]]
            g.put(r, left, label, "text" if active == name else "muted", BOLD if active == name else 0)
            s.field(r, left + DETAIL, w, text, prompt, active == name)
            if name == "date": s.understood(r, left + DETAIL + w + 2, day_read, "not a date")
            if name == "time": s.understood(r, left + DETAIL + w + 2, length, "not a time")
    return g


def month(s, chosen, loading):
    g, left = s.g, 4
    g.put(2, left, f"{chosen:%B %Y}", "text", BOLD)
    g.put(4, left, "Mo Tu We Th Fr Sa Su", "muted")
    weeks = months.Calendar().monthdatescalendar(chosen.year, chosen.month)
    for i, week in enumerate(weeks):
        for j, d in enumerate(week):
            r, c = 5 + i, left + 3 * j
            here = d == chosen and not loading
            if here:
                for x in range(c - 1, c + 3): g.c[r][x][2] = s.p["select"]
            busy = UNDER if d in EVENTS and not loading else 0
            if d == TODAY: g.put(r, c, f"{d.day:>2}", "bg", BOLD, "gold")
            else:
                faded = d.month != chosen.month or d < TODAY
                text = f"{d.day:>2}"
                g.put(r, c, text, "text" if here or not faded else "muted", BOLD if here else 0)
                if busy:
                    for x, ch in enumerate(text):
                        if ch != " ": g.c[r][c + x][3] |= UNDER
    if not loading:
        g.put(12, left, "Next in 1h 48m", "muted")
        g.put(13, left, "Climbing with Sam", "text")


if __name__ == "__main__":
    publish("calendar", "Fullscreen Calendar", STATES, draw)
