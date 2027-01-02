# The layout rules, measured on what Surreal.exe --layout says it drew (design units, so the numbers hold at every text size).
# A control sits right after its name, in one column with the others; boxes keep their distance, share a height and fill their
# row; no text is cut off, runs into something else or leaves its card. Used by tests/test_layout.py.
from collections import namedtuple

Mark = namedtuple("Mark", "kind layer page x y w h lines text")
SIDE, PAD, TABS_END = 280, 32, 236      # sidebar, page margin, where the header and the tab strip end (src/views.cpp)
BOXES = ("button", "switch", "choices", "slider", "field")
def r(m): return m.x + m.w
def b(m): return m.y + m.h
def name(m): return '%s "%s" at %.0f,%.0f' % (m.kind, m.text[:40], m.x, m.y)
def same_line(a, c): return min(b(a), b(c)) - max(a.y, c.y) > min(a.h, c.h) / 2
def inside(a, c): return a.x >= c.x - .5 and a.y >= c.y - .5 and r(a) <= r(c) + .5 and b(a) <= b(c) + .5

def parse(out):
    """{page: (width, height, [Mark])}"""
    pages, cur = {}, None
    for line in out.splitlines():
        if line.startswith("page "):
            n, w, h, zoom = line[5:].split("|")
            cur = pages.setdefault("%s, %s wide, zoom %s" % (n, w, zoom), (float(w), float(h), []))[2]
        elif cur is not None and line.count("|") >= 8:
            f = line.split("|", 8)
            cur.append(Mark(f[0], int(f[1]), int(f[2]), *map(float, f[3:7]), int(f[7]), f[8]))
    return pages

def may_be_cut(m):   # the engine's own setting names, and names, folders and values that aren't Surreal's own words: the sidebar's list, the game's title, My setup's rows
    return m.x < SIDE or (" " not in m.text and "." in m.text) or (m.page and m.y < TABS_END)

