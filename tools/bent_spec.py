"""bent_spec.py - Mutantz's BENT page: the stereo filter's main board after a circuit bender got to it (drawn by
tools/bent_board.py, the family's shared board; this file only says what is on this board).

The board: two four-pole filter chips (U1 left, U2 right), the envelope followers (U3), the control-voltage amp with its
hold cap (U4), the regulators, the VCA pair (U5), the patch point between the sides and the rail straps. The bends:
  SPLIT   two of the four poles pulled away from the others: the filter speaks with two peaks
  CROSS   each side's sound soldered onto the other side's cutoff voltage
  DRIP    the control voltage held and dropped in steps
  MELT    a regulator on its way out: everything sags and wanders
  CHOKE   the VCA starved of bias: quiet parts sputter and drop out
  SWAP    the two outputs fed back into each other's inputs
  RAIL    15V (stock), 9V, 3V: less and less room before it flattens
  BEND    the toggle that switches all of it in (down = the stock unit)
Radium solder mask, a two-headed axolotl in the copper, REV GC-135.

The two Q-Link columns stand at the edges of the board (Limitz's layout): left Split, Cross, Drip,
Melt; right Choke, Swap, Rail, BEND. Layout, mask and mascot are registered here at import, so bent_board.py stays
identical to the master.
"""
import math

import bent_board as bb

bb.MASKS.setdefault("radium", dict(sub=(16, 44, 14), pour=(46, 98, 38), hi=(58, 116, 46), hi2=(112, 184, 74),
                                   hatch=(98, 164, 66), panel=(14, 32, 14), line=(238, 252, 220),
                                   dim=(218, 240, 196), edge=(10, 28, 8), bevel=(120, 190, 84)))

_mascot_mask = bb.mascot_mask


def _axolotl_mask(kind, x, y, s=1.0):
    """An axolotl with two smiling heads, feathery gills on both, four small feet and one curling tail."""
    if kind != "two-headed axolotl":
        return _mascot_mask(kind, x, y, s)
    from PIL import Image, ImageDraw
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    extras, dots = [], []

    def T(px, py):
        return (x + px * s, y + py * s)

    def ell(cx, cy, rx, ry, fill=255):
        a, b = T(cx, cy)
        bb._ell(d, a, b, rx * s, ry * s, fill)

    def curve(p0, p1, p2, p3, w0, w1, n=50):
        pts = bb.bezier(T(*p0), T(*p1), T(*p2), T(*p3), n)
        for i, (a, b) in enumerate(pts):
            r = (w0 + (w1 - w0) * i / (len(pts) - 1)) * s / 2
            bb._ell(d, a, b, r, r, 255)

    curve((84, 168), (84, 222), (150, 226), (150, 184), 40, 12)                 # the tail with its fin
    curve((150, 184), (150, 162), (128, 164), (132, 182), 12, 5)
    for hx, side in ((46, -1), (122, 1)):
        curve((hx, 62), (hx + side * -2, 92), (84 + side * 14, 96), (84 + side * 8, 122), 34, 46)       # the neck
        ell(hx, 50, 34, 25)                                                     # the head
        for g in (-1, 1):                                                       # three gills on each side, with fringes
            if g == -side:
                spread = ((-52, 26), (-28, 28))                                 # the inner side has less room
            else:
                spread = ((-50, 36), (-20, 40), (12, 36))
            for deg, ln in spread:
                a = math.radians(deg)
                x0, y0 = hx + g * 27, 44 + deg * 0.16
                x1, y1 = x0 + g * ln * math.cos(a), y0 + ln * math.sin(a)
                curve((x0, y0), (x0 + g * ln * 0.4, y0 + (y1 - y0) * 0.2), (x1 - g * 4, y1 + 5), (x1, y1), 7, 3.4, 24)
                for k in range(2, 6):
                    f = k / 5.0
                    px, py = x0 + (x1 - x0) * f, y0 + (y1 - y0) * f
                    nx, ny = -math.sin(a), g * math.cos(a)
                    for e in (-1, 1):
                        curve((px, py), (px, py), (px + e * nx * 6, py + e * ny * 6), (px + e * nx * 7, py + e * ny * 7), 3, 2, 8)
        for e in (-1, 1):                                                       # eyes
            ell(hx + e * 18, 45, 4.6, 4.6, 0)
            dots.append(T(hx + e * 18 + 1, 44) + (1.3 * s,))
        extras.append((bb.bezier(T(hx - 14, 58), T(hx - 6, 66), T(hx + 6, 66), T(hx + 14, 58), 20), 2.4))        # the smile
    ell(84, 140, 31, 42)                                                        # the body
    for fx, fy, side in ((58, 124, -1), (110, 124, 1), (60, 164, -1), (108, 164, 1)):
        curve((fx, fy), (fx + side * 12, fy + 2), (fx + side * 18, fy + 6), (fx + side * 22, fy + 14), 13, 9, 20)
        for t in (-1, 0, 1):
            ell(fx + side * 22 + t * 5, fy + 21, 2.8, 4)
    for px, py, r in ((74, 128, 2.2), (92, 138, 1.8), (80, 152, 1.8), (96, 156, 2.2), (86, 112, 1.7)):
        dots.append(T(px, py) + (r * s,))
    return m, extras, dots


