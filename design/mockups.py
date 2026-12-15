"""Draws the dashboard mockups cell by cell, checks them, and writes the page and the grids.

Run: python3 mockups.py
"""
import ctypes, html, locale, math, unicodedata
from pathlib import Path

HERE = Path(__file__).parent
COLS, ROWS = 100, 30
BOLD, ITALIC, UNDER = 1, 2, 4
DECOR = 128  # not text, so it is left out of the contrast check


def rgb(h): return tuple(int(h[i:i + 2], 16) for i in (1, 3, 5))
def hx(c): return "#%02X%02X%02X" % tuple(c)
def mix(a, b, t):
    t = max(0, min(1, t))
    return hx(round(x + (y - x) * t) for x, y in zip(rgb(a), rgb(b)))
def lum(h):
    v = [c / 255 for c in rgb(h)]
    v = [c / 12.92 if c <= .03928 else ((c + .055) / 1.055) ** 2.4 for c in v]
    return .2126 * v[0] + .7152 * v[1] + .0722 * v[2]
def contrast(a, b):
    hi, lo = sorted((lum(a), lum(b)), reverse=True)
    return (hi + .05) / (lo + .05)


class Grid:
    def __init__(s, pal, mode, cols=COLS, rows=ROWS):
        s.p, s.mode = pal, mode
        s.c = [[[" ", pal["text"], pal["bg"], 0] for _ in range(cols)] for _ in range(rows)]

    def fill(s, r, c, h, w, bg):
        for y in range(r, r + h):
            for x in range(c, c + w):
                s.c[y][x] = [" ", s.p["text"], bg, 0]

    def put(s, r, c, text, fg="text", attr=0, bg=None):
        assert c + len(text) <= len(s.c[0]), (r, c, text)
        for i, ch in enumerate(text):
            cell = s.c[r][c + i]
            cell[0], cell[1], cell[3] = ch, s.p.get(fg, fg), attr
            if bg: cell[2] = s.p.get(bg, bg)

    def right(s, r, end, text, *a, **k): s.put(r, end - len(text) + 1, text, *a, **k)

    def pixels(s, r, c, art, colours):
        """Half-block art. Two art rows per cell row; anything not in colours is see-through."""
        art = art + ["." * len(art[0])] * (len(art) % 2)
        for y in range(0, len(art), 2):
            for x in range(len(art[0])):
                top, low = colours.get(art[y][x]), colours.get(art[y + 1][x])
                cell = s.c[r + y // 2][c + x]
                if top and low: cell[:] = ["▀", top, low, DECOR] if top != low else ["█", top, top, DECOR]
                elif top or low:
                    # keep the half of the cell that was already drawn
                    old_top, old_low = (cell[1], cell[2]) if cell[0] == "▀" else (cell[2], cell[2])
                    cell[:] = ["▀", top or old_top, low or old_low, DECOR]

    def box(s, r, c, h, w, title, focused, note="", hint=""):
        col, a = ("gold", BOLD) if focused else ("line", 0)
        s.put(r, c, "╭" + "─" * (w - 2) + "╮", col, DECOR)
        s.put(r + h - 1, c, "╰" + "─" * (w - 2) + "╯", col, DECOR)
        for y in range(r + 1, r + h - 1):
            s.put(y, c, "│", col, DECOR); s.put(y, c + w - 1, "│", col, DECOR)
        s.put(r, c + 2, f" {title} ", "gold" if focused else "text", a)
        if note: s.right(r, c + w - 3, f" {note} ", "muted")
        if hint: s.right(r + h - 1, c + w - 3, f" {hint} ", "gold" if focused else "muted")


TODOS = [("!", "Renew passport photos", "2 days late"), ("○", "Send Priya the slides", "today"),
         ("○", "Book train to Leeds", "today"), ("○", "Water the monstera", "Wed"),
         ("○", "Wrap Mum's present", "Fri"), ("○", "Fix resize flicker", ""), ("✓", "Pay gas bill", "done")]
QUOTE = ["There is more day to dawn.", "The sun is but a morning star."]
BY = "Henry David Thoreau, Walden"


def todos(g, r, c, w):
    for i, (icon, text, due) in enumerate(TODOS):
        late, done = icon == "!", icon == "✓"
        g.put(r + i, c, icon, "rose" if late else "sage" if done else "muted", BOLD if late else 0)
        g.put(r + i, c + 3, text, "muted" if done else "text")
        g.right(r + i, c + w - 1, due, "rose" if late else "text" if due == "today" else "muted")


def footer(g, c):
    for key, what in (("Tab", "move"), ("Enter", "open"), ("t", "light" if g.mode == "dark" else "dark"), ("q", "quit")):
        g.put(29, c, key, "text", BOLD); c += len(key) + 1
        g.put(29, c, what, "muted"); c += len(what) + 3


CAT = ["........", "#.#.....", "###.....", "#o##...#", "#####..#", ".#####.#", ".######."]


def afterglow(p, mode):
    g = Grid(p, mode)
    # sky: every cell has its own background, so the gradient runs smoothly across 100 columns
    sky = [[mix(p["sky1"], p["sky2"], x / 99 * .82 + y / 7 * .18) for x in range(COLS)] for y in range(0, 8)]
    near = lambda x: 1.2 + 1.1 * math.sin(x / 9 + 1) + .7 * math.sin(x / 4.3)
    far = lambda x: 2.1 + 1.3 * math.sin(x / 13 + 4) + .6 * math.sin(x / 6)
    dip = lambda x: min(1, max(0, abs(x - 62) - 5) / 9)  # level ground where the cat sits
    for r in range(4):
        for x in range(COLS):
            px = []
            for y in (2 * r, 2 * r + 1):
                up = 7 - y
                base = sky[2 * r][x]
                col = base
                if (x - 76) ** 2 + (y - 6.5) ** 2 <= 17: col = p["sun"]
                if up < far(x) * dip(x): col = mix(base, p["bg"], .5)
                if up < max(near(x) * dip(x), .9): col = p["bg"]
                px.append(col)
            g.c[r][x] = [" ", p["text"], px[0], 0] if px[0] == px[1] else ["▀", px[0], px[1], DECOR]
    if mode == "dark":
        for r, x, ch in ((1, 6, "·"), (0, 27, "✦"), (1, 21, "·"), (2, 33, "·"), (0, 44, "·"), (1, 49, "⋆"), (0, 71, "·"), (2, 14, "⋆")):
            if g.c[r][x][0] == " ": g.put(r, x, ch, "text", DECOR)
    g.pixels(0, 58, CAT, {"#": p["cat"], "o": p["sun"]})
    g.put(0, 2, "Tue 15 December", "text", BOLD)
    g.right(0, 97, "15:42", "text", BOLD)

    g.box(4, 1, 11, 48, "To-do", True, "6 open", "Enter open")
    todos(g, 6, 4, 42)
    g.box(4, 51, 11, 48, "Quote of the day", False)
    for i, line in enumerate(QUOTE): g.put(8 + i, 51 + (48 - len(QUOTE[1])) // 2, line, "text", ITALIC)
    g.put(11, 51 + (48 - len(QUOTE[1])) // 2, BY, "muted")

    g.box(15, 1, 14, 98, "Calendar", False, "synced 15:40")
    g.put(17, 4, "December 2026", "text", BOLD)
    g.put(19, 4, "Mo Tu We Th Fr Sa Su", "muted")
    for i in range(35):
        day = i  # the grid starts on Mon 30 November
        n, out = (30, True) if i == 0 else (i, False) if i <= 31 else (i - 31, True)
        r, c = 20 + i // 7, 4 + i % 7 * 3
        if i == 15: g.put(r, c, "15", "bg", BOLD, "gold")
        else: g.put(r, c, f"{n:>2}", "muted" if out or i < 15 else "text", 0)
    for r in range(17, 27): g.put(r, 27, "│", "line", DECOR)

    def event(r, c, when, what, long, past=False):
        g.put(r, c, when, "muted" if past else "lilac")
        g.put(r, c + 7, what, "muted" if past else "text")
        g.right(r, c + 30, long, "muted")
    g.put(17, 30, "Today", "gold", BOLD); g.put(17, 36, "Tue 15", "muted")
    event(19, 30, "09:30", "Standup", "15m", True)
    event(20, 30, "11:00", "Dentist", "30m", True)
    g.put(21, 30, "15:42", "rose", BOLD); g.put(21, 37, "─" * 24, "rose", DECOR)
    event(22, 30, "17:30", "Climbing with Sam", "1h 30m")
    g.put(24, 30, "Next in 1h 48m", "muted")
    for r in range(17, 27): g.put(r, 63, "│", "line", DECOR)
    g.put(17, 66, "Tomorrow", "text", BOLD); g.put(17, 75, "Wed 16", "muted")
    event(18, 66, "09:30", "Standup", "15m"); event(19, 66, "13:00", "Lunch with Priya", "1h")
    g.put(21, 66, "Thu 17", "text", BOLD)
    event(22, 66, "09:30", "Standup", "15m"); event(23, 66, "19:00", "Carol concert", "2h")
    g.put(25, 66, "Fri 18", "text", BOLD)
    event(26, 66, "15:00", "Demo", "1h")
    footer(g, 2)
    return g


BIG = {"1": [".##.", "###.", ".##.", ".##.", ".##.", "####"], "5": ["####", "##..", "###.", "..##", "..##", "###."]}


def ephemeris(p, mode):
    g = Grid(p, mode)
    art = [a + "." + b for a, b in zip(BIG["1"], BIG["5"])]
    cols = {chr(65 + x): mix(p["rose"], p["gold"], x / 8) for x in range(9)}
    g.pixels(1, 3, ["".join(chr(65 + x) if ch == "#" else "." for x, ch in enumerate(row)) for row in art], cols)
    g.put(1, 15, "Tuesday", "text", BOLD); g.put(2, 15, "December 2026", "muted")
    g.put(3, 15, "15:42", "text")
    # moon, 6 days old: lit from the right, not quite half
    moon = []
    for y in range(6):
        row = ""
        for x in range(6):
            dx, dy = x - 2.5, y - 2.5
            row += "." if dx * dx + dy * dy > 9 else "L" if dx > .25 * math.sqrt(9 - dy * dy) else "D"
        moon.append(row)
    g.pixels(1, 91, moon, {"L": p["moon"], "D": mix(p["bg"], p["muted"], .28)})
    g.put(1, 87, "✦", "gold", DECOR); g.put(3, 84, "·", "muted", DECOR); g.put(1, 80, "·", "muted", DECOR)

    def panel(r, c, h, w, title, focused, note=""):
        g.fill(r, c, h, w, p["raised"] if focused else p["panel"])
        if focused:
            for y in range(r, r + h): g.put(y, c, "▌", "gold", DECOR)
        g.put(r + 1, c + 3, title, "gold" if focused else "text", BOLD)
        if note: g.right(r + 1, c + w - 4, note, "muted")

    panel(5, 2, 11, 47, "To-do", True, "6 open")
    todos(g, 8, 5, 41)
    panel(5, 51, 11, 47, "Quote of the day", False)
    for i, line in enumerate(QUOTE): g.put(9 + i, 54, line, "text", ITALIC)
    g.put(12, 54, BY, "muted")
    panel(17, 2, 11, 96, "Calendar", False, "synced 15:40")
    week = [("Mon 14", [("18:00", "Food shop")]), ("Tue 15", [("09:30", "Standup"), ("11:00", "Dentist"), ("17:30", "Climbing")]),
            ("Wed 16", [("09:30", "Standup"), ("13:00", "Priya lunch")]), ("Thu 17", [("09:30", "Standup"), ("19:00", "Carols")]),
            ("Fri 18", [("15:00", "Demo")]), ("Sat 19", [("all day", "Mum's 60th")]), ("Sun 20", [("10:30", "Long run")])]
    for i, (day, events) in enumerate(week):
        c = 5 + i * 13
        today = i == 1
        if today: g.fill(20, c - 1, 8, 13, p["raised"])
        g.put(20, c, day, "gold" if today else "muted" if i == 0 else "text", BOLD)
        for j, (when, what) in enumerate(events):
            past = i == 0 or (today and j < 2)
            g.put(21 + 2 * j, c, when, "muted" if past else "lilac")
            g.put(22 + 2 * j, c, what, "muted" if past else "text")
    footer(g, 3)
    return g


ROLES = {"bg": "Background", "panel": "Unfocused panel", "raised": "Focused panel, today's column", "line": "Unfocused border, dividers",
         "text": "Main text", "muted": "Dates, notes, past and done", "gold": "Focus and today", "rose": "Overdue and the current time",
         "lilac": "Event times", "select": "Selected row", "field": "Field being typed in", "sage": "Done tick", "sky1": "Sky, left end", "sky2": "Sky, right end", "sun": "Sun, cat's eye", "cat": "Cat", "moon": "Lit part of the moon"}
PALS = {
    "afterglow": {"dark": dict(bg="#17162B", line="#57517A", text="#E9E2F0", muted="#9C94B8", gold="#F0C274", rose="#F28BAE", lilac="#B3A8F0", sage="#93C9A8",
                            select="#3A3563", field="#2B2848", sky1="#1B1B3D", sky2="#A34D7C", sun="#F0B070", cat="#17162B"),
               "light": dict(bg="#F8F4F8", line="#B4A7C2", text="#2D2644", muted="#6B6183", gold="#8A5600", rose="#B02A62", lilac="#5A4BB0", sage="#2E7048",
                             select="#CFBEE4", field="#EAE3F0", sky1="#CFC6EA", sky2="#F7C4B4", sun="#F08A4B", cat="#4A3F66")},
    "ephemeris": {"dark": dict(bg="#1B181F", panel="#221E27", raised="#2E2834", text="#EAE3E6", muted="#A59BA6", gold="#EDBF78", rose="#F08FA9", lilac="#BBAEE8", sage="#97C7A4", select="#614539", field="#3B3343", moon="#EFE3C8"),
                "light": dict(bg="#EDE6E4", panel="#F5F0EE", raised="#FFFFFF", text="#332A36", muted="#6A5F6C", gold="#8A5400", rose="#AE2C58", lilac="#5D4CA6", sage="#2F6E45", select="#EACD98", field="#EDE4E1", moon="#E0A94A")},
}


def check(name, g, cols=COLS, rows=ROWS):
    locale.setlocale(locale.LC_ALL, "en_GB.UTF-8")
    libc = ctypes.CDLL(None)
    worst, chars = (99,), set()
    for r, row in enumerate(g.c):
        assert len(row) == cols
        for x, (ch, fg, bg, at) in enumerate(row):
            chars.add(ch)
            assert len(ch) == 1 and libc.wcwidth(ord(ch)) == 1, (name, r, x, ch)
            assert unicodedata.east_asian_width(ch) not in "WF", ch
            if ch != " " and not at & DECOR: worst = min(worst, (round(contrast(fg, bg), 2), ch, fg, bg, r, x))
    edge = contrast(g.p["gold"], g.p["bg"])
    print(f"{name}: {len(g.c)}x{cols}, lowest text contrast {worst}, focus edge {edge:.1f}")
    assert len(g.c) == rows and worst[0] >= 4.5 and edge >= 3, name
    return worst[0], chars


def to_html(g):
    out = []
    for row in g.c:
        line, i = "", 0
        while i < len(row):
            ch, fg, bg, at = row[i]
            j = i + 1
            if ch == "▀":  # painted as two halves so browser fonts can't leave seams; the character stays copyable
                style = f"color:transparent;background:linear-gradient({fg} 50%,{bg} 50%)"
            elif ch in "▌│":
                stop = "50%" if ch == "▌" else "1px"
                at0 = "0" if ch == "▌" else "4px"
                style = f"color:transparent;background:linear-gradient({fg},{fg}) {at0} 0/{stop} 100% no-repeat {bg}"
            else:
                same = lambda a: a[1:] == row[i][1:] and (a[0] == ch if ord(ch) > 127 and ch in "─" else ord(a[0]) < 128 and ord(ch) < 128)
                while j < len(row) and same(row[j]): j += 1
                style = f"color:{fg};background:{bg}" + (";font-weight:700" if at & BOLD else "") + (";font-style:italic" if at & ITALIC else "") + (";text-decoration:underline" if at & UNDER else "")
            line += f'<span style="width:{(j - i) * 9}px;{style}">{html.escape("".join(c[0] for c in row[i:j]))}</span>'
            i = j
        out.append(f"<div>{line}</div>")
    return "".join(out)


def to_ansi(g):
    out = ""
    for row in g.c:
        for ch, fg, bg, at in row:
            a = "".join(f";{n}" for bit, n in ((BOLD, 1), (ITALIC, 3), (UNDER, 4)) if at & bit)
            out += "\x1b[0%s;38;2;%d;%d;%d;48;2;%d;%d;%dm%s" % (a, *rgb(fg), *rgb(bg), ch)
        out += "\x1b[0m\n"
    return out


def main():
    parts, seen, lows = {}, set(), {}
    (HERE / "grids").mkdir(exist_ok=True)
    for name, draw in (("afterglow", afterglow), ("ephemeris", ephemeris)):
        for mode in ("dark", "light"):
            g = draw(PALS[name][mode], mode)
            lows[f"{name}_{mode}"], chars = check(f"{name} {mode}", g)
            seen |= chars
            (HERE / f"grids/{name}-{mode}.ans").write_text(to_ansi(g))
            (HERE / f"grids/{name}-{mode}.txt").write_text("\n".join("".join(c[0] for c in row) for row in g.c) + "\n")
            parts[f"{name}_{mode}"] = f'<div class="scroll"><div class="grid" role="img" aria-label="{name} dashboard, {mode}">{to_html(g)}</div></div>'
        d, l = PALS[name]["dark"], PALS[name]["light"]
        sw = lambda h: f'<td><i style="background:{h}"></i><code>{h}</code></td>'
        parts[f"{name}_pal"] = "".join(f"<tr><td>{ROLES[k]}</td>{sw(d[k])}{sw(l[k])}</tr>" for k in d)
    amb = sorted(c for c in seen if unicodedata.east_asian_width(c) == "A")
    print("ambiguous width:", " ".join(amb))
    print("other non-ASCII:", " ".join(sorted(c for c in seen if ord(c) > 127 and c not in amb)))
    page = (HERE / "page.html").read_text()
    for k, v in parts.items(): page = page.replace("{{%s}}" % k, v)
    for k, v in lows.items(): page = page.replace("{{low_%s}}" % k, f"{v:.1f}:1")
    assert "{{" not in page
    (HERE / "dashboard-directions.html").write_text(page)


if __name__ == "__main__":
    main()
