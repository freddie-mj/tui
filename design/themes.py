"""Draws the two switchable themes, checks every frame, and writes the live preview, the spec and the grids.

Run: python3 themes.py
"""
import contextlib, io, json, subprocess, tempfile
from pathlib import Path
from mockups import (BOLD, ITALIC, DECOR, COLS, ROWS, PALS, TODOS, QUOTE, BY, Grid, check, mix, to_ansi)

HERE = Path(__file__).parent
THEMES, MODES, FOCUS = ("afterglow", "ephemeris"), ("dark", "light"), ("todo", "quote", "calendar")
ROLES = ["bg", "panel", "raised", "line", "text", "muted", "gold", "rose", "lilac", "sage", "select", "field"]
for mode in MODES:
    w, a = PALS["afterglow"][mode], PALS["ephemeris"][mode]
    w["panel"] = w["raised"] = w["bg"]
    a["line"] = mix(a["panel"], a["muted"], .35)


# ---- Headers: recorded from the app's own code, so the preview can't drift from it ----
RHYTHMS = ("always", "regular", "random", "once")


def run_recorder():
    root = HERE.parent
    sources = [root / f"src/{n}.c" for n in ("header", "theme", "themes/afterglow", "themes/ephemeris", "tui/glyphs", "tui/paint", "tui/screen")]
    with tempfile.TemporaryDirectory() as folder:
        program = f"{folder}/record"
        subprocess.run(["cc", "-std=c23", "-O1", "-I", root / "src", HERE / "record.c", *sources, "-lm", "-o", program], check=True)
        return subprocess.run([program], check=True, capture_output=True, text=True).stdout


def record():
    """Returns {theme: {"animations": [...], mode: {"still": cells, "ticks": [{cell: value}], "starts": [(animation, tick)]}}}."""
    themes, animations, take, cells = {}, [], None, None
    for line in run_recorder().splitlines():
        kind, *rest = line.split(" ")
        if kind == "animation":
            rhythm, gap, frames, ticks, only = map(int, rest[:5])
            animations.append(dict(name=" ".join(rest[5:]), rhythm=RHYTHMS[rhythm], gap=gap, frames=frames, ticks=ticks, only=(None, "dark", "light")[only]))
        elif kind == "theme":
            if rest[0] not in themes: themes[rest[0]] = {"animations": animations}; animations = []
            take = themes[rest[0]][MODES[int(rest[1])]] = dict(still={}, ticks=[], starts=[])
            cells = take["still"]
        elif kind == "tick": cells = {}; take["ticks"].append(cells)
        elif kind == "start": take["starts"].append((int(rest[0]), len(take["ticks"]) - 1))
        else:
            i, ch, fg, bg, at = rest
            # stars and pixels are not text, so they are left out of the contrast check
            cells[int(i)] = [chr(int(ch)), "#" + fg, "#" + bg, int(at) | (0 if chr(int(ch)).isalnum() or ch == "58" else DECOR)]
    return themes


TAKES = record()


