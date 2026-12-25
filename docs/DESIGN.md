# Mutantz: design notes

## What it is modelled on

A stereo analogue filter rack of 1996: two identical channels, each a 24 dB/oct low-pass filter, a level stage, an envelope follower and
an LFO, with links between the sides. The sources (magazine reviews, the manual of a licensed emulation, datasheets of the filter
chip's family, photos that were only looked at) are listed with every number in the builder's plan; no unit was measured.

| Published | Ours |
|---|---|
| Four real poles, -12 dB at the cutoff, 24 dB/oct | -12.0 dB; -24 dB/oct (about -27 near the top of the band at 44.1 kHz) |
| Sings when the feedback passes 12 dB, a pure tone at the cutoff | from about Reso 89 %, within 25 cents |
| About 6 dB lost in the pass band at that point (a data book of the family; which chip is not confirmed) | -5.7 dB at Reso 85 % |
| Cutoff 42 Hz to 22 kHz, LFO about 0.1 to 100 Hz | 40 Hz to 20 kHz, 0.05 to 100 Hz |
| Attack and release: two sources disagree (2 s / 5 s, or 0.5 s / 2 s) | 1 ms to 2 s, 5 ms to 5 s |

Our readings, without a source: how the low-end loss grows between no resonance and singing, the reach of the sweeps (6 octaves
for the envelope, 4 for the LFO), the sensitivity range, the gate's hysteresis.

## Sound

Signal flow at the top of `src/mut_engine.h`: `in > Drive > 4 poles > VCA > Chop > Make Up > safety clip > Mix > Output`.
Zero-delay one-poles with one saturator in the feedback loop; control values every 16 samples, ramped per sample; the follower
reads a quadrature magnitude, so a bass note does not ripple the cutoff.

| Measured (`tests/dsp_test.cpp`) | |
|---|---|
| Resonance peak at Reso 25 / 50 / 75 / 85 % | +4.3 / +10.5 / +20.5 / +28.8 dB |
| Low end lost at the same settings | 0.9 / 2.9 / 5.0 / 5.7 dB |
| Distortion of a -12 dBFS tone at Drive 0 / 50 / 100 | 0.11 / 5.5 / 13.6 % |
| Folded tones at Drive 50 / 100 | -68 / -45 dB |
| Added delay | none |

## Link

A two-way gang, so no Q-Link is ever dead: where the host writes a parameter, its partner is written too (plain atomics); the
screen thread announces the partner. The MPC answers an announcement by writing the value back, possibly late and several at
once, so up to 24 reports of the last 600 ms are remembered per control and their answers dropped (`tests/screen_test.cpp`).

## Screen

`tools/panel_geom.py` (positions, from the Q-Link columns outwards) > `tools/panel_paint.py` (print + parts list) >
`tools/dyn_plates.py` (Blender Cycles) > `tools/make_skin.py` (TUI, Q-Links, previews). `dyn_plates.py` and `dyn_skin.py` came
from Limitz; the colour-capped knob and the lamp are new here. `make_skin.py` stops if the plates are older than the scene.

- One rack, three fronts: hero knobs outside, the glass between them, three rows under it. Yellow cutoff, coral resonance, lime
  envelope, cyan LFO, white for what both sides share.
- The glass: 20 columns x 16 dots a side of the real response, drawn from the same formula as the sound. The numbers around the
  Rate knobs change from hertz to notes with Sync.
- Displays are parameters 48 and up: about 280 announcements a second with everything moving, none in silence.
- BENT: radium mask, two-headed axolotl, `REV GC-135`.