bb.mascot_mask = _axolotl_mask

COL_X = (40, 962)
ROW_Y = (44, 186, 328, 470)
SLOT_HH = bb.SLOT_H


def _slot_box(row, col):
    return COL_X[row], ROW_Y[col], bb.SLOT_W, SLOT_HH


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + SLOT_HH - ROW_Y[0] + 12) for x in COL_X]


bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD, RPAD = bb.SLOT_W + 14, -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + SLOT_HH - 18)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] + 18)


U1 = (450, 92)          # the left filter: four poles (SPLIT)
U3 = (450, 234)          # the envelope followers (CROSS)
U4 = (420, 376)          # the control-voltage amp with its hold cap (DRIP)
REG = (404, 512)         # the regulators (MELT)
U5 = (850, 84)          # the VCA pair (CHOKE)
NODE = (884, 230)        # the patch point between the sides (SWAP)
STRAP = (846, 360)       # the rail straps
U6 = (654, 470)          # the two LFOs


def parts(d, lyr):
    _ = lyr
    bb.dip(d, U1[0], U1[1], 16, 150, 44, ["4 POLES", "L + R"], print_size=14)
    bb.silk_text(d, (U1[0] - 75, U1[1] - 58), "U1", 13)
    bb.dip(d, U3[0], U3[1], 16, 150, 44, ["ENVELOPE", "x2"], print_size=14)
    bb.silk_text(d, (U3[0] - 75, U3[1] - 58), "U3", 13)
    bb.dip(d, U4[0], U4[1], 8, 90, 34, ["CUTOFF", "CV"], print_size=12)
    bb.silk_text(d, (U4[0] + 52, U4[1] - 26), "U4", 13)
    bb.film_box(d, U4[0] + 96, U4[1] + 2, 40, 22, "HOLD")
    bb.electrolytic(d, REG[0] - 26, REG[1] - 4, 16, "470u")
    bb.electrolytic(d, REG[0] + 18, REG[1] - 4, 16, "470u")
    bb.dip(d, REG[0] + 104, REG[1] - 2, 8, 76, 32, ["+ / - 15"], print_size=12)
    bb.silk_text(d, (REG[0] + 112, REG[1] - 54), "PSU", 13)
    bb.dip(d, U6[0], U6[1], 14, 134, 44, ["LFO", "x2"], print_size=14)
    bb.silk_text(d, (U6[0] - 67, U6[1] - 58), "U6", 13)
    bb.dip(d, U5[0], U5[1], 8, 96, 36, ["VCA", "x2"], print_size=12)
    bb.silk_text(d, (U5[0] - 48, U5[1] - 54), "U5", 13)
    bb.body_contact(d, NODE[0], NODE[1], 11)
    bb.resistor(d, NODE[0] - 96, NODE[0] - 24, NODE[1])
    bb.silk_text(d, (NODE[0] - 78, NODE[1] - 28), "R 47", 13)


def on_tape(d, lyr):
    _ = lyr
    for x, r, label in ((STRAP[0] - 60, 15, "15V"), (STRAP[0] - 8, 12, "9V"), (STRAP[0] + 40, 8, "3V")):
        bb.electrolytic(d, x, STRAP[1], r, "")
        bb.silk_text(d, (x, STRAP[1] + 34), label, 13, anchor="ma")