def header(g, theme, cells=None):
    for i, cell in (cells or TAKES[theme][g.mode]["still"]).items(): g.c[i // COLS][i % COLS] = list(cell)


# ---- Body: one layout, two panel styles ----
PANELS = {"todo": (4, 1, 11, 48, "To-do", "6 open"), "quote": (4, 51, 11, 48, "Quote of the day", ""),
          "calendar": (15, 1, 14, 98, "Calendar", "synced 15:40")}


def body(g, theme, focus):
    tone = theme == "ephemeris"
    for name, (r, c, h, w, title, note) in PANELS.items():
        on = name == focus
        if not tone:
            g.box(r, c, h, w, title, on, note, "Enter open" if on else "")
            continue
        g.fill(r, c, h - 1, w, g.p["raised" if on else "panel"])  # the last row is left as the gap
        if on:
            for y in range(r, r + h - 1): g.put(y, c, "▌", "gold", DECOR)
        g.put(r, c + 3, title, "gold" if on else "text", BOLD)
        if note: g.right(r, c + w - 4, note, "muted")

    for i, (icon, text, due) in enumerate(TODOS):
        late, done = icon == "!", icon == "✓"
        g.put(6 + i, 4, icon, "rose" if late else "sage" if done else "muted", BOLD if late else 0)
        g.put(6 + i, 7, text, "muted" if done else "text")
        g.right(6 + i, 45, due, "rose" if late else "text" if due == "today" else "muted")
    for i, line in enumerate(QUOTE): g.put(8 + i, 60, line, "text", ITALIC)
    g.put(11, 60, BY, "muted")

    if tone: g.fill(16, 28, 12, 35, g.p["panel" if focus == "calendar" else "raised"])
    else:
        for r in range(17, 27): g.put(r, 27, "│", "line", DECOR); g.put(r, 63, "│", "line", DECOR)
    g.put(17, 4, "December 2026", "text", BOLD)
    g.put(19, 4, "Mo Tu We Th Fr Sa Su", "muted")
    for i in range(35):  # starts on Mon 30 November
        n, out = (30, True) if i == 0 else (i, False) if i <= 31 else (i - 31, True)
        r, c = 20 + i // 7, 4 + i % 7 * 3
        if i == 15: g.put(r, c, "15", "bg", BOLD, "gold")
        else: g.put(r, c, f"{n:>2}", "muted" if out or i < 15 else "text")

    def event(r, c, when, what, long, past=False):
        g.put(r, c, when, "muted" if past else "lilac")
        g.put(r, c + 7, what, "muted" if past else "text")
        g.right(r, c + 30, long, "muted")
    g.put(17, 30, "Today", "gold", BOLD); g.put(17, 36, "Tue 15", "muted")
    event(19, 30, "09:30", "Standup", "15m", True); event(20, 30, "11:00", "Dentist", "30m", True)
    g.put(21, 30, "15:42", "rose", BOLD); g.put(21, 37, "─" * 24, "rose", DECOR)
    event(22, 30, "17:30", "Climbing with Sam", "1h 30m")
    g.put(24, 30, "Next in 1h 48m", "muted")
    g.put(17, 66, "Tomorrow", "text", BOLD); g.put(17, 75, "Wed 16", "muted")
    event(18, 66, "09:30", "Standup", "15m"); event(19, 66, "13:00", "Lunch with Priya", "1h")
    g.put(21, 66, "Thu 17", "text", BOLD)
    event(22, 66, "09:30", "Standup", "15m"); event(23, 66, "19:00", "Carol concert", "2h")
    g.put(25, 66, "Fri 18", "text", BOLD); event(26, 66, "15:00", "Demo", "1h")

    c = 4
    for key, what in (("Tab", "move"), ("Enter", "open"), ("t", "theme"), ("m", "light" if g.mode == "dark" else "dark"), ("s", "saver"), ("q", "quit")):
        g.put(29, c, key, "text", BOLD); c += len(key) + 1
        g.put(29, c, what, "muted"); c += len(what) + 3


def draw(theme, mode, focus="todo"):
    g = Grid(PALS[theme][mode], mode)
    header(g, theme)
    body(g, theme, focus)
    return g


def pack_cell(c, ids):
    def ci(colour): return ids.setdefault(colour, len(ids))
    return [c[0], ci(c[1]), ci(c[2]), c[3] & 3]


def pack(g, ids): return [pack_cell(c, ids) for row in g.c for c in row]


def often(a):
    """How often an animation plays, in words."""
    if a["rhythm"] == "always": return f"a step every {a['ticks'] / 8:g} s"
    if a["rhythm"] == "regular": return f"every {a['gap'] / 8:g} s"
    return f"about every {a['gap']} s" if a["rhythm"] == "random" else "at launch, at midnight and on switching theme"


def animation_table(theme):
    rows = [f"| {a['name'].capitalize()} | {a['rhythm']} | {often(a)} | "
            + (f"{a['ticks']}" if a["rhythm"] == "always" else f"{a['gap']}" if a["rhythm"] == "regular" else "") + f" | {a['only'] or 'both'} |"
            for a in TAKES[theme]["animations"]]
    return "| Animation | Rhythm | Plays | Prime number of ticks | Mode |\n|---|---|---|---|---|\n" + "\n".join(rows)


def main():
    data, lows, checked = {"colours": []}, {}, 0
    ids = {}
    def ok(name, g):
        nonlocal checked
        with contextlib.redirect_stdout(io.StringIO()): low, _ = check(name, g, COLS, len(g.c))
        key = " ".join(name.split()[:2]); lows[key] = min(lows.get(key, 99), low); checked += 1
    for theme in THEMES:
        data[theme] = TAKES[theme]["animations"]
        for mode in MODES:
            name = f"{theme}-{mode}"
            still = draw(theme, mode); ok(f"{theme} {mode}", still)
            base = pack(still, ids)
            def patch(g): return [[i, *c] for i, c in enumerate(pack(g, ids)) if c != base[i]]
            take = TAKES[theme][mode]
            entry = dict(base=base, focus={}, ticks=[], starts=take["starts"])
            for f in FOCUS:
                g = draw(theme, mode, f); ok(f"{theme} {mode} {f}", g); entry["focus"][f] = patch(g)
            strip = Grid(PALS[theme][mode], mode, COLS, 4); header(strip, theme)
            for cells in take["ticks"]:
                header(strip, theme, cells) if cells else None
                ok(f"{theme} {mode} header", strip)
                entry["ticks"].append([[i, *pack_cell(c, ids)] for i, c in cells.items()])
            for i, a in enumerate(TAKES[theme]["animations"]):
                wanted = a["rhythm"] != "always" and a["only"] in (None, mode) and a["name"] != "date flips"
                assert not wanted or any(s[0] == i for s in take["starts"]), f"{name} never plays {a['name']}"
            data[name] = entry
            text = "\n".join("".join(c[0] for c in row) for row in still.c) + "\n"
            (HERE / "grids/themes").mkdir(parents=True, exist_ok=True)
            (HERE / f"grids/themes/{name}.txt").write_text(text)
            (HERE / f"grids/themes/{name}.ans").write_text(to_ansi(still))
    data["colours"] = list(ids)

    # the shared layout: body text must be the same characters in the same cells
    a, b = draw("afterglow", "dark"), draw("ephemeris", "dark")
    skip = set("╭╮╰╯─│▌ ")
    moved = [(r, c) for r in range(4, 30) for c in range(COLS)
             if a.c[r][c][0] != b.c[r][c][0] and not {a.c[r][c][0], b.c[r][c][0]} <= skip and not (r == 14)]
    assert not moved, moved[:5]

    page = (HERE / "themes-page.html").read_text().replace("{{data}}", json.dumps(data, ensure_ascii=False, separators=(",", ":")))
    (HERE / "themes.html").write_text(page)

    spec = (HERE / "theme-spec-source.md").read_text()
    table = "| Role | Afterglow dark | Afterglow light | Ephemeris dark | Ephemeris light |\n|---|---|---|---|---|\n"
    P = [PALS[t][m] for t in THEMES for m in MODES]
    table += "".join(f"| `{k}` | " + " | ".join(f"`{p[k]}`" for p in P) + " |\n" for k in ROLES)
    table += "| lowest text contrast | " + " | ".join(f"{lows[f'{t} {m}']}:1" for t in THEMES for m in MODES) + " |"
    parts = dict(table=table, **{t: animation_table(t) for t in THEMES})
    for k, v in parts.items(): spec = spec.replace("{{%s}}" % k, v)
    assert "{{" not in spec
    (HERE / "theme-spec.md").write_text(spec)
    print(f"{checked} grids checked, lowest contrast", lows)


if __name__ == "__main__":
    main()
