#!/usr/bin/env python3
"""Changes programs' Make Up in src/mut_params.h (house level rule; never Output, which would also move the dry sound).

    python tools/level_trim.py "Dub Undertow=-2" "Acid Squelch=-1.5" ...      dB added to what is there

Read the misses first: build/dsp_test trim, briefs/level_check, briefs/rack-wave/bin/wet_check."""
import os
import re
import sys

SRC = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src", "mut_params.h")
want = {k: float(v) for k, v in (a.rsplit("=", 1) for a in sys.argv[1:])}
with open(SRC, encoding="utf-8") as f:
    lines = f.read().split("\n")
name = None
for i, line in enumerate(lines):
    m = re.match(r'\s+\{ "([^"]+)"', line)
    name = m.group(1) if m else name
    m = re.match(r"^(.*\S, )(-?[\d.]+f?),(\s{2,})(MTZ_NO_BENDS|[\d, ]+)( \} \},)$", line)
    if m and name in want:
        v = round(float(m.group(2).rstrip("f")) + want.pop(name), 1)
        lines[i] = "%s%s,%s%s%s" % (m.group(1), "0" if v == 0 else "%.1ff" % v, m.group(3), m.group(4), m.group(5))
if want:
    sys.exit("no such program: %s" % list(want))
with open(SRC, "w", encoding="utf-8", newline="\n") as f:
    f.write("\n".join(lines))