def problems(W, H, marks, mark=14):   # mark: the room a later mark needs after each choice
    bad = []
    top = max((m.layer for m in marks), default=0)
    ms = [m for m in marks if m.layer == top]
    texts = [m for m in ms if m.kind in ("text", "cut")]
    boxes = [m for m in ms if m.kind in BOXES]
    names = [m for m in ms if m.kind == "name"]
    cards = [m for m in ms if m.kind == "card"]
    frames = boxes + [m for m in ms if m.kind == "frame"]     # text in these has the frame's edge, not its own
    def card_of(m): return min((c for c in cards if c.page == m.page and c.x - .5 <= m.x < r(c) and c.y - .5 <= m.y < b(c)), key=lambda c: c.w * c.h, default=None)

    # Text: whole, inside its card and the window, apart from other text.
    for t in texts:
        if t.kind == "cut" and not may_be_cut(t): bad.append("cut off: " + name(t))
        if t.kind == "cut": continue
        c = card_of(t)
        if r(t) > W + .5 or (c and (r(t) > r(c) - 7.5 or b(t) > b(c) + .5)): bad.append("outside its card or the window: " + name(t))
        if t.lines > 1 and c and c.w > 400 and r(c) - r(t) > 0.35 * c.w and " / " not in t.text: bad.append("wraps early: " + name(t))
    for i, t in enumerate(texts):
        for u in texts[i + 1:]:
            if t.page == u.page and min(r(t), r(u)) - max(t.x, u.x) > 1 and min(b(t), b(u)) - max(t.y, u.y) > 3.5: bad.append("on top of each other: %s and %s" % (name(t), name(u)))
        for x in boxes:
            if t.page == x.page and not inside(t, x) and min(r(t), r(x)) - max(t.x, x.x) > 1 and min(b(t), b(x)) - max(t.y, x.y) > 3.5: bad.append("runs into a control: %s and %s" % (name(t), name(x)))

    # Boxes: 8 apart, across and down, and 32 tall.
    for i, x in enumerate(boxes):
        if x.kind in ("button", "choices") and abs(x.h - 32) > .5: bad.append("not 32 tall (%.0f): %s" % (x.h, name(x)))
        for z in boxes[i + 1:]:
            if x.page != z.page: continue
            dx, dy = max(x.x, z.x) - min(r(x), r(z)), max(x.y, z.y) - min(b(x), b(z))
            if max(dx, dy) < 7.5: bad.append("less than 8 apart: %s and %s" % (name(x), name(z)))

    # Every switch, slider and row of choices has its name right before it, and they start in one column per list of names.
    def key(n): c = card_of(n); return n.page, round(n.x) - (24 if c and round(n.x - c.x) == 44 else 0)   # a setting listed under another is 24 further in
    lists, rated = {}, {(m.page, round(m.x), round(m.y + 6)) for m in ms if m.kind == "rated"}
    for n in names:
        row = [x for x in boxes if x.page == n.page and same_line(n, x) and x.x > n.x]
        if not row: bad.append("no control on the line of " + name(n)); continue
        x = min(row, key=lambda x: x.x)
        lists.setdefault(key(n), []).append((n, x))
        if x.kind == "switch":
            if len(n.text.split()) > 3: bad.append("a switch's name has 1 to 3 words: " + name(n))
            if not any(same_line(t, x) and 6 <= t.x - r(x) <= 16 and t.text in ("On", "Off", "Game's own") for t in texts): bad.append("no On or Off after the switch of " + name(n))
    for rows in lists.values():
        longest, col = max(r(n) for n, _ in rows), min(x.x for _, x in rows)
        for n, x in rows:
            if abs(x.x - col) > .5: bad.append("not in the column at %.0f: %s" % (col, name(x)))
        if not 8 <= col - longest <= 40: bad.append("the controls start %.0f after the longest name: %s" % (col - longest, name(max(rows, key=lambda p: r(p[0]))[0])))
    for x in boxes:
        if x.kind in ("switch", "slider") and not any(x is c for rows in lists.values() for _, c in rows): bad.append("no name before " + name(x))

    # Room for a later mark: 14 after each choice, 17 left of a switch, and a 16-tall word under both. Only in the settings of a game.
    for n in names:
        if (n.page, round(n.x), round(n.y)) not in rated: continue
        x = next((x for m, x in lists.get(key(n), []) if m is n), None)
        c = card_of(n)
        if not x or not c: continue
        if x.kind == "choices" and r(x) + mark * x.lines > r(c) - 7.5: bad.append("no room for a mark after each choice: " + name(n))
        if x.x - r(n) < 17 + 8: bad.append("no room for a mark before the control: " + name(n))
        for t in texts:
            if t.page == n.page and t.x + 1 > x.x and 0 < t.y - b(x) < 16: bad.append("no room for a word under the control: " + name(t))

    # Buttons in one row are equally wide and fill their card; a lone one fits its text.
    for c in cards:
        if c.w < 400: continue
        rows = []
        for x in sorted((x for x in boxes if x.kind == "button" and x.text and card_of(x) is c), key=lambda x: x.x):
            row = next((q for q in rows if same_line(q[0], x)), None)
            row.append(x) if row else rows.append([x])
        for row in (q for q in rows if len(q) > 1):
            if max(x.w for x in row) - min(x.w for x in row) > 1: bad.append("buttons in a row aren't equally wide: " + ", ".join("%s %.0f" % (x.text, x.w) for x in row))
            if r(c) - r(row[-1]) > 32: bad.append("a row of buttons doesn't fill its card: " + ", ".join(x.text for x in row))

    # Left edges near the page's margin: the same, or clearly apart.
    left = min((c.x for c in cards if c.w > 400), default=None)
    if left is not None:
        edges = {}
        for m in names + [x for x in boxes if x.kind != "switch"] + [t for t in texts if t.kind == "text" and not any(t.page == f.page and inside(t, f) for f in frames) and not any(u is not t and same_line(t, u) and 0 <= t.x - r(u) < 12 for u in texts)]:
            if 0 <= m.x - left < 90 and (top or (m.page and m.y > TABS_END)): edges.setdefault(round(m.x - left), m)
        ks = sorted(edges)
        for p, q in zip(ks, ks[1:]):
            if q - p < 8 and q - p > 1: bad.append("left edges %d apart: %s and %s" % (q - p, name(edges[p]), name(edges[q])))
    return bad
