"""panel_paint.py - Mutantz's print (3x screen pixels) and the list of parts for tools/dyn_plates.py.

    python tools/panel_paint.py          writes build/chassis/print_<page>.png, key pictures and scene.json

A saturated ultraviolet front with white silkscreen: the loud colours studio boxes wore in the 1990s, two mirrored halves,
colour-coded caps (yellow cutoff, coral resonance, lime envelope, cyan LFO, white for what both sides share). The two
lighter halves of the paint end in a filter's slope. Our own names and scales, the Greasy.wtf mark (tools/gc_mark.py), no maker or product name.
"""
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gc_mark  # noqa: E402
import panel_geom as G  # noqa: E402

S = 3
FACE = (44, 16, 112)
WING = (84, 38, 182)
WHITE = (246, 244, 250)
SOFT = (206, 194, 236)
LIME = (190, 255, 74)
OUT = os.path.join(os.path.dirname(HERE), "build", "chassis")
FONTS = {"semi": "BarlowSemiCondensed-SemiBold.ttf", "medium": "BarlowSemiCondensed-Medium.ttf", "bold": "TitilliumWeb-Bold.ttf",
         "black": "TitilliumWeb-Black.ttf"}


def font(size, kind="semi"):
    return ImageFont.truetype(os.path.join(HERE, "fonts", FONTS[kind]), int(round(size * S)))


def width(s, size, track=0.6, kind="semi"):
    f = font(size, kind)
    return sum(f.getlength(c) for c in s) / S + track * (len(s) - 1)


def text(d, x, y, s, size, fill=WHITE, anchor="mm", track=0.6, kind="semi"):
    f = font(size, kind)
    w = width(s, size, track, kind)
    cx = x - w / 2.0 if anchor[0] == "m" else x - w if anchor[0] == "r" else x
    for c in s:
        d.text((cx * S, y * S), c, font=f, fill=fill, anchor="l" + anchor[1])
        cx += f.getlength(c) / S + track
    return w


def polar(cx, cy, r, deg):
    a = math.radians(deg)
    return cx + r * math.sin(a), cy - r * math.cos(a)


def hero_scale(d, x, y, marks, minor):
    """marks = [(0..1 of the travel, word)], small dots between them"""
    for i in range(minor):
        px, py = polar(x, y, G.HERO_R + 7, -G.SWEEP / 2 + G.SWEEP * i / max(1, minor - 1))
        d.ellipse([(px - 1.1) * S, (py - 1.1) * S, (px + 1.1) * S, (py + 1.1) * S], fill=SOFT)
    for t, m in marks:
        a = -G.SWEEP / 2 + G.SWEEP * t
        p, q = polar(x, y, G.HERO_R + 4, a), polar(x, y, G.HERO_R + 11, a)
        d.line([p[0] * S, p[1] * S, q[0] * S, q[1] * S], fill=WHITE, width=int(2.6 * S))
        w = width(m, 18, 0)
        px, py = polar(x, y, G.HERO_R + 20, a)
        px += math.sin(math.radians(a)) * max(0.0, w / 2 - 6)
        text(d, px, py, m, 18, WHITE, track=0)


def small_scale(d, x, y, r0, bipolar=False):
    for i in range(11):
        a = -G.SWEEP / 2 + G.SWEEP * i / 10
        major = i in (0, 5, 10)
        p, q = polar(x, y, r0 + 4, a), polar(x, y, r0 + (11 if major else 8), a)
        d.line([p[0] * S, p[1] * S, q[0] * S, q[1] * S], fill=WHITE if major else SOFT, width=int((2.4 if major else 1.4) * S))
    if bipolar:                                                   # zero in the middle
        p = polar(x, y, r0 + 9, 0)
        d.ellipse([(p[0] - 3) * S, (p[1] - 3) * S, (p[0] + 3) * S, (p[1] + 3) * S], fill=WHITE)


