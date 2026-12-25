// mut_controls.h - Mutantz: every knob's range, its grid and its text.
//
// SPDX-License-Identifier: MIT
//
// A knob is a position 0..1 on a grid of `steps`; the table turns it into the number the engine gets and into the text
// the MPC shows, so the two cannot disagree. The host sees positions; the programs in mut_params.h are written in real units.
#ifndef MUT_CONTROLS_H
#define MUT_CONTROLS_H

#include "mut_params.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace mtz {

enum class Fmt { Db, Ms, Pct, Off, SignedPct, Hz, LowCut, Rate, Deg, Oct };
enum class Law { Lin, Exp };
struct Control { float lo, hi, def; Law law; int steps; Fmt fmt; };

constexpr Control kCtlOutput  = { -24, 6, 0, Law::Lin, 121, Fmt::Db };
constexpr Control kCtlSens    = { 0, 100, 55, Law::Lin, 101, Fmt::Pct };
constexpr Control kCtlAttack  = { 1, 2000, 5, Law::Exp, 201, Fmt::Ms };
constexpr Control kCtlRelease = { 5, 5000, 180, Law::Exp, 201, Fmt::Ms };
constexpr Control kCtlRate    = { 0, 1, 0.30f, Law::Lin, 141, Fmt::Rate };          // every tenth step is a note value
constexpr Control kCtlDepth   = { 0, 100, 12, Law::Lin, 101, Fmt::Off };
constexpr Control kCtlSweep   = { -100, 100, 45, Law::Lin, 201, Fmt::SignedPct };
constexpr Control kCtlCutoff  = { 40, 20000, 420, Law::Exp, 241, Fmt::Hz };
constexpr Control kCtlReso    = { 0, 100, 45, Law::Lin, 101, Fmt::Pct };
constexpr Control kCtlDrive   = { 0, 100, 10, Law::Lin, 101, Fmt::Off };
constexpr Control kCtlMix     = { 0, 100, 100, Law::Lin, 101, Fmt::Pct };
constexpr Control kCtlPhase   = { 0, 180, 0, Law::Lin, 181, Fmt::Deg };
constexpr Control kCtlSmooth  = { 0, 100, 0, Law::Lin, 101, Fmt::Off };
constexpr Control kCtlWidth   = { 10, 90, 50, Law::Lin, 81, Fmt::Pct };
constexpr Control kCtlOffset  = { -3, 3, 0, Law::Lin, 121, Fmt::Oct };
constexpr Control kCtlLowCut  = { 20, 500, 20, Law::Exp, 101, Fmt::LowCut };
constexpr Control kCtlMakeUp  = { -12, 18, 0, Law::Lin, 301, Fmt::Db };
constexpr Control kCtlBend    = { 0, 100, 0, Law::Lin, 101, Fmt::Off };

// The knob table of a parameter; nullptr for a key or a list.
inline const Control* controlOf(int p)
{
    if (p >= kL && p < kDrive)
        switch ((p - kL) % kPerSide)
        {
            case oSens: return &kCtlSens;
            case oAttack: return &kCtlAttack;
            case oRelease: return &kCtlRelease;
            case oRate: return &kCtlRate;
            case oDepth: return &kCtlDepth;
            case oSweep: return &kCtlSweep;
            case oCutoff: return &kCtlCutoff;
            case oReso: return &kCtlReso;
            default: return nullptr;
        }
    switch (p)
    {
        case kOutput: return &kCtlOutput;
        case kDrive: return &kCtlDrive;
        case kMix: return &kCtlMix;
        case kPhase: return &kCtlPhase;
        case kSmooth: case kChop: return &kCtlSmooth;
        case kWidth: return &kCtlWidth;
        case kOffset: return &kCtlOffset;
        case kLowCutL: case kLowCutR: return &kCtlLowCut;
        case kMakeUp: return &kCtlMakeUp;
        case kSplit: case kCross: case kDrip: case kMelt: case kChoke: case kSwap: return &kCtlBend;
        default: return nullptr;
    }
}

