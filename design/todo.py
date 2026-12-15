"""Draws the fullscreen To-do states in every theme and mode, and writes the page and the grids.

Run: python3 todo.py
"""
from fullscreen import Screen, publish

# title, how far away, date
LISTS = {
    "usual": [("Overdue", [("Renew passport photos", "2 days late", "Sun 13 Dec")]),
              ("Today", [("Send Priya the slides", "", "Tue 15 Dec"), ("Book train to Leeds", "", "Tue 15 Dec")]),
              ("Upcoming", [("Water the monstera", "tomorrow", "Wed 16 Dec"), ("Wrap Mum's present", "in 3 days", "Fri 18 Dec")]),
              ("No date", [("Fix resize flicker", "", "")]),
              ("Done", [("Pay gas bill", "", "Mon 14 Dec"), ("Order climbing shoes", "", "Sat 12 Dec")])],
    "long": [("Overdue", [("Renew passport photos", "2 days late", "Sun 13 Dec"), ("Return library books", "1 day late", "Mon 14 Dec")]),
             ("Today", [("Send Priya the slides", "", "Tue 15 Dec"), ("Book train to Leeds", "", "Tue 15 Dec"),
                        ("Reply to the letting agent", "", "Tue 15 Dec"), ("Pack climbing kit", "", "Tue 15 Dec")]),
             ("Upcoming", [("Water the monstera", "tomorrow", "Wed 16 Dec"), ("Buy a card for Mum", "tomorrow", "Wed 16 Dec"),
                           ("Collect carol concert tickets", "in 2 days", "Thu 17 Dec"), ("Wrap Mum's present", "in 3 days", "Fri 18 Dec"),
                           ("Tidy notes before the demo", "in 3 days", "Fri 18 Dec"), ("Charge running watch", "in 4 days", "Sat 19 Dec"),
                           ("Plan the long run route", "in 4 days", "Sat 19 Dec"), ("Post parcels to the cousins", "in 6 days", "Mon 21 Dec"),
                           ("Ask the landlord about the boiler making that noise again", "in 6 days", "Mon 21 Dec"),
                           ("Defrost the freezer", "in 7 days", "Tue 22 Dec"), ("Pick up the turkey", "in 8 days", "Wed 23 Dec")]),
             ("No date", [("Fix resize flicker", "", ""), ("Read Walden properly", "", ""), ("Find a better desk lamp", "", ""),
                          ("Back up old photos", "", ""), ("Learn to make ramen", "", ""), ("Sort the cable drawer", "", ""),
                          ("Try the new bouldering wall", "", ""), ("Cancel the unused gym pass", "", "")]),
             ("Done", [("Pay gas bill", "", "Mon 14 Dec"), ("Order climbing shoes", "", "Sat 12 Dec")])],
}

BROWSE = [("↑↓", "move"), ("Space", "tick"), ("a", "add"), ("e", "edit"), ("d", "delete")]
TYPING = [("Tab", "next field"), ("Enter", "save")]
ON_DUE = TYPING + [("", "Due can be fri, 18 dec or +3")]
# name: heading, caption, options
STATES = {
    "normal": ("Normal", "The selected row is highlighted from edge to edge, with a gold bar and bold text. Dates sit beside how far away they are.",
               dict(select="Book train to Leeds")),
    "adding": ("Adding", "A new row opens under the one you were on. The date it understood appears as you type. Once saved, the item moves to its group and stays selected.",
               dict(after="Book train to Leeds", form=("Buy wrapping paper", "thu", "Thu 17 Dec", "due"), keys=ON_DUE, esc="Esc cancel")),
    "adding-empty": ("Adding, before you type", "Grey prompts show what goes where.",
                     dict(after="Book train to Leeds", form=("", "", "", "title"), keys=TYPING, esc="Esc cancel")),
    "editing": ("Editing", "The same two fields, in the item's own row. The field being typed in is filled, the other is underlined.",
                dict(replace="Water the monstera", form=("Water the monstera and the fern", "16 dec", "Wed 16 Dec", "title"), keys=TYPING, esc="Esc cancel")),
    "bad-date": ("A date it can't read", "Enter won't save until the date is fixed or cleared.",
                 dict(after="Book train to Leeds", form=("Buy wrapping paper", "31 feb", None, "due"), keys=ON_DUE, esc="Esc cancel")),
    "delete": ("Confirming a delete", "Only y deletes. Enter does nothing, so you can't delete by leaning on it.",
               dict(delete="Wrap Mum's present", keys=[("y", "delete"), ("n", "keep")], esc="Esc keep")),
    "empty": ("Empty", "Afterglow gets a sleeping cat, Ephemeris a resting moth. Neither moves.", dict(items=[], keys=[("a", "add")])),
    "long": ("Too long for the screen", "Counts show what is out of sight. The top row always names the group you are in, and long titles are cut short.",
             dict(items="long", select="Ask the landlord about the boiler making that noise again", top=6)),
    "small": ("80 columns by 24 rows", "Nothing is dropped. The list is already narrow enough, so only the space around it goes.",
              dict(select="Book train to Leeds", size=(80, 24))),
}

