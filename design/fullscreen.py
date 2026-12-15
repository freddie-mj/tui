"""What every fullscreen view shares: the frame, the selected row, editing, confirming, and the mockup page."""
import contextlib, io
from pathlib import Path
from mockups import BOLD, UNDER, DECOR, PALS, Grid, check, contrast, mix, to_ansi, to_html
import themes  # fills in the colours both themes share

HERE = Path(__file__).parent


class Screen:
    """A panel filling the terminal, with one column of rows. Side is how much room to leave to the left of them."""

    def __init__(s, theme, mode, title, note, keys, esc, size=(100, 30), side=0, width=72):
        s.theme, s.p = theme, PALS[theme][mode]
        p = s.p
        s.cols, s.rows = size
        s.g = g = Grid(p, mode, *size)
        if theme == "afterglow":
            g.box(0, 0, s.rows, s.cols, title, True, note, esc)
        else:
            g.fill(0, 0, s.rows - 1, s.cols, p["raised"])
            for y in range(s.rows - 1): g.put(y, 0, "▌", "gold", DECOR)
            g.put(0, 3, title, "gold", BOLD)
            if note: g.right(0, s.cols - 4, note, "muted")
            g.right(s.rows - 1, s.cols - 4, esc, "gold")
        s.width = width
        s.left = side or (s.cols - width) // 2
        s.end = s.left + width - 1
        s.first, s.last = 2, s.rows - 5  # the rows either side of the list say what is out of sight
        c = s.left
        for key, what in keys:
            if key: g.put(s.rows - 3, c, key, "text", BOLD); c += len(key) + 1
            g.put(s.rows - 3, c, what, "muted"); c += len(what) + 3

    def above(s, text): s.g.right(s.first - 1, s.end, "↑ " + text, "muted")
    def below(s, text): s.g.right(s.last + 1, s.end, "↓ " + text, "muted")
    def cut(s, text, room): return text if len(text) <= room else text[:room - 1].rstrip() + "…"
    def bar(s, r): s.g.put(r, s.left - 2, "▌", "gold", DECOR)

    def row(s, r, selected):
        """Returns put(column, text, colour, bold) for a row. Selected rows are highlighted, and all their text is bold and bright."""
        if selected:
            for x in range(s.left - 2, s.end + 3): s.g.c[r][x][2] = s.p["select"]
            s.bar(r)

        def put(c, text, colour="text", bold=False):
            if selected: colour = mix(s.p["rose"], s.p["text"], .35) if colour == "rose" else "text"
            s.g.put(r, s.left + c, text, colour, BOLD if bold or selected else 0)
        return put

    def field(s, r, c, w, text, prompt, active):
        shown = text or prompt
        for i in range(w):
            s.g.put(r, c + i, shown[i] if i < len(shown) else " ", "text" if text else "muted", 0 if active else UNDER, "field" if active else None)
        if active: s.g.put(r, c + len(text), " " if text else shown[0], "bg", 0, "gold")

    def understood(s, r, c, value, problem):
        """What a typed date or time was read as, or the problem if value is None."""
        s.g.put(r, c, problem if value is None else value, "rose" if value is None else "text", BOLD if value is None else 0)

    def confirm(s, r, lead, gap, title):
        ask = "Delete this?  y yes  n no"
        for x in range(s.left - 2, s.end + 3): s.g.c[r][x][2] = s.p["rose"]
        s.g.put(r, s.left, lead, "bg", BOLD)
        s.g.put(r, s.left + gap, s.cut(title, s.width - gap - len(ask) - 2), "bg", BOLD)
        s.g.right(r, s.end, ask, "bg", BOLD)

    def nothing(s, art, text):
        mid, middle = s.rows // 2 - 4, s.cols // 2
        s.g.pixels(mid, middle - len(art[0]) // 2, art, {"#": s.p["muted" if s.theme == "afterglow" else "lilac"]})
        s.g.put(mid + 4, middle - len(text) // 2, text, "text", BOLD)
        s.g.put(mid + 5, middle - 13, "Press ", "muted"); s.g.put(mid + 5, middle - 7, "a", "text", BOLD)
        s.g.put(mid + 5, middle - 5, "to add something.", "muted")


def publish(folder, title, states, draw):
    sections, lows, n = "", {}, 0
    out = HERE / "grids" / folder
    out.mkdir(parents=True, exist_ok=True)
    for old in out.glob("*-*"): old.unlink()
    for state, (heading, caption, options) in states.items():
        cols, rows = options.get("size", (100, 30))
        blocks = ""
        for theme in ("afterglow", "ephemeris"):
            for mode in ("dark", "light"):
                g = draw(theme, mode, **options)
                with contextlib.redirect_stdout(io.StringIO()): low, _ = check(f"{theme} {mode} {state}", g, cols, rows)
                lows[f"{theme} {mode}"] = min(lows.get(f"{theme} {mode}", 99), low); n += 1
                name = f"{state}-{theme}-{mode}"
                (out / f"{name}.txt").write_text("\n".join("".join(c[0] for c in row) for row in g.c) + "\n")
                (out / f"{name}.ans").write_text(to_ansi(g))
                blocks += f'<div class="grid {theme}-{mode}" style="width:{cols * 9}px" role="img" aria-label="{title}, {heading.lower()}, {theme} {mode}">{to_html(g)}</div>'
        sections += f'<section id="{state}"><h2>{heading}</h2><p>{caption}</p><div class="scroll">{blocks}</div><button class="copy">Copy as text</button></section>\n'
    nav = " ".join(f'<a href="#{k}">{v[0]}</a>' for k, v in states.items())
    page = (HERE / "screen-page.html").read_text()
    for k, v in (("title", title), ("nav", nav), ("sections", sections)): page = page.replace("{{%s}}" % k, v)
    (HERE / f"{folder}.html").write_text(page)
    for t in PALS:  # a selected overdue row isn't in any mockup, so check its colours here
        for m, p in PALS[t].items():
            low = min(contrast(mix(p["rose"], p["text"], .35), p["select"]), contrast(p["text"], p["select"]))
            assert low >= 4.5 and contrast(p["gold"], p["select"]) >= 3, (t, m, low)
    strength = {f"{t} {m}": round(contrast(PALS[t][m]["select"], PALS[t][m]["raised"]), 2) for t in PALS for m in PALS[t]}
    print(f"{title}: {n} grids checked, lowest contrast {lows}, highlight against panel {strength}")
