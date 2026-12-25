#!/usr/bin/env python3
"""Mutantz skin: writes skins/ (TUI.json, Q-Links.json, every PNG) from the three baked rack pages, plus page previews.

FILTER, LFO and SOURCE are one 1990s rack, rendered in Blender (tools/dyn_plates.py) with three fronts; the four Q-Link
columns of tools/panel_geom.py run down through both units. This file adds what moves: pointers, values, lit keys, lamps and
the glass (both filter curves; both LFO waves with the running light; both inputs and envelopes). BENT is the family's
circuit board (tools/bent_board.py + bent_spec.py).

Usage:  make_skin.py [<build/params.json> [<out skins dir>]] [--preview <dir>]
After a change to panel_geom.py or panel_paint.py:  python tools/panel_paint.py, then blender -b -P tools/dyn_plates.py
"""
import argparse
import json
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import dyn_skin as D  # noqa: E402
import panel_geom as G  # noqa: E402
import panel_paint as PP  # noqa: E402
import bent_board  # noqa: E402
import bent_spec  # noqa: E402

CHASSIS = os.path.join(HERE, "chassis")
WARM = (246, 244, 250)
FOCUS = (190, 255, 74)
PHOS, PHOS_DIM, UNLIT = (176, 255, 226), (52, 170, 140), (20, 38, 36)      # the glass has one colour
GLOW = {"lime": (190, 255, 74), "cyan": (110, 226, 255)}
COLUMNS, ROWS, STEPS, SPOTS = 20, 16, 16, 20
PX, PY = 13, 7                                                             # one dot's pitch


def response(f, fc, k):
    """the same sum as src/mut_engine.h"""
    w = f / fc
    re, im = 1 - 6 * w * w + w ** 4 + k, 4 * w - 4 * w ** 3
    q = min(k, 4.0) / 4
    return (1 + k) * 10 ** (-6 * q * q / 20) / math.sqrt(re * re + im * im + 1e-6)


def demo():
    """a moment in a groove: what the previews show"""
    d = {"Link": (1, None), "Env Lamp L": (0.8, None), "Env Lamp R": (0.8, None), "LFO Lamp L": (0.9, None), "LFO Lamp R": (0.35, None),
         "LFO Spot L": (0.3, None), "LFO Spot R": (0.75, None), "In Level L": (0.75, None), "In Level R": (0.70, None)}
    for s, fc, k in (("L", 1500, 3.1), ("R", 900, 3.1)):
        for i in range(COLUMNS):
            db = 20 * math.log10(response(40 * 400 ** (i / (COLUMNS - 1)), fc, k))
            d["Curve %s %d" % (s, i + 1)] = (round(max(0, min(1, (db + 30) / 48)) * ROWS) / ROWS, None)
    return d