SLEEPING_CAT = ["#..#..........", "####...#####..", "#.##.########.", "##############", "##############", ".#############"]
RESTING_MOTH = ["....#.#....", "##...#...##", "####.#.####", ".#########.", "..###.###..", "..##...##.."]


def lines_of(groups):
    out = []
    for i, (name, items) in enumerate(groups):
        if i: out.append(("gap",))
        out.append(("head", name))
        out += [("item", name, *item) for item in items]
    return out


def draw(theme, mode, items="usual", select=None, after=None, replace=None, delete=None, form=None, top=0,
         keys=BROWSE, esc="Esc back", size=(100, 30)):
    groups = LISTS[items] if items else []
    count = sum(len(its) for name, its in groups if name != "Done")
    s = Screen(theme, mode, "To-do", f"{count} open" if groups else "", keys, esc, size)
    g, left, end = s.g, s.left, s.end
    if not groups:
        s.nothing(SLEEPING_CAT if theme == "afterglow" else RESTING_MOTH, "Nothing to do.")
        return g

    def edit_row(r):
        title, due, date, on = form
        s.bar(r)
        g.put(r, left, "○", "muted")
        s.field(r, left + 3, 43, title, "What needs doing?", on == "title")
        s.field(r, left + 48, 12, due, "due date", on == "due")
        s.understood(r, end - 9, date, "not a date")

    lines = []
    for line in lines_of(groups):
        if line[0] == "item" and replace == line[2]: lines.append(("form",)); continue
        lines.append(line)
        if line[0] == "item" and after == line[2]: lines.append(("form",))
    shown = lines[top:top + s.last - s.first + 1]
    if top:
        group = next(l[1] for l in reversed(lines[:top + 1]) if l[0] in ("head", "item"))
        if shown[0][0] == "item": shown[0] = ("head", group)
        hidden = sum(l[0] == "item" for l in lines[:top + 1])  # the pinned heading covers one item
        s.above(f"{hidden} more")
    below = sum(l[0] == "item" for l in lines[top + len(shown):])
    if below: s.below(f"{below} more")

    for r, line in enumerate(shown, s.first):
        if line[0] == "head":
            g.put(r, left, line[1], {"Overdue": "rose", "Today": "gold"}.get(line[1], "text"), 1)
        elif line[0] == "form": edit_row(r)
        elif line[0] == "item":
            _, group, title, away, date = line
            late, done = group == "Overdue", group == "Done"
            icon = "!" if late else "✓" if done else "○"
            if title == delete: s.confirm(r, icon, 3, title); continue
            put = s.row(r, title == select)
            put(0, icon, "rose" if late else "sage" if done else "muted", late)
            put(3, s.cut(title, 45), "muted" if done else "text")
            tone = "rose" if late else "muted"
            put(s.width - len(date), date, tone)
            put(s.width - 12 - len(away), away, tone)
    return g


if __name__ == "__main__":
    publish("todo", "Fullscreen To-do", STATES, draw)