PRODUCT = "Mutantz"
DEMO = {"Split": (0.35, "35 %"), "Cross": (0.6, "60 %"), "Drip": (0.0, "Off"), "Melt": (0.25, "25 %"), "Choke": (0.0, "Off"),
        "Swap": (0.4, "40 %"), "Rail": (1, ""), "Bend": (1, "")}


def _k(name, pad, to, dx):
    return dict(kind="knob", param=name, name=name, pad_dx=dx, to=to, path=bb.route_hv(pad, to))


SPEC = dict(
    mask="radium", title="MUTANTZ", rev="REV GC-135", mascot=("two-headed axolotl", 585, 132, 1.1), seed=135,
    top=[_k("Split", lpad(0), (U1[0] - 56, U1[1] + 26), LPAD), _k("Cross", lpad(1), (U3[0] - 56, U3[1] + 26), LPAD),
         _k("Drip", lpad(2), (U4[0] - 40, U4[1] + 22), LPAD), _k("Melt", lpad(3), (REG[0] - 26, REG[1] + 16), LPAD)],
    bottom=[_k("Choke", rpad(0), (U5[0] + 50, U5[1] - 8), RPAD), _k("Swap", rpad(1), (NODE[0] + 12, NODE[1]), RPAD),
            dict(kind="seg", param="Rail", name="Rail", options=["15V", "9V", "3V"]),
            dict(kind="toggle", param="Bend", name="BEND")],
    traces=[
        [(U1[0], U1[1] + 24), (U1[0], U3[1] - 24)],
        [(U3[0] + 20, U3[1] + 24), (U3[0] + 20, 326), (U4[0] + 10, 326), (U4[0] + 10, U4[1] - 18)],
        [(U4[0], U4[1] + 20), (U4[0], 440), (REG[0] + 90, 440), (REG[0] + 90, REG[1] - 20)],
        [(U5[0], U5[1] + 20), (U5[0], 170), (NODE[0], 170), (NODE[0], NODE[1] - 12)],
        [(STRAP[0] + 40, STRAP[1] - 10), (STRAP[0] + 40, 300), (NODE[0], 300), (NODE[0], NODE[1] + 12)],
        [(REG[0] + 142, REG[1] - 2), (U6[0] - 40, REG[1] - 2), (U6[0] - 40, U6[1] + 24)],
    ],
    parts=parts,
    tape=[(STRAP[0] - 12, STRAP[1] + 2, 176, 46, 0.8, 41)],
    on_tape=on_tape,
    wires=[
        ((U3[0] - 40, U3[1] - 20), (400, 176), (520, 180), (U3[0] + 56, U3[1] - 20), (240, 200, 40)),     # CROSS
        ((U1[0] + 56, U1[1] - 20), (548, 52), (560, 118), (U1[0] + 56, U1[1] + 22), (226, 60, 60)),      # SPLIT
        ((U4[0] + 34, U4[1] + 16), (460, 424), (510, 424), (U4[0] + 110, U4[1] + 14), (60, 160, 236)),    # DRIP
        ((U5[0] - 40, U5[1] + 16), (800, 146), (840, 146), (U5[0] + 16, U5[1] + 16), (240, 240, 236)),    # CHOKE
    ],
    leads=[],
    glue=[(REG[0] - 4, REG[1] + 16, 24, 10)],
    kapton=[(U1[0] - 20, U1[1] + 42, 60, 13, 3, 23)],
    notes=[
        (410, 26, "two tongues", 17, -2),
        (346, 292, "L shakes R", 17, 2),
        (346, 432, "drip drip", 17, -2),
        (346, 574, "running hot", 17, 2),
        (836, 22, "starved", 17, 2),
        (800, 248, "both ways", 17, -3),
        (772, 422, "pick a rail", 17, 2, bb.PAINT_RED),
        (880, 518, "flip it", 19, -4),
    ],
    arrows=[[(924, 548), (938, 547), (954, 540)]],
    skulls=[(936, 440, 9)],
    stars=[(566, 424), (764, 500)],
    tag=(792, 476),
    legend=(584, 578),
)
