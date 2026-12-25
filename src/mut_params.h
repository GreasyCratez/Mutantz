// mut_params.h - Mutantz: the parameter list and the programs, shared by the plugin and the tests.
//
// SPDX-License-Identifier: MIT
//
// The order is permanent once the plugin is released: append, never insert.
//   0        Output       our own output trim (the MPC nudges parameter 0 on every load: harmless)
//   1        Link         the two sides move together (before the pairs, so a value-by-value restore works)
//   2..14    left side    the front panel, left to right
//   15..27   right side   the same
//   28..39   ours         drive, mix, LFO timing, chop, offset, low cuts, make up
//   40..47   BENT         seven circuit bends and the switch for all of them
//   48..     read-only display values (the glass and the lamps); nothing in the sound reads them
#ifndef MUT_PARAMS_H
#define MUT_PARAMS_H

namespace mtz {

enum : int
{
    kOutput = 0, kLink,
    kL = 2,                 // first parameter of the left side
    kR = 15,                // first parameter of the right side
    kDrive = 28, kMix, kSync, kPhase, kSmooth, kRestart, kChop, kWidth, kOffset, kLowCutL, kLowCutR, kMakeUp,
    kSplit, kCross, kDrip, kMelt, kChoke, kSwap, kRail, kBend,
    kNumUser,               // 48
    kCurveL = kNumUser,     // 20 columns: the left side's response
    kCurveR = kCurveL + 20, // 20 columns: the right side's
    kEnvLampL = kCurveR + 20, kEnvLampR, kLfoLampL, kLfoLampR, kLfoPosL, kLfoPosR, kInL, kInR,
    kNumParams              // 96
};
// offsets inside a side
enum : int { oFrom = 0, oMode, oSens, oAttack, oRelease, oRate, oWave, oDepth, oTo, oSweep, oCutoff, oReso, oVca, kPerSide };
static_assert(kL + kPerSide == kR && kR + kPerSide == kDrive && kNumUser == 48 && kNumParams == 96, "parameter order");

constexpr int kColumns = 20;          // columns of one curve
constexpr int kRows = 16;             // dot rows of the glass
constexpr int kSteps = 16;            // brightness steps of a lamp, positions of a meter
constexpr int kLfoSpots = 20;         // positions of the running dot

enum : int { kFromOwn = 0, kFromBoth, kFromOther, kFromSc1 };
enum : int { kTri = 0, kSquare, kUp, kDown, kRandom };
enum : int { kToVcf = 0, kToBoth, kToVca };

// The partner of a paired control on the other side, or -1.
constexpr int partnerOf(int p)
{
    return p >= kL && p < kR ? p + kPerSide : p >= kR && p < kDrive ? p - kPerSide : p == kLowCutL ? kLowCutR : p == kLowCutR ? kLowCutL : -1;
}

struct Prog { const char* name; float v[kNumUser]; };

// One side: From, Mode (0 Env, 1 Gate), Sens %, Attack ms, Release ms, Rate (0..1 of the knob), Wave, Depth %, To, Sweep %, Cutoff Hz, Reso %, VCA
// Rate is kept as the knob's position because it reads as Hz or as a note value: see mut_controls.h (rateHz, kNotes).
#define MTZ_BOTH(...) __VA_ARGS__, __VA_ARGS__
#define MTZ_NO_BENDS 0, 0, 0, 0, 0, 0, 0, 0
#define MTZ_NOTE(n) ((n) / 14.0f)     // 0 4 bars, 1 2 bars, 2 1 bar, 3 1/2, 4 1/4., 5 1/2T, 6 1/4, 7 1/8., 8 1/4T, 9 1/8, 10 1/16., 11 1/8T, 12 1/16, 13 1/16T, 14 1/32

constexpr Prog kProgs[] = {
    //                    Out Link  one side
    //   Drive Mix  Sync Phase Smooth Restart  Chop Width Offset LowCutL LowCutR MakeUp   bends
    { "Init",             { 0, 1, MTZ_BOTH(1, 0, 55, 5, 180, 0.30f, 0, 12, 0, 45, 420, 45, 0),
        10, 100, 0, 0, 0, 0,        0, 50, 0, 20, 20, 0,      MTZ_NO_BENDS } },
    { "Funk Quack",       { 0, 1, MTZ_BOTH(1, 0, 68, 2, 120, 0.30f, 0, 0, 0, 62, 260, 68, 0),
        15, 100, 0, 0, 0, 0,        0, 50, 0, 20, 20, -0.7f,      MTZ_NO_BENDS } },
    { "Dub Undertow",     { 0, 1, MTZ_BOTH(1, 0, 40, 30, 600, MTZ_NOTE(3), 0, 34, 0, 10, 300, 52, 0),
        25, 100, 1, 60, 0, 0,       0, 50, 0, 20, 20, -2.0f,      MTZ_NO_BENDS } },
    { "Drum Whoosh",      { 0, 1, MTZ_BOTH(1, 0, 62, 90, 420, 0.30f, 0, 0, 0, 78, 170, 58, 0),
        20, 100, 0, 0, 0, 0,        0, 50, 0.6f, 20, 20, -1.0f,   MTZ_NO_BENDS } },
    { "Breaks Opener",    { 0, 1, MTZ_BOTH(1, 0, 58, 1, 90, MTZ_NOTE(2), 0, 22, 0, 55, 520, 40, 0),
        35, 100, 1, 0, 0, 0,        0, 50, 0, 90, 90, -1.5f,      MTZ_NO_BENDS } },
    { "Acid Squelch",     { 0, 1, MTZ_BOTH(1, 0, 60, 1, 160, MTZ_NOTE(1), 0, 20, 0, 48, 240, 84, 0),
        45, 100, 1, 0, 0, 0,        0, 50, 0, 20, 20, -2.0f,      MTZ_NO_BENDS } },
    { "Slow Tide",        { 0, 1, MTZ_BOTH(1, 0, 40, 200, 1200, MTZ_NOTE(0), 0, 60, 0, 0, 900, 30, 0),
        10, 100, 1, 40, 0, 0,       0, 50, 0, 20, 20, 0,      MTZ_NO_BENDS } },
    { "Ping Pong Wings",  { 0, 1, MTZ_BOTH(1, 0, 40, 5, 200, MTZ_NOTE(6), 1, 85, 2, 0, 6000, 15, 0),
        10, 100, 1, 180, 25, 0,     0, 50, 0, 20, 20, 1.5f,      MTZ_NO_BENDS } },
    { "Eighth Chopper",   { 0, 1, MTZ_BOTH(1, 0, 40, 5, 200, MTZ_NOTE(9), 3, 30, 0, 0, 1800, 35, 0),
        20, 100, 1, 0, 0, 0,        90, 55, 0, 20, 20, 0,     MTZ_NO_BENDS } },
    { "House Lift",       { 0, 1, MTZ_BOTH(1, 0, 40, 5, 200, MTZ_NOTE(0), 2, 80, 0, 0, 1100, 48, 0),
        15, 100, 1, 0, 0, 0,        0, 50, 0, 20, 20, -1.0f,      MTZ_NO_BENDS } },
    { "Hat Tickler",      { 0, 1, MTZ_BOTH(1, 0, 50, 1, 60, MTZ_NOTE(12), 4, 45, 0, 20, 2600, 62, 0),
        10, 70, 1, 90, 10, 0,       0, 50, 0, 200, 200, 0.7f,    MTZ_NO_BENDS } },
    { "Gated Room",       { 0, 1, MTZ_BOTH(1, 1, 52, 1, 140, 0.30f, 0, 0, 0, 30, 1600, 20, 1),
        20, 100, 0, 0, 0, 0,        0, 50, 0, 20, 20, 0,      MTZ_NO_BENDS } },
    { "Backwards Wah",    { 0, 1, MTZ_BOTH(1, 0, 60, 8, 260, 0.30f, 0, 0, 0, -65, 5200, 60, 0),
        15, 100, 0, 0, 0, 0,        0, 50, 0, 20, 20, -1.2f,      MTZ_NO_BENDS } },
    { "Rhodes Shimmer",   { 0, 1, MTZ_BOTH(1, 0, 45, 10, 300, 0.60f, 0, 45, 1, 15, 2200, 22, 0),
        5, 80, 0, 180, 0, 0,        0, 50, 0, 20, 20, 1.5f,      MTZ_NO_BENDS } },
    { "Vocal Under Water",{ 0, 1, MTZ_BOTH(1, 0, 45, 40, 500, 0.36f, 0, 18, 0, 25, 520, 35, 0),
        10, 65, 0, 120, 30, 0,      0, 50, 1, 80, 80, 0,      MTZ_NO_BENDS } },
    { "Bass Growler",     { 0, 1, MTZ_BOTH(1, 0, 52, 4, 220, MTZ_NOTE(11), 0, 30, 0, 32, 300, 45, 0),
        60, 100, 1, 0, 0, 1,        0, 50, 0, 20, 20, -2.5f,      MTZ_NO_BENDS } },
    { "Two Minds",        { 0, 0,
        0, 0, 60, 2, 110, 0.42f, 0, 20, 0, 60, 280, 62, 0,
        0, 0, 50, 60, 500, 0.24f, 3, 45, 0, -40, 3000, 40, 0,
        15, 100, 0, 0, 0, 0,        0, 50, 0, 20, 60, -0.7f,      MTZ_NO_BENDS } },
    { "Random Robot",     { 0, 1, MTZ_BOTH(1, 0, 40, 5, 150, MTZ_NOTE(12), 4, 60, 0, 0, 700, 68, 0),
        25, 100, 1, 0, 0, 0,        0, 50, 0, 20, 20, -2.0f,      MTZ_NO_BENDS } },
    { "Kick Key (SC 1)",  { 0, 1, MTZ_BOTH(3, 0, 60, 2, 220, 0.30f, 0, 0, 0, -70, 6000, 30, 0),
        10, 100, 0, 0, 0, 0,        0, 50, 0, 20, 20, 0,      MTZ_NO_BENDS } },
    { "Bent: Split Tongue", { 0, 1, MTZ_BOTH(1, 0, 55, 5, 200, 0.42f, 0, 35, 0, 30, 700, 72, 0),
        20, 100, 0, 90, 0, 0,       0, 50, 0, 20, 20, 0,      75, 0, 0, 0, 0, 0, 0, 1 } },
    { "Bent: Leaky Roof", { 0, 1, MTZ_BOTH(1, 0, 55, 3, 250, MTZ_NOTE(2), 0, 50, 0, 40, 800, 66, 0),
        10, 100, 1, 0, 0, 0,        0, 50, 0, 20, 20, 0,      0, 0, 80, 20, 0, 0, 0, 1 } },
    { "Bent: Cross Talk", { 0, 1, MTZ_BOTH(0, 0, 50, 5, 200, 0.30f, 0, 10, 0, 35, 600, 50, 0),
        30, 100, 0, 180, 0, 0,      0, 50, 1, 20, 20, -3.0f,      0, 70, 0, 0, 0, 55, 0, 1 } },
    { "Bent: Flat Battery", { 0, 1, MTZ_BOTH(1, 0, 50, 5, 260, 0.30f, 0, 15, 0, 35, 900, 40, 0),
        30, 100, 0, 0, 0, 0,        0, 50, 0, 20, 20, -2.0f,      0, 0, 0, 70, 45, 0, 2, 1 } },
};
#undef MTZ_BOTH
#undef MTZ_NO_BENDS
#undef MTZ_NOTE
constexpr int kNumProgs = (int)(sizeof kProgs / sizeof kProgs[0]);

}  // namespace mtz
#endif