def dots(w, rows, colour):
    """a column of the glass, 1:1: `rows` = {row from the bottom: colour}"""
    im = Image.new("RGBA", (PX, ROWS * PY), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    for r, c in rows.items():
        y = (ROWS - 1 - r) * PY
        d.rectangle([1, y + 1, w - 2, y + PY - 2], fill=c + (255,))
    _ = colour
    return im


def curve_strip():
    fr = []
    for f in range(ROWS + 1):
        rows = {r: tuple(int(a * (0.45 + 0.55 * (r + 1) / max(f, 1))) for a in PHOS_DIM) for r in range(max(0, f - 1))}
        if f:
            rows[f - 1] = PHOS
        fr.append(dots(PX, rows, None))
    return D.strip_of(fr)


def wave_strip(mirror):
    """the five LFO shapes as dots, one cycle across a half of the glass (time always runs to the right)"""
    fr = []
    for w in PP.WAVES:
        im = Image.new("RGBA", (COLUMNS * PX, ROWS * PY), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        last = None
        for i in range(COLUMNS):
            p = (i + 0.5) / COLUMNS
            v = {"tri": 4 * p if p < .25 else 2 - 4 * p if p < .75 else 4 * p - 4, "square": 1 if p < .5 else -1, "up": 2 * p - 1, "down": 1 - 2 * p,
                 "random": (0.2, -0.8, 0.9, -0.3, 0.55)[int(p * 5)]}[w]
            r = int(round((v * 0.80 + 1) / 2 * (ROWS - 1)))
            run = range(min(r, last), max(r, last) + 1) if last is not None and w in ("square", "random") else [r]
            for q in run:
                y = (ROWS - 1 - q) * PY
                d.rectangle([i * PX + 1, y + 1, i * PX + PX - 2, y + PY - 2], fill=PHOS + (255,))
            last = r
        fr.append(im)
    _ = mirror
    return D.strip_of(fr)


def spot_strip():
    """the light that runs under the wave: one lit column, stored 2 px tall"""
    fr = []
    for f in range(SPOTS):
        im = Image.new("RGBA", (COLUMNS * PX, 2), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        for back, a in ((2, 40), (1, 80), (0, 170)):
            if f - back >= 0:
                d.rectangle([(f - back) * PX + 1, 0, (f - back) * PX + PX - 2, 1], fill=PHOS_DIM + (a,))
        fr.append(im)
    return D.strip_of(fr)


METER_W = 176


def meter_strip(mirror):
    """16 lit bars growing from the outside in, stored 2 px tall"""
    fr = []
    for f in range(STEPS + 1):
        im = Image.new("RGBA", (METER_W, 2), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        for i in range(f):
            x = i * 11
            c = PHOS if i >= f - 1 else tuple(int(a * (0.55 + 0.45 * i / STEPS)) for a in (92, 214, 180))
            d.rectangle([x + 1, 0, x + 8, 1], fill=c + (255,))
        fr.append(im.transpose(Image.FLIP_LEFT_RIGHT) if mirror else im)
    return D.strip_of(fr)


LAMP_BOX = 44


def lamp_strip(colour):
    """a lamp's light over its lens: from out to full, with the halo it throws on the paint"""
    fr, K = [], 4
    n = LAMP_BOX * K
    for f in range(STEPS + 1):
        a = (f / STEPS) ** 0.8
        halo = Image.new("L", (n, n), 0)
        ImageDraw.Draw(halo).ellipse([n / 2 - 11 * K, n / 2 - 11 * K, n / 2 + 11 * K, n / 2 + 11 * K], fill=int(150 * a))
        halo = halo.filter(ImageFilter.GaussianBlur(4.5 * K))
        im = Image.new("RGBA", (n, n), colour + (0,))
        im.putalpha(halo)
        core = Image.new("L", (n, n), 0)
        ImageDraw.Draw(core).ellipse([n / 2 - 8.4 * K, n / 2 - 8.4 * K, n / 2 + 8.4 * K, n / 2 + 8.4 * K], fill=int(255 * a))
        im.paste(Image.new("RGBA", (n, n), colour + (255,)), (0, 0), core.filter(ImageFilter.GaussianBlur(0.8 * K)))
        hot = Image.new("L", (n, n), 0)
        ImageDraw.Draw(hot).ellipse([n / 2 - 4.6 * K, n / 2 - 5.4 * K, n / 2 + 4.6 * K, n / 2 + 3.6 * K], fill=int(220 * a * a))
        im = Image.composite(Image.new("RGBA", (n, n), (255, 255, 246, 255)), im, hot.filter(ImageFilter.GaussianBlur(1.6 * K)))
        fr.append(im.resize((LAMP_BOX, LAMP_BOX), Image.LANCZOS))
    return D.strip_of(fr)


def glass_print(im, page):
    """what stands behind the glass and never changes: the unlit dots and the words"""
    S = 2
    big = Image.new("RGBA", (im.width * S, im.height * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    save, PP.S = PP.S, S
    if page != "source":
        for x0, y0, _x1, _y1 in G.WING:
            for i in range(COLUMNS):
                for r in range(ROWS):
                    d.rectangle([(x0 + i * PX + 1) * S, (y0 + r * PY + 1) * S, (x0 + i * PX + PX - 1) * S - 1, (y0 + r * PY + PY - 1) * S - 1], fill=UNLIT + (255,))
    a, b, y = G.WING[0], G.WING[1], 147
    if page == "filter":
        for hz, w in ((40, "40"), (200, "200"), (1000, "1k"), (5000, "5k")):
            at = PX * (0.5 + (COLUMNS - 1) * math.log(hz / 40) / math.log(400))
            for x in (max(a[0] + at, a[0] + 11), min(b[2] - at, b[2] - 11)):
                PP.text(d, x, y, w, 20, PHOS_DIM, track=0.4)
    elif page == "lfo":
        PP.text(d, a[0], y, "LEFT", 20, PHOS_DIM, anchor="lm", track=1.0)
        PP.text(d, b[2], y, "RIGHT", 20, PHOS_DIM, anchor="rm", track=1.0)
    else:
        for y0, n in ((57, "INPUT"), (117, "ENV")):
            PP.text(d, 640, y0, n, 23, PHOS_DIM, track=0.8)
            for x0, flip in ((394, False), (710, True)):
                for i in range(STEPS):
                    x = x0 + (METER_W - 11 - i * 11 if flip else i * 11)
                    d.rectangle([(x + (2 if flip else 1)) * S, (y0 - 17) * S, (x + (9 if flip else 8)) * S + S - 1, (y0 + 17) * S - 1], fill=UNLIT + (255,))
        PP.text(d, 376, 87, "L", 24, PHOS, track=0, kind="bold")
        PP.text(d, 904, 87, "R", 24, PHOS, track=0, kind="bold")
    PP.S = save
    return Image.alpha_composite(im, big.resize(im.size, Image.LANCZOS))


def linked_strip():
    """bottom middle of the glass: LINKED, lit or out"""
    fr = []
    for on in (False, True):
        im = Image.new("RGBA", (112 * 2, 24 * 2), (0, 0, 0, 0))
        save, PP.S = PP.S, 2
        PP.text(ImageDraw.Draw(im), 56, 12, "LINKED" if on else "UNLINKED", 21, PHOS if on else PHOS_DIM, track=0.8, kind="bold" if on else "semi")
        PP.S = save
        fr.append(im.resize((112, 24), Image.LANCZOS))
    return D.strip_of(fr)


RATE_BOX = (130, 96)                                                       # half the size of the words' picture around a Rate knob
NOTES = [(0, "4 bars"), (2, "1 bar"), (6, "1/4"), (9, "1/8"), (12, "1/16"), (14, "1/32")]          # src/mut_controls.h, kNotes


def rate_words():
    """the print around the Rate knobs: hertz, or notes while SYNC is on"""
    fr = []
    save, PP.S = PP.S, 2
    for marks in (PP.SCALE["Rate"], [(n / 14.0, w) for n, w in NOTES]):
        im = Image.new("RGBA", (RATE_BOX[0] * 4, RATE_BOX[1] * 4), PP.WHITE + (0,))
        d = ImageDraw.Draw(im)
        PP.hero_scale(d, RATE_BOX[0], RATE_BOX[1], marks, 0)
        fr.append(im.resize((RATE_BOX[0] * 2, RATE_BOX[1] * 2), Image.LANCZOS))
    PP.S = save
    return D.strip_of(fr)


def lit_over(off, lit, q, box):
    """the lit key on the dark one's picture; its softer shadow fades out before the edge of the picture"""
    im = off.crop(box)
    m = Image.new("L", im.size, 0)
    ImageDraw.Draw(m).rectangle([q[0] - 4 - box[0], q[1] - 4 - box[1], q[2] + 3 - box[0], q[3] + 3 - box[1]], fill=255)
    soft = m.filter(ImageFilter.GaussianBlur(2.5))
    soft.paste(255, (0, 0), m)
    d = ImageDraw.Draw(soft)
    d.rectangle([0, 0, im.width - 1, im.height - 1], outline=0)
    im.paste(lit.crop(box), (0, 0), soft)
    return im


def key_stack(off, lit, rects, box):
    """a row of keys as one picture per choice: which of them is pressed in"""
    fr = []
    for q in rects:
        fr.append(lit_over(off, lit, q, box).convert("RGBA"))
    return D.strip_of(fr)


def rack_page(sk, pg, fkey, sizes):
    name = pg["name"]
    off = Image.open(os.path.join(CHASSIS, name + ".png")).convert("RGB")
    f = os.path.join(CHASSIS, name + "_lit.png")                          # only where there are keys
    lit = Image.open(f).convert("RGB") if os.path.exists(f) else off
    bg = "bg_%s.png" % name
    sk.asset(bg, glass_print(off.convert("RGBA"), name).convert("RGB"))
    page = sk.page(pg["tab"], fkey, bg)

    def knob(p, cell, at, r, window, height):
        page.knob(p, cell, at, sizes[r], "pointer_%d.png" % r, window, height, WARM, FOCUS, bipolar=PP.bare(p) in PP.BIPOLAR)
    if name == "lfo":
        for i, (x, y) in enumerate(G.HERO):
            page.strip("rate words %d" % i, "Sync", "rate_words.png", (x - RATE_BOX[0], y - RATE_BOX[1], x + RATE_BOX[0], y + RATE_BOX[1]))
    for c, s in enumerate(("L ", "R ")):
        knob(s + pg["hero"][0], G.HERO_CELL[c], G.HERO[c], G.HERO_R, G.HERO_WIN[c], 29)
    for (p, _c, _w), q in zip(pg["strip"], G.STRIP):
        z = G.strip_parts(q)
        knob(p, q, z["knob"], G.STRIP_R, z["window"], 26)
    for c, col in enumerate(pg["cols"]):
        for r, row in enumerate(col):
            q = G.cell(c, r)
            if row[1] == "knob":
                z = G.parts(q)
                knob(row[0], q, z["knob"], G.KNOB_R, z["window"], 29)
            elif row[1] == "pick":
                ks = G.keys(q, len(row[2]))
                box = (ks[0][0] - 6, ks[0][1] - 6, ks[-1][2] + 6, ks[0][3] + 12)
                a = "keys_%s_%s.png" % (row[0][:1].lower(), row[3].split()[-1].lower())
                sk.asset(a, key_stack(off, lit, ks, box), len(ks))
                page.strip(row[0] + " keys", row[0], a, box)
                for i, k in enumerate(ks):
                    page.pick("%s %d" % (row[0], i), row[0], i, len(ks), (k[0] - 3, k[1] - 6, k[2] + 3, k[3] + 12))
            else:
                x0, y0, x1, y1 = [k for k in PP.key_rects(pg) if k[0] == row[0]][0][3]
                box = (x0 - 6, y0 - 6, x1 + 6, y1 + 12)
                n = "key_%s_%s" % (row[2].lower(), row[0][:1].lower())
                sk.asset(n + "_off.png", off.crop(box))
                sk.asset(n + "_on.png", lit_over(off, lit, (x0, y0, x1, y1), box))
                page.switch(row[0], box, n + "_on.png", n + "_off.png")
    for p, col, (x, y) in PP.lamps(pg):
        b = LAMP_BOX // 2
        page.strip(p.lower(), p, "lamp_%s.png" % col, (x - b, y - b, x + b, y + b))
    if name == "filter":
        for i in range(COLUMNS):                                          # bass outside, treble in the middle
            a, b = G.WING
            page.strip("curve l %d" % i, "Curve L %d" % (i + 1), "curve.png", (a[0] + i * PX, a[1], a[0] + (i + 1) * PX, a[3]))
            x = b[0] + (COLUMNS - 1 - i) * PX
            page.strip("curve r %d" % i, "Curve R %d" % (i + 1), "curve.png", (x, b[1], x + PX, b[3]))
        page.strip("linked", "Link", "linked.png", (584, 135, 696, 159))
    elif name == "lfo":
        for s, q in zip("LR", G.WING):
            page.strip("spot " + s, "LFO Spot " + s, "spot.png", q)
            page.strip("wave " + s, s + " Wave", "waves.png", q)
        page.strip("linked", "Link", "linked.png", (584, 135, 696, 159))
    else:
        for y0, p in ((57, "In Level "), (117, "Env Lamp ")):
            page.strip(p + "l", p + "L", "meter_l.png", (394, y0 - 17, 394 + METER_W, y0 + 17))
            page.strip(p + "r", p + "R", "meter_r.png", (710, y0 - 17, 710 + METER_W, y0 + 17))
    for c, col in enumerate(G.columns(pg)):
        page.column(col, G.qrect(c, short=len(col) == 1))


def add_bent(sk):
    board = bent_board.render_page(bent_spec.SPEC).convert("RGB")
    sk.asset("bg_bent.png", board)
    made = bent_board.make_assets(bent_spec.SPEC)
    seg = [w for w in bent_board.widgets(bent_spec.SPEC) if w["kind"] == "bseg"]
    row = (seg[0]["x"], seg[0]["y"], seg[-1]["x"] + seg[-1]["w"], seg[0]["y"] + seg[0]["h"])
    fr = []
    for on in range(len(seg)):                                             # Rail: one picture per choice, under finger-sized keys
        im = Image.new("RGBA", (row[2] - row[0], row[3] - row[1]), (0, 0, 0, 0))
        for w in seg:
            im.paste(made[w["img"] + ("_on.png" if w["idx"] == on else "_off.png")], (w["x"] - row[0], 0))
        fr.append(im)
    sk.asset("bend_rail.png", D.strip_of(fr), len(seg))
    for n, im in made.items():
        if not n.startswith("bend_seg_"):
            sk.asset(n, im, 127 if n == "knob_bend.png" else 1)
    defs, ch, rects = bent_board.tui_page(bent_spec.SPEC, sk.H)
    sk.defs.update(defs)
    pg = sk.page("BENT", 3, "bg_bent.png")
    pg.ch, pg.rects, pg.cols = [c for c in ch if '"Rail ' not in json.dumps(c)], list(rects), bent_spec.qlink_columns(bent_spec.SPEC)
    pg.strip("rail keys", "Rail", "bend_rail.png", row)
    for w in seg:
        pg.pick("Rail %d" % w["idx"], "Rail", w["idx"], w["n"], (w["x"] - 2, w["y"] - 8, w["x"] + w["w"] + 2, w["y"] + w["h"] + 6))
    pg.render = lambda: bent_board.page_with_widgets(board.convert("RGBA"), bent_spec.SPEC, dict(sk.A, **made), bent_spec.DEMO).convert("RGBA")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params", nargs="?", default=os.path.join(PROJ, "build", "params.json"))
    ap.add_argument("out", nargs="?", default=os.path.join(PROJ, "skins"))
    ap.add_argument("--preview", default=os.path.join(PROJ, "docs", "skin-preview"))
    a = ap.parse_args()
    with open(os.path.join(CHASSIS, "scene.json"), encoding="utf-8") as f:
        if json.load(f) != json.loads(json.dumps(PP.scene())):
            sys.exit("make_skin: tools/chassis is out of date: run tools/panel_paint.py, then tools/dyn_plates.py in Blender")
    with open(os.path.join(CHASSIS, "pointer.json"), encoding="utf-8") as f:
        ptr = json.load(f)
    sk = D.Skin("Mutantz", a.params, a.out, demo())
    sk.display = [p for p in sk.P if sk.P[p] >= sk.P["Curve L 1"]]
    ink, white = (26, 18, 40), (250, 250, 250)
    sizes = {}
    for r, frames in ((G.HERO_R, 73), (G.KNOB_R, 101), (G.STRIP_R, 101)):
        sizes[r] = 2 * (r + 8)
        w = 0.055 if r == G.HERO_R else 0.10
        sk.asset("pointer_%d.png" % r, D.pointer(ptr["cap_%d" % r], sizes[r], frames, G.SWEEP, [(0.08, 0.60, w, ink), (0.73, 0.96, w * 1.15, white)]), frames)
    sk.asset("curve.png", curve_strip(), ROWS + 1)
    sk.asset("waves.png", wave_strip(False), 5)
    sk.asset("spot.png", spot_strip(), SPOTS)
    sk.asset("meter_l.png", meter_strip(False), STEPS + 1)
    sk.asset("meter_r.png", meter_strip(True), STEPS + 1)
    sk.asset("rate_words.png", rate_words(), 2)
    sk.asset("linked.png", linked_strip(), 2)
    for c, rgb in GLOW.items():
        sk.asset("lamp_%s.png" % c, lamp_strip(rgb), STEPS + 1)
    pages = G.pages()
    for i, pg in enumerate(pages):
        rack_page(sk, pg, i, sizes)
    if hasattr(bent_spec, "SPEC"):
        add_bent(sk)
    sk.write(a.preview, G.columns(pages[0]))


if __name__ == "__main__":
    main()