def face():
    """the paint: ultraviolet with a fine satin grain; the two lighter halves end in a low-pass slope"""
    h, w = G.H * S, G.W * S
    wing = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(wing)
    pts = [(356 + 236 * (y / G.H) ** 1.7, y) for y in range(0, G.H + 1, 4)]      # a filter's slope, falling into the middle
    for flip in (False, True):
        edge = G.W if flip else 0
        d.polygon([(edge * S, 0)] + [((G.W - x if flip else x) * S, y * S) for x, y in pts] + [(edge * S, h)], fill=255)
    k = np.asarray(wing.filter(ImageFilter.GaussianBlur(1.0)), np.float32)[..., None] / 255.0
    im = np.array(FACE, np.float32) * (1 - k) + np.array(WING, np.float32) * k
    rng = np.random.default_rng(23)
    fine = np.asarray(Image.fromarray((rng.random((h // 2, w // 2)) * 255).astype(np.uint8)).resize((w, h), Image.BILINEAR), np.float32)
    im = im + ((fine - 127) * 0.030)[..., None]
    return Image.fromarray(np.clip(im, 0, 255).astype(np.uint8))


def wave_icon(d, box, kind, fill, wd):
    x0, y0, x1, y1 = box
    w, h = x1 - x0, y1 - y0
    P = {"tri": [(0, .5), (.25, 0), (.75, 1), (1, .5)], "square": [(0, 1), (0, 0), (.5, 0), (.5, 1), (1, 1), (1, 0)],
         "up": [(0, 1), (1, 0), (1, 1)], "down": [(0, 1), (0, 0), (1, 1)],
         "random": [(0, .6), (.2, .6), (.2, .1), (.4, .1), (.4, .9), (.6, .9), (.6, .35), (.8, .35), (.8, .7), (1, .7)]}[kind]
    d.line([((x0 + a * w) * S, (y0 + b * h) * S) for a, b in P], fill=fill, width=int(wd * S), joint="curve")


WAVES = ("tri", "square", "up", "down", "random")


def key_face(size, lit, word):
    """a moulded key: its word (or its wave) and a lamp slit under it"""
    w, h = int(size[0] * S), int(size[1] * S)
    g = np.linspace(1.18, 0.86, h, dtype=np.float32)[:, None, None]
    base = np.array((62, 56, 78) if not lit else (34, 30, 46), np.float32)
    im = Image.fromarray(np.clip(np.broadcast_to(base * g, (h, w, 3)), 0, 255).astype(np.uint8)).convert("RGB")
    d = ImageDraw.Draw(im)
    col = LIME if lit else WHITE
    if word in WAVES:
        wave_icon(d, (size[0] / 2 - 14, 11, size[0] / 2 + 14, 31), word, col, 2.6)
    else:
        text(d, size[0] / 2, size[1] / 2 - 6, word, 24, col, kind="bold", track=0.6)
    sw, y = min(size[0] - 18, 60), size[1] - 11
    d.rounded_rectangle([(size[0] / 2 - sw / 2) * S, (y - 2.8) * S, (size[0] / 2 + sw / 2) * S, (y + 2.8) * S], radius=2.8 * S,
                        fill=LIME if lit else (24, 20, 34))
    return im


def key_name(word, q):
    return "key_%s_%d" % (word.lower(), q[2] - q[0])


SCALE = {
    "Cutoff": [(math.log(f / 40.0) / math.log(500.0), n) for f, n in ((40, "40"), (100, "100"), (250, "250"), (1000, "1k"), (2500, "2.5k"), (7000, "7k"), (20000, "20k"))],
    "Rate": [(math.log(f / 0.05) / math.log(2000.0), n) for f, n in ((0.05, ".05"), (0.2, ".2"), (1, "1"), (5, "5"), (20, "20"), (100, "100"))],
    "Env From": [(i / 6.0, n) for i, n in enumerate(("OWN", "BOTH", "OTHER", "SC 1", "SC 2", "SC 3", "SC 4"))],
}
BIPOLAR = ("Env Sweep", "Offset")


def bare(p):
    return p[2:] if p[:2] in ("L ", "R ") else p


def signal_path(d):
    """SOURCE, lower middle: what goes where, as print"""
    y = 372
    boxes = [("DRIVE", 404, 96), ("FILTER", 532, 108), ("LEVEL", 660, 96), ("CHOP", 776, 84), ("MIX", 880, 72)]
    text(d, 640, 298, "THE WAY THROUGH", 24, track=1.6)
    d.line([358 * S, y * S, 926 * S, y * S], fill=WHITE, width=int(2.4 * S))
    for n, x, w in boxes:
        d.rounded_rectangle([(x - w / 2) * S, (y - 24) * S, (x + w / 2) * S, (y + 24) * S], radius=6 * S, fill=(40, 14, 100), outline=WHITE, width=int(2.4 * S))
        text(d, x, y, n, 22, track=0.4)
        if n in ("FILTER", "LEVEL"):
            text(d, x, y - 38, "VCF" if n == "FILTER" else "VCA", 22, SOFT, track=0.6)
    low = 482
    for n, x, w, col in (("ENVELOPE", 484, 150, (190, 255, 74)), ("LFO", 704, 110, (110, 226, 255))):
        d.rounded_rectangle([(x - w / 2) * S, (low - 24) * S, (x + w / 2) * S, (low + 24) * S], radius=6 * S, fill=col)
        text(d, x, low, n, 23, (36, 14, 84), track=0.6, kind="bold")
    def arrow(pts, col):
        d.line([(a * S, b * S) for a, b in pts], fill=col, width=int(2.4 * S), joint="curve")
        a, b = pts[-1]
        d.polygon([(a * S, b * S), ((a - 6) * S, (b + 11) * S), ((a + 6) * S, (b + 11) * S)], fill=col)
    e, lf = (190, 255, 74), (110, 226, 255)
    arrow([(512, low - 24), (512, y + 25)], e)
    arrow([(540, low - 24), (540, 440), (640, 440), (640, y + 25)], e)
    arrow([(672, low - 24), (672, 418), (556, 418), (556, y + 25)], lf)
    arrow([(690, low - 24), (690, y + 25)], lf)
    arrow([(738, low - 24), (738, 440), (776, 440), (776, y + 25)], lf)
    text(d, 640, 548, "SC 1 - 4: ANOTHER TRACK OPENS THE FILTER", 22, track=0.4)
    text(d, 640, 580, "NEEDS SC SEND ON THAT TRACK", 22, SOFT, track=0.4)


def paint(pg):
    im = face()
    d = ImageDraw.Draw(im)
    for c, (x, y) in enumerate(G.HERO):
        name, _col, words = pg["hero"]
        hero_scale(d, x, y, SCALE[name] if name != "Rate" else [], {"Env From": 0, "Rate": 15}.get(name, 28))      # Rate has two scales: make_skin.rate_words
        q = G.HERO_CELL[c]
        if c == 0:
            text(d, q[0] + 8, 24, words, 24, anchor="lm", track=0.8)
        else:
            text(d, q[2] - 8, 24, words, 24, anchor="rm", track=0.8)
        text(d, 64 if c == 0 else 1216, 208, "LEFT" if c == 0 else "RIGHT", 22, LIME, anchor="lm" if c == 0 else "rm", track=0.6)
    for (_p, _c, words), q in zip(pg["strip"], G.STRIP):
        p = G.strip_parts(q)
        small_scale(d, *p["knob"], G.STRIP_R, bare(_p) in BIPOLAR)
        text(d, p["name"][0], p["name"][1], words, 22, anchor=p["name"][2], track=0.4)
    for c, col in enumerate(pg["cols"]):
        for r, row in enumerate(col):
            q = G.cell(c, r)
            if row[1] == "knob":
                p = G.parts(q)
                small_scale(d, *p["knob"], G.KNOB_R, bare(row[0]) in BIPOLAR)
                text(d, p["name"][0], p["name"][1], row[3], 23, anchor=p["name"][2], track=0.5)
            else:
                text(d, (q[0] + q[2]) / 2, q[1] + 24, row[3], 22, track=0.6)
    # the middle of the front: the mark, the name
    m = gc_mark.mask((G.MARK_X[1] - G.MARK_X[0]) * S)
    im.paste(Image.new("RGB", m.size, WHITE), (G.MARK_X[0] * S, int(214 * S - m.height / 2)), m)
    size = 26.0
    while width("MUTANTZ", size, 0.4, "black") > G.NAME_X[1] - G.NAME_X[0]:
        size -= 0.25
    text(d, sum(G.NAME_X) / 2, 206, "MUTANTZ", size, track=0.4, kind="black")
    text(d, sum(G.NAME_X) / 2, 229, "FILTER x2", 17, SOFT, track=0.2)
    if pg["name"] == "source":
        signal_path(d)
    im.save(os.path.join(OUT, "print_%s.png" % pg["name"]))


def key_rects(pg):
    """[(parameter, choice, words, rectangle)] of every key on a page"""
    out = []
    for c, col in enumerate(pg["cols"]):
        for r, row in enumerate(col):
            if row[1] == "pick":
                out += [(row[0], i, w, k) for i, (w, k) in enumerate(zip(row[2], G.keys(G.cell(c, r), len(row[2]))))]
            elif row[1] == "key":
                x0, y0, x1, _ = G.cell(c, r)
                out.append((row[0], 0, row[2], (x0 + 58, y0 + 42, x1 - 58, y0 + 96)))
    return out


def lamps(pg):
    """[(display parameter, colour, centre)]"""
    out = []
    for c, s in ((0, "L"), (3, "R")):
        if pg["name"] == "filter":
            out += [("Env Lamp " + s, "lime", G.parts(G.cell(c, 1))["lamp"]), ("LFO Lamp " + s, "cyan", G.parts(G.cell(c, 2))["lamp"])]
        else:
            out.append((("LFO Lamp " if pg["name"] == "lfo" else "Env Lamp ") + s, "cyan" if pg["name"] == "lfo" else "lime", G.hero_lamp(0 if c == 0 else 1)))
    return out


def scene():
    side, out = [58, 26, 130], []
    for pg in G.pages():
        parts = []
        for q in (G.UNIT1, G.UNIT2):
            parts.append(dict(kind="print", picture="print_%s.png" % pg["name"], q=q, side=side, bevel=0.035, mat=dict(rough=0.46, spec=0.32)))
        for x, y in G.EARS:
            parts.append(dict(kind="hole", q=(x - 15, y - 8, x + 15, y + 8)))
            parts.append(dict(kind="screw", x=x, y=y, r=11))
        for (x, y), w in zip(G.HERO, G.HERO_WIN):
            parts.append(dict(kind="knob", style="cap", colour=pg["hero"][1], x=x, y=y, r=G.HERO_R))
            parts.append(dict(kind="window", q=w))
        for (_p, col, _w), q in zip(pg["strip"], G.STRIP):
            p = G.strip_parts(q)
            parts.append(dict(kind="knob", style="cap", colour=col, x=p["knob"][0], y=p["knob"][1], r=G.STRIP_R))
            parts.append(dict(kind="window", q=p["window"]))
        for c, col in enumerate(pg["cols"]):
            for r, row in enumerate(col):
                if row[1] == "knob":
                    p = G.parts(G.cell(c, r))
                    parts.append(dict(kind="knob", style="cap", colour=row[2], x=p["knob"][0], y=p["knob"][1], r=G.KNOB_R))
                    parts.append(dict(kind="window", q=p["window"]))
        parts.append(dict(kind="glass", q=G.GLASS))
        for _p, _i, w, q in key_rects(pg):
            n = key_name(w, q)
            parts.append(dict(kind="key", q=q, picture=n + ".png", lit=n + "_lit.png", side=(34, 30, 46)))
        for _p, col, (x, y) in lamps(pg):
            parts.append(dict(kind="lamp", x=x, y=y, r=G.LAMP_R, colour=col))
        out.append(dict(name=pg["name"], parts=parts))
    look = dict(sky=(0.19, 0.18, 0.22), sky_power=0.7, exposure=0.42, lights=[
        [(-8, 6, 15), 900, (1.0, 0.97, 0.94), 9, 6], [(2, -12, 9), 380, (1.0, 0.98, 0.98), 14, 4],
        [(12, 2, 7), 300, (0.92, 0.94, 1.0), 4, 8], [(0, 10, 7), 320, (1.0, 0.96, 0.92), 13, 1.2]])
    return dict(look=look, pages=out)


def main():
    os.makedirs(OUT, exist_ok=True)
    for pg in G.pages():
        paint(pg)
        for _p, _i, w, q in key_rects(pg):
            for lit in (False, True):
                key_face((q[2] - q[0], q[3] - q[1]), lit, w).save(os.path.join(OUT, key_name(w, q) + ("_lit" if lit else "") + ".png"))
    with open(os.path.join(OUT, "scene.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(scene(), f, indent=1)
    print("panel_paint: three prints, the keys and scene.json in build/chassis")


if __name__ == "__main__":
    main()
