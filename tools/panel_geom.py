"""panel_geom.py - where everything sits on Mutantz's three rack pages, in final screen pixels (1280 x 628). The painter, the
Blender bake and the skin all read this one file. Every page is the same two-unit rack, built from four Q-Link columns:

    ear | HERO L  |  glass: left side     |  glass: right side    | HERO R  | ear
        |         |  knob  (mark)         |  (name)  knob         |         |
    ----+---------+-----------------------+-----------------------+---------+----
    ear | row 1   |  row 1                |  row 1                | row 1   | ear
        | row 2   |  row 2                |  row 2                | row 2   |
        | row 3   |  row 3                |  row 3                | row 3   |
    Q-Link   1             2                        3                  4        (top to bottom)

The right half is the left half in a mirror: knob outside, window inside.
"""
W, H = 1280, 628
SWEEP = 270.0
UNIT1, UNIT2 = (4, 4, 1276, 262), (4, 268, 1276, 624)
EARS = [(28, 36), (28, 230), (1252, 36), (1252, 230), (28, 302), (28, 590), (1252, 302), (1252, 590)]
COLS = [(54, 346), (350, 638), (642, 930), (934, 1226)]
HERO_R, KNOB_R, STRIP_R = 66, 36, 29
HERO = [(200, 124), (1080, 124)]
HERO_WIN = [(136, 212, 264, 250), (1016, 212, 1144, 250)]
HERO_CELL = [(56, 8, 344, 256), (936, 8, 1224, 256)]
GLASS = (356, 14, 924, 160)
STRIP = [(350, 170, 548, 258), (732, 170, 930, 258)]               # the two knobs under the glass
MARK_X, NAME_X = (552, 634), (646, 728)
ROWS = (276, 390, 504)
CELL_H = 112
WING = [(364, 20, 624, 132), (656, 20, 916, 132)]                  # the two halves of the glass: 20 columns x 13, 16 rows x 7
LAMP_R = 9


def cell(c, r):
    return (COLS[c][0], ROWS[r], COLS[c][1], ROWS[r] + CELL_H)


def mirrored(q):
    return q[0] >= W / 2


def parts(q):
    """knob, name (x, y, anchor), window of an ordinary cell"""
    x0, y0, x1, _ = q
    if mirrored(q):
        return dict(knob=(x1 - 56, y0 + 58), name=(x1 - 114, y0 + 25, "rm"), window=(x0 + 14, y0 + 44, x1 - 112, y0 + 88), lamp=(x0 + 28, y0 + 25))
    return dict(knob=(x0 + 56, y0 + 58), name=(x0 + 114, y0 + 25, "lm"), window=(x0 + 112, y0 + 44, x1 - 14, y0 + 88), lamp=(x1 - 28, y0 + 25))


def strip_parts(q):
    x0, y0, x1, _ = q
    if mirrored(q):
        return dict(knob=(x1 - 44, y0 + 46), name=(x1 - 88, y0 + 20, "rm"), window=(x0 + 4, y0 + 35, x1 - 88, y0 + 75))
    return dict(knob=(x0 + 44, y0 + 46), name=(x0 + 88, y0 + 20, "lm"), window=(x0 + 88, y0 + 35, x1 - 4, y0 + 75))


def keys(q, n, gap=6):
    """n keys side by side along the lower part of a cell, 54 px high"""
    x0, y0, x1, _ = q
    a, b = x0 + 12, x1 - 12
    w = (b - a - gap * (n - 1)) // n
    a += ((b - a) - (w * n + gap * (n - 1))) // 2
    return [(a + i * (w + gap), y0 + 42, a + i * (w + gap) + w, y0 + 96) for i in range(n)]


def hero_lamp(side):
    return (88, 238) if side == 0 else (1192, 238)


# ---- what stands where ----------------------------------------------------------------------------------------------
# kinds: knob (colour), pick (words of a row of keys), key (caption, word on the key)
YELLOW, CORAL, LIME, CYAN, WHITE = "yellow", "coral", "lime", "cyan", "white"


def pages():
    def pair(rows):
        """a column of the left half and the same one mirrored on the right"""
        return [[(p[0] + " " + r[0],) + r[1:] for r in rows] for p in ("L", "R")]
    a, d = pair([("Reso", "knob", CORAL, "RESONANCE"), ("Env Sweep", "knob", LIME, "ENV SWEEP"), ("Depth", "knob", CYAN, "LFO DEPTH")])
    b, c = pair([("Sens", "knob", LIME, "SENS"), ("Attack", "knob", LIME, "ATTACK"), ("Release", "knob", LIME, "RELEASE")])
    e, h = pair([("Depth", "knob", CYAN, "LFO DEPTH"), ("Wave", "pick", ("tri", "square", "up", "down", "random"), "WAVE"),
                 ("LFO To", "pick", ("VCF", "BOTH", "VCA"), "LFO MOVES")])
    f = [("Smooth", "knob", CYAN, "SMOOTH"), ("Sync", "key", "SYNC", "RATES IN NOTES"), ("Restart", "key", "RESTART", "ON EVERY HIT")]
    g = [("Chop Width", "knob", CYAN, "CHOP WIDTH"), ("Offset", "knob", WHITE, "L / R APART"), ("Link", "key", "LINK", "BOTH SIDES TOGETHER")]
    i, j = pair([("Low Cut", "knob", LIME, "LOW CUT"), ("Mode", "pick", ("ENV", "GATE"), "FOLLOWS"), ("VCA", "key", "VCA", "ENVELOPE MOVES LEVEL")])
    return [
        dict(name="filter", tab="FILTER", hero=("Cutoff", YELLOW, "CUTOFF"), strip=[("Drive", WHITE, "DRIVE"), ("Mix", WHITE, "MIX")], cols=[a, b, c, d]),
        dict(name="lfo", tab="LFO", hero=("Rate", CYAN, "RATE"), strip=[("Phase", CYAN, "R PHASE"), ("Chop", CYAN, "CHOP")], cols=[e, f, g, h]),
        dict(name="source", tab="SOURCE", hero=("Env From", LIME, "ENV FROM"), strip=[("Make Up", WHITE, "MAKE UP"), ("Output", WHITE, "OUTPUT")], cols=[i, [], [], j]),
    ]


def columns(pg):
    """the Q-Link columns of a page, top to bottom"""
    h = pg["hero"][0]
    c = [[r[0] for r in col] for col in pg["cols"]]
    return [["L " + h] + c[0], [pg["strip"][0][0]] + c[1], [pg["strip"][1][0]] + c[2], ["R " + h] + c[3]]


def qrect(c, short=False):
    x0, x1 = (STRIP[c - 1][0], STRIP[c - 1][2]) if short else COLS[c]
    return (x0 - 1, 6 if c in (0, 3) else 166, x1 + 1, 261 if short else 621)