inline float valueAt(const Control& c, int step)
{
    const float t = (float)step / (float)(c.steps - 1);
    return c.law == Law::Lin ? c.lo + (c.hi - c.lo) * t : c.lo * std::pow(c.hi / c.lo, t);
}
inline float positionOf(const Control& c, float v)             // on the grid, 0..1
{
    float t = c.law == Law::Lin ? (v - c.lo) / (c.hi - c.lo) : std::log(v / c.lo) / std::log(c.hi / c.lo);
    t = t > 0.0f ? (t < 1.0f ? t : 1.0f) : 0.0f;
    return (float)std::lround(t * (float)(c.steps - 1)) / (float)(c.steps - 1);
}
inline int stepAt(const Control& c, float position)
{
    const int last = c.steps - 1, k = (int)(position * (float)last + 0.5f);
    return k > 0 ? (k < last ? k : last) : 0;
}

// ---- LFO speed --------------------------------------------------------------------------------------------------
struct Note { const char* name; double beats; };
constexpr Note kNotes[] = { { "4 bars", 16 }, { "2 bars", 8 }, { "1 bar", 4 }, { "1/2", 2 }, { "1/4 dot", 1.5 }, { "1/2 trip", 4.0 / 3.0 },
                            { "1/4", 1 }, { "1/8 dot", 0.75 }, { "1/4 trip", 2.0 / 3.0 }, { "1/8", 0.5 }, { "1/16 dot", 0.375 },
                            { "1/8 trip", 1.0 / 3.0 }, { "1/16", 0.25 }, { "1/16 trip", 1.0 / 6.0 }, { "1/32", 0.125 } };
constexpr int kNumNotes = (int)(sizeof kNotes / sizeof kNotes[0]);
inline float rateHz(float t) { return 0.05f * std::pow(2000.0f, t); }                             // 0.05 .. 100 Hz
inline int noteOf(float t) { const int k = (int)(t * (float)(kNumNotes - 1) + 0.5f); return k > 0 ? (k < kNumNotes ? k : kNumNotes - 1) : 0; }

inline std::string textOf(const Control& c, float v, bool synced = false)
{
    char b[32];
    switch (c.fmt)
    {
        case Fmt::Db: if (std::fabs(v) < 0.05f) return "0 dB"; std::snprintf(b, sizeof b, "%+.1f dB", (double)v); return b;
        case Fmt::Ms:
            if (v < 9.95f) std::snprintf(b, sizeof b, "%.1f ms", (double)v);
            else if (v < 999.5f) std::snprintf(b, sizeof b, "%.0f ms", (double)v);
            else std::snprintf(b, sizeof b, "%.2f s", (double)v * 0.001);
            return b;
        case Fmt::Pct: std::snprintf(b, sizeof b, "%.0f %%", (double)v); return b;
        case Fmt::Off: if (v < 0.5f) return "Off"; std::snprintf(b, sizeof b, "%.0f %%", (double)v); return b;
        case Fmt::SignedPct: if (std::fabs(v) < 0.5f) return "Off"; std::snprintf(b, sizeof b, "%+.0f %%", (double)v); return b;
        case Fmt::LowCut: if (v < 20.3f) return "Off"; std::snprintf(b, sizeof b, "%.0f Hz", (double)v); return b;
        case Fmt::Hz:
            if (v < 99.95f) std::snprintf(b, sizeof b, "%.1f Hz", (double)v);
            else if (v < 999.5f) std::snprintf(b, sizeof b, "%.0f Hz", (double)v);
            else if (v < 9995.0f) std::snprintf(b, sizeof b, "%.2f kHz", (double)v * 0.001);
            else std::snprintf(b, sizeof b, "%.1f kHz", (double)v * 0.001);
            return b;
        case Fmt::Rate:
        {
            if (synced) return kNotes[noteOf(v)].name;
            const double hz = (double)rateHz(v);
            std::snprintf(b, sizeof b, hz < 9.995 ? "%.2f Hz" : "%.1f Hz", hz);
            return b;
        }
        case Fmt::Deg: if (v < 0.5f) return "Together"; if (v > 179.5f) return "Opposite"; std::snprintf(b, sizeof b, "%.0f deg", (double)v); return b;
        case Fmt::Oct: if (std::fabs(v) < 0.02f) return "Even"; std::snprintf(b, sizeof b, "%+.2f oct", (double)v); return b;
    }
    return "";
}

}  // namespace mtz
#endif
