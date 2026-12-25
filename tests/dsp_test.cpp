// dsp_test.cpp - Mutantz: the sound against the published numbers, group by group (python tools/run_tests.py).
//   dsp_test <group>            SPDX-License-Identifier: MIT
#include "probe.h"
#include <cstring>

static int bad = 0;
static void check(bool ok, const char* what, double got) { if (!ok) ++bad; std::printf("%s  %-74s %10.3f\n", ok ? "ok  " : "FAIL", what, got); }
static void in(const std::string& what, double got, double lo, double hi) { check(got >= lo && got <= hi, (what + "  [" + std::to_string(lo).substr(0, 7) + " .. " + std::to_string(hi).substr(0, 7) + "]").c_str(), got); }
static double worst(const std::vector<float>& a, const std::vector<float>& b) { double m = 0; for (size_t i = 0; i < a.size(); ++i) m = std::max(m, (double)std::fabs(a[i] - b[i])); return m; }
static double step(const std::vector<float>& x, size_t from) { double m = 0; for (size_t i = std::max<size_t>(from, 1); i < x.size(); ++i) m = std::max(m, (double)std::fabs(x[i] - x[i - 1])); return m; }
static double diffDb(const Run& a, const Run& b)
{ double d = 0, q = 1e-12; for (size_t i = 0; i < a.L.size(); ++i) { d += std::pow(a.L[i] - b.L[i], 2) + std::pow(a.R[i] - b.R[i], 2); q += std::pow(a.L[i], 2) + std::pow(a.R[i], 2); } return 10 * std::log10(d / q + 1e-15); }

// frequency of a steady sine, from its zero crossings
static double pitch(const Run& r, const std::vector<float>& x, double from)
{
    double first = -1, last = -1; int n = 0;
    for (size_t i = (size_t)(from * r.fs) + 1; i < x.size(); ++i)
        if (x[i - 1] < 0 && x[i] >= 0) { const double at = (double)i - x[i] / (x[i] - x[i - 1]); if (first < 0) first = at; else ++n; last = at; }
    return n > 0 ? n * r.fs / (last - first) : 0;
}

static void filter()
{
    for (float fs : { 44100.0f, 48000.0f, 96000.0f })             // four real poles: each -3 dB at the cutoff
    {
        const std::string r = std::to_string((int)fs) + ": ";
        for (float fc : { 100.0f, 1000.0f, 8000.0f }) in(r + "at the cutoff " + std::to_string((int)fc) + " Hz, dB", gainAt(plain(fc), fc, fs), -12.4, -11.7);
        in(r + "slope, dB per octave (1 to 2 kHz, cutoff 100)", gainAt(plain(100), 2000, fs, 0.4f) - gainAt(plain(100), 1000, fs, 0.4f), -24.6, -23.4);
        in(r + "slope near the top (4 to 8 kHz), a little steeper than the circuit", gainAt(plain(500), 8000, fs, 0.4f) - gainAt(plain(500), 4000, fs, 0.4f), -27.5, -23.5);
    }
    in("open and no resonance, 40 Hz, dB", gainAt(plain(20000), 40), -0.1, 0.1);
    in("open and no resonance, 5 kHz, dB", gainAt(plain(20000), 5000), -1.6, 0.1);
    double before = -99;
    for (float r : { 0.0f, 25.0f, 50.0f, 75.0f, 85.0f })          // the peak against the low end: slow, then steep
    {
        const double low = gainAt(plain(1000, r), 50); double peak = -99;
        for (double f = 500; f < 1400; f += 25) peak = std::max(peak, gainAt(plain(1000, r), f, 48000.0f, 0.0004f));
        const float k = loopGain(r * 0.01f); double want = -99;
        for (double f = 500; f < 1400; f += 25) want = std::max(want, toDb(response((float)f, 1000, k)));
        std::printf("      reso %3.0f: k %.2f, low end %+.2f dB, highest %+.2f dB\n", (double)r, (double)k, low, peak);
        check(peak > before, "resonance rises with the knob", peak); before = peak;
        in("the glass draws the measured peak, difference dB", peak - want, -0.6, 0.6);
        in("low end lost, dB = 6 (k/4)^2", low + 6.0 * k * k / 16.0, -0.35, 0.35);
    }
    in("Reso 50 %: low end kept, dB", gainAt(plain(1000, 50), 60), -3.2, 0);
    for (float fs : { 44100.0f, 96000.0f })
        for (float fc : { 60.0f, 440.0f, 3000.0f, 10000.0f })     // knob fully up: a sine at the cutoff
        {
            Run r(fs); Settings s = plain(fc, 100);
            r.go(s, 0.05, noise(0.1f)); r.go(s, 1.9, silence());
            in(std::to_string((int)fs) + ": sings at the cutoff, " + std::to_string((int)fc) + " Hz, cents", 1200 * std::log2(std::max(1.0, pitch(r, r.L, 1.0)) / fc), -25, 25);
            const double a = r.tone(r.L, pitch(r, r.L, 1.0), 1.0, 1.9), rms = r.rms(r.L, 1.0, 1.9);
            in("   how loud, dBFS", toDb(a), -26, -6);
            if (fc < 5000) in("   how pure: everything else, dB", toDb(std::sqrt(std::max(0.0, 2 * rms * rms - a * a)) / a), -200, -30);
        }
    { Run r; Settings s = plain(1000, 85); r.go(s, 0.05, noise(0.1f)); r.go(s, 3, silence()); in("Reso 85 % still dies away, dBFS", toDb(r.rms(r.L, 2.5, 3)), -200, -90); }
    { Run r; r.go(plain(1000, 100), 0.1, noise(0.1f)); r.go(plain(1000, 100), 5, silence()); in("singing stops 3 s into silence, dBFS", toDb(r.rms(r.L, 4, 5)), -200, -100); }
    for (float dr : { 0.0f, 50.0f, 100.0f })                      // distortion and what folds back
    {
        Settings s = plain(20000); s.v[kDrive] = dr; Run r; r.go(s, 1, sine(1000, 0.25f));
        const double a = r.tone(r.L, 1000, 0.5, 1); double h = 0; for (int i = 2; i < 12; ++i) h += std::pow(r.tone(r.L, 1000.0 * i, 0.5, 1), 2);
        const double thd = 100 * std::sqrt(h) / a; std::printf("      drive %3.0f: %.2f %% distortion at -12 dBFS\n", (double)dr, thd);
        in("distortion at -12 dBFS, %", thd, dr == 0 ? 0 : 0.5, dr == 0 ? 0.8 : 40);
        Run q; q.go(s, 1, sine(5000, 0.25f)); const double b = q.tone(q.L, 5000, 0.5, 1);
        double fold = 0; for (double f : { 48000.0 - 35000.0, 48000.0 - 45000.0, 55000.0 - 48000.0 }) fold = std::max(fold, q.tone(q.L, f, 0.5, 1));
        std::printf("      drive %3.0f: loudest folded tone %.1f dB\n", (double)dr, toDb(fold / b));
        in("folded tones under a 5 kHz sine, dB", toDb(fold / b), -200, dr < 60 ? -48 : -26);
    }
}

// the envelope, read from the VCA: a steady tone stepped up and down
static void envelope()
{
    auto shape = [](float at, float rel, bool gate, float hz, float fs) {
        Settings s = plain(20000); s = both(s, oVca, 1); s = both(s, oAttack, at); s = both(s, oRelease, rel); s = both(s, oSens, 80); s = both(s, oMode, gate ? 1.0f : 0.0f);
        auto r = std::make_unique<Run>(fs);
        r->go(s, 0.5, sine(hz, 0.0001f)); r->go(s, 3.0, sine(hz, 0.4f)); r->go(s, 3.0, sine(hz, 0.0001f)); return r; };
    auto level = [](const Run& r, double t) { return r.rms(r.L, t, t + 0.004); };
    for (float fs : { 44100.0f, 96000.0f })
        for (float at : { 20.0f, 200.0f })
        {
            auto r = shape(at, 100, true, 2000, fs); const double full = level(*r, 3.2); double t = 0.5; while (t < 3 && level(*r, t) < 0.632 * full) t += 0.0005;
            in("gate: " + std::to_string((int)at) + " ms attack reaches 63 % after, ms", (t - 0.5) * 1000, at * 0.85 - 3, at * 1.15 + 3);
        }
    {   // release, seen on a side chain key so the tone itself stays
        for (float rel : { 50.0f, 400.0f })
        {
            Settings s = plain(20000); s = both(s, oVca, 1); s = both(s, oAttack, 1); s = both(s, oRelease, rel); s = both(s, oSens, 80); s = both(s, oMode, 1); s = both(s, oFrom, 3);
            Run r; const Source on = sine(500, 0.5f), off = silence(); r.go(s, 0.5, sine(2000, 0.3f), 128, &on); r.go(s, 3, sine(2000, 0.3f), 128, &off);
            const double full = level(r, 0.4); double t = 0.5; while (t < 3 && level(r, t) > 0.368 * full) t += 0.0005;
            in("gate from the side chain: " + std::to_string((int)rel) + " ms release falls to 37 % after, ms", (t - 0.5) * 1000, rel * 0.9 - 2, rel * 1.1 + 14);
        }
    }
    {   // no flutter: a 45 Hz bass with a quick follower
        Settings s = plain(20000); s = both(s, oVca, 1); s = both(s, oAttack, 1); s = both(s, oRelease, 20); s = both(s, oSens, 40); s = both(s, oFrom, 3);
        Run r; const Source bass = sine(45, 0.3f); r.go(s, 2, sine(3000, 0.3f), 128, &bass);
        double lo = 9, hi = 0; for (double t = 1; t < 1.9; t += 0.001) { const double v = r.rms(r.L, t, t + 0.002); lo = std::min(lo, v); hi = std::max(hi, v); }
        in("45 Hz bass, 1 ms / 20 ms: ripple, dB", toDb(hi / lo), 0, 0.6);
    }
    {   // the gate: open above, shut below, no chatter
        Settings s = plain(20000); s = both(s, oVca, 1); s = both(s, oAttack, 1); s = both(s, oRelease, 5); s = both(s, oMode, 1); s = both(s, oSens, 50);
        Run r; r.go(s, 1, sine(1000, 0.5f)); r.go(s, 1, sine(1000, 0.02f));
        in("gate open: gain dB", toDb(r.rms(r.L, 0.5, 1) / 0.35355), -1.0, 0.1); in("gate shut: gain dB", toDb(r.rms(r.L, 1.5, 2) / 0.01414), -200, -60);
    }
    {   // the sweep opens and closes the filter, by up to six octaves
        for (float sw : { 100.0f, -100.0f })
        {
            Settings s = both(plain(sw > 0 ? 200.0f : 8000.0f, 0), oSweep, sw); s = both(s, oSens, 100); s = both(s, oAttack, 1);
            Run r; r.go(s, 1, [](double t, float& l, float& q) { l = q = 0.5f * (float)std::sin(6.2831853 * 100 * t); });
            const float fc = r.e->screen().cutoff[0].load();
            in(sw > 0 ? "Env Sweep +100 %: octaves" : "Env Sweep -100 %: octaves", std::log2(fc / (sw > 0 ? 200.0f : 8000.0f)), sw > 0 ? 5.5 : -6.1, sw > 0 ? 6.1 : -5.5);
        }
    }
    {   // sources: only the left side has sound
        const Source left = [](double t, float& l, float& r) { l = 0.4f * (float)std::sin(6.2831853 * 500 * t); r = 0; };
        const float want[2][3] = { { 1, 1, 0 }, { 0, 1, 1 } };
        for (int f = 0; f < 3; ++f) { Run r; Settings s = both(plain(1000), oFrom, (float)f); s = both(s, oSens, 70); r.go(s, 1, left);
            for (int c = 0; c < 2; ++c) check((r.e->screen().env[c].load() > 0.5f) == (want[c][f] > 0.5f), (std::string("Env From ") + (f == 0 ? "Own" : f == 1 ? "Both" : "Other") + (c ? ", right follower" : ", left follower")).c_str(), r.e->screen().env[c].load()); }
    }
    {   // the low cut keeps a kick out of the follower
        Settings s = both(plain(1000), oSens, 60); Run a; a.go(s, 1, sine(50, 0.3f)); s.v[kLowCutL] = s.v[kLowCutR] = 400; Run b; b.go(s, 1, sine(50, 0.3f));
        in("Low Cut 400 Hz: envelope of a 50 Hz tone falls to", b.e->screen().env[0].load() / a.e->screen().env[0].load(), 0, 0.1);
    }
}

// LFO speed measured on the VCA
static double lfoRate(const Run& r, const std::vector<float>& x, double from)
{
    std::vector<double> v; const double hop = 0.001; for (double t = from; t + hop < (double)x.size() / r.fs; t += hop) v.push_back(r.rms(x, t, t + hop * 2));
    double lo = 9, hi = 0; for (double q : v) { lo = std::min(lo, q); hi = std::max(hi, q); }
    const double mid = 0.5 * (lo + hi); double first = -1, last = -1; int n = 0; bool up = v[0] > mid;
    for (size_t i = 1; i < v.size(); ++i) { const bool u = up ? v[i] > mid - 0.15 * (hi - lo) : v[i] > mid + 0.15 * (hi - lo); if (u && !up) { if (first < 0) first = (double)i; else ++n; last = (double)i; } up = u; }
    return n > 0 ? n / ((last - first) * hop) : 0;
}
static void lfo()
{
    auto vca = [](float rate, int wv) { Settings s = plain(20000); s = both(s, oTo, 2); s = both(s, oDepth, 100); s = both(s, oRate, rate); return both(s, oWave, (float)wv); };
    for (float t : { 0.4f, 0.6f, 0.75f }) { Run r; r.go(vca(t, 0), 8, sine(4000, 0.3f)); in("free: " + std::to_string(rateHz(t)).substr(0, 5) + " Hz, measured / wanted", lfoRate(r, r.L, 0.1) / rateHz(t), 0.98, 1.02); }
    for (double bpm : { 90.0, 140.0 })
        for (int note : { 3, 6, 8, 9, 11, 12 })
        { Run r; r.play(bpm); Settings s = vca((float)note / 14.0f, 1); s.v[kSync] = 1; r.go(s, 8, sine(4000, 0.3f)); in(std::string("synced at ") + std::to_string((int)bpm) + ": " + kNotes[note].name + ", measured / wanted", lfoRate(r, r.L, 0.05) / (bpm / 60.0 / kNotes[note].beats), 0.985, 1.015); }
    {   // the song's position decides the phase: jump into the middle of a bar
        Settings s = vca(6 / 14.0f, 1); s.v[kSync] = 1; Run r; r.play(120); r.clk.ppq = 8.5; r.go(s, 0.2, sine(4000, 0.3f)); Run q; q.play(120); q.clk.ppq = 8.0; q.go(s, 0.2, sine(4000, 0.3f));
        check(r.rms(r.L, 0.05, 0.2) < 0.05 * q.rms(q.L, 0.05, 0.2), "the square is down on the off-beat, up on the beat", r.rms(r.L, 0.05, 0.2) / q.rms(q.L, 0.05, 0.2));
    }
    {   // Phase 180: when one side is up the other is down
        Settings s = vca(0.6f, 0); s.v[kPhase] = 180; Run r; r.go(s, 4, sine(4000, 0.3f)); double lo = 9, hi = 0;
        for (double t = 1; t < 3.9; t += 0.004) { const double v = r.rms(r.L, t, t + 0.004) + r.rms(r.R, t, t + 0.004); lo = std::min(lo, v); hi = std::max(hi, v); }
        in("Phase 180: both sides together stay level, ripple dB", toDb(hi / lo), 0, 0.5);
    }
    {   // the shapes really differ, and Random holds a new value each turn
        std::vector<std::unique_ptr<Run>> r; for (int w = 0; w < 5; ++w) { r.push_back(std::make_unique<Run>()); r.back()->go(vca(0.6f, w), 2, sine(4000, 0.3f)); }
        for (int a = 0; a < 5; ++a) for (int b = a + 1; b < 5; ++b) in("wave " + std::to_string(a) + " against " + std::to_string(b) + ", dB", diffDb(*r[(size_t)a], *r[(size_t)b]), -20, 6);
    }
    {   // Chop at eighths: as many gaps as eighths, Width moves the gap
        Settings s = both(plain(20000), oRate, 9 / 14.0f); s.v[kSync] = 1; s.v[kChop] = 100; Run r; r.play(120); r.go(s, 4, sine(4000, 0.3f));
        in("Chop at 1/8, 120 BPM, Hz", lfoRate(r, r.L, 0.05), 3.95, 4.05); in("Chop 100 %: gap, dB", toDb(r.rms(r.L, 1.15, 1.24) / r.rms(r.L, 1.02, 1.12)), -200, -50);
        s.v[kWidth] = 20; Run q; q.play(120); q.go(s, 4, sine(4000, 0.3f)); in("Chop Width 20 against 50 %: power", std::pow(q.rms(q.L, 1, 3) / r.rms(r.L, 1, 3), 2), 0.36, 0.45);
    }
    {   // Restart: a hit puts the LFO back to its start
        Settings s = vca(0.45f, 3); s.v[kRestart] = 1; s = both(s, oFrom, 3); s = both(s, oSens, 80); const Source hit = [](double t, float& l, float& q) { const double b = std::fmod(t, 0.73); l = q = b > 0.4 && b < 0.45 ? 0.8f * (float)std::sin(6.2831853 * 300 * t) : 0; };
        Run r; r.go(s, 4, sine(4000, 0.3f), 128, &hit); double least = 9; for (int k = 1; k < 5; ++k) least = std::min(least, r.rms(r.L, 0.73 * k + 0.41, 0.73 * k + 0.43) / 0.2121);
        in("Restart: just after every hit the ramp is at the top", least, 0.85, 1.05);
    }
}

static void link()
{
    for (int k = 0; k < kNumProgs; ++k)                            // mono in, linked: the middle stays the middle
    {
        const Settings s = program(k); if (s.v[kLink] < 0.5f || s.v[kPhase] > 0 || s.v[kOffset] != 0 || s.v[kBend] > 0.5f) continue;
        Run r; r.play(120); r.go(s, 2, [src = loop()](double t, float& l, float& q) { src(t, l, q); q = l; });
        check(worst(r.L, r.R) == 0.0, (std::string("mono stays in the middle: ") + kProgs[k].name).c_str(), worst(r.L, r.R));
    }
    { Settings s = plain(1000); s.v[kOffset] = 2; Run r; r.go(s, 0.5, sine(300, 0.1f)); in("Offset +2 oct: right against left, octaves", std::log2(r.e->screen().cutoff[1].load() / r.e->screen().cutoff[0].load()), 1.98, 2.02); }
    { Settings s = program(0); Run r; r.go(s, 1, loop()); in("Both: one envelope for the two sides", std::fabs(r.e->screen().env[0].load() - r.e->screen().env[1].load()), 0, 1e-6); }
    { Settings s = program(programOf("Two Minds")); Run r; r.go(s, 2, sine(200, 0.2f)); in("Link off: the sides go their own way, dB apart", std::fabs(toDb(r.rms(r.L, 1, 2) / r.rms(r.R, 1, 2))), 0.2, 60); }
}

static void clicks()                                              // the largest step between two samples, against a steady run
{
    const Source tone = sine(110, 0.3f); const double calm = [&] { Run r; r.go(plain(2000), 1, tone); return step(r.L, 4800); }();
    struct Case { const char* name; int p; float a, b; };
    const Case cs[] = { { "Cutoff", kL + oCutoff, 60, 18000 }, { "Env Sweep", kL + oSweep, -100, 100 }, { "Mix", kMix, 0, 100 }, { "Output", kOutput, -24, 0 },
                        { "Offset", kOffset, -3, 3 }, { "Sens", kL + oSens, 0, 100 }, { "Drive", kDrive, 0, 30 } };
    for (const Case& c : cs)
    {
        Settings s = plain(2000); Run r;
        for (int k = 0; k < 60; ++k) { s.v[c.p] = k % 2 ? c.a : c.b; if (partnerOf(c.p) >= 0) s.v[partnerOf(c.p)] = s.v[c.p]; r.go(s, 0.0173, tone); }
        in(std::string("jumping ") + c.name + ": largest step against a steady tone", step(r.L, 4800) / calm, 0, 3.0);
    }
    { Settings s = both(both(plain(1500, 40), oRate, 1.0f), oDepth, 100); Run r; r.go(s, 1, tone); in("LFO at 100 Hz, full depth: largest step", step(r.L, 4800) / calm, 0, 9); }
    { Settings s = both(both(both(plain(20000), oRate, 0.6f), oWave, 1), oTo, 2); s = both(s, oDepth, 100); Run r; r.go(s, 1, tone); in("square on the VCA: largest step", step(r.L, 4800) / calm, 0, 4); }
    { Settings s = both(plain(20000), oRate, 0.6f); s.v[kChop] = 100; Run r; r.go(s, 1, tone); in("Chop: largest step", step(r.L, 4800) / calm, 0, 6); }
}

static void bent()
{
    for (int k = 0; k < kNumProgs; ++k)                            // Bend Off: whatever the bends say, not one bit moves
    {
        Settings a = program(k); a.v[kBend] = 0; Settings b = a; for (int p = kSplit; p < kRail; ++p) { a.v[p] = 0; b.v[p] = 77; } a.v[kRail] = 0; b.v[kRail] = 2;
        Run x, y; x.play(110); y.play(110); const Source key = sine(80, 0.4f); x.go(a, 2, loop(), 128, &key); y.go(b, 2, loop(), 128, &key);
        check(worst(x.L, y.L) == 0 && worst(x.R, y.R) == 0, (std::string("Bend Off is bit-identical: ") + kProgs[k].name).c_str(), 0);
    }
    Settings s = program(0); s.v[kBend] = 1; Run zero; zero.go(s, 2, loop()); Settings o = program(0); Run off; off.go(o, 2, loop());
    in("Bend On with every bend at rest is nearly the stock unit, dB", diffDb(off, zero), -200, -60);
    for (int p = kSplit; p < kBend; ++p)
    {
        Settings q = s; q.v[p] = p == kRail ? 2.0f : 100.0f; Run r; r.go(q, 3, loop()); double peak = 0; for (float v : r.L) peak = std::max(peak, (double)std::fabs(v));
        Run z; z.go(s, 3, loop()); in("bend " + std::to_string(p - kSplit) + " is heard, dB", diffDb(z, r), -30, 20); in("   and stays in range, peak", peak, 0.02, 0.985);
    }
}

// Every Q-Link parameter low, middle and high: the sound has to change each time, in at least one ordinary setting.
static void qlinks()
{
    auto base = [](int p) {
        Settings s = program(0); s.v[kLink] = 0;                   // the engine alone: one side at a time
        if (p == kWidth) s.v[kChop] = 80;
        if (p == kRestart) { s = both(s, oDepth, 60); s = both(s, oRate, 0.42f); }
        if (p == kSync) s = both(s, oDepth, 40);
        if (p >= kSplit && p <= kRail) s.v[kBend] = 1;
        if (p == kBend) s.v[kSplit] = 60;
        return s; };
    for (int p = 0; p < kNumUser; ++p)
    {
        if (p == kLink) continue;                                  // a gang of knobs, not a sound: tests/screen_test.cpp turns it
        const Control* k = controlOf(p); const int off = p >= kL && p < kDrive ? (p - kL) % kPerSide : -1;
        const float hi = off == oFrom ? 6.0f : off == oWave ? 4.0f : off == oTo || p == kRail ? 2.0f : 1.0f;
        std::vector<std::unique_ptr<Run>> r; const Source key = [](double t, float& l, float& q) { l = q = 0.6f * (float)(std::sin(440 * t) * std::exp(-std::fmod(t, 0.375) * 9)); };
        for (int j = 0; j < 3; ++j)
        {
            Settings s = base(p); s.v[p] = k ? valueAt(*k, j * (k->steps - 1) / 2) : off == oFrom ? (float)(j + (j > 1)) : (float)(int)(hi * (float)j * 0.5f + 0.01f);     // Own, Both, SC 1
            r.push_back(std::make_unique<Run>()); r.back()->play(120); r.back()->go(s, 2, loop(), 128, &key);
        }
        const bool two = !k && hi < 1.5f; const double a = diffDb(*r[0], *r[two ? 2 : 1]), b = two ? a : diffDb(*r[1], *r[2]);
        char t[96]; std::snprintf(t, sizeof t, "parameter %2d: low to middle, middle to high are heard, dB (the smaller)", p); check(std::min(a, b) > -55, t, std::min(a, b));
    }
}

static void robust()
{
    const Settings def = program(0);
    { Settings s = def; s.v[kMix] = 0; Run r; std::vector<float> want; const Source src = loop(); r.go(s, 1, [&](double t, float& l, float& q) { src(t, l, q); want.push_back(l); }); check(worst(r.L, want) == 0, "Mix 0 is the input, bit for bit", worst(r.L, want)); }
    { Run a, b, c; a.play(120); b.play(120); c.play(120); Settings s = program(programOf("Dub Undertow")); a.go(s, 2, loop(), 128); b.go(s, 2, loop(), 1); c.go(s, 2, loop(), 512); in("blocks of 1 and 512 sound like 128, largest difference", std::max(worst(a.L, b.L), worst(a.L, c.L)), 0, 2e-3); }
    for (float fs : { 44100.0f, 48000.0f, 96000.0f })
        for (int turn = 0; turn < 3; ++turn)                       // all knobs at random, a new set every block
        {
            Run r(fs); r.play(133); Noise n; n.s = 77u + (uint32_t)turn; const Source src = turn == 1 ? noise(1.0f) : loop(), key = noise(0.5f);
            for (int b = 0; b < 1500; ++b) { Settings s; for (int p = 0; p < kNumUser; ++p) { const Control* k = controlOf(p); const float u = 0.5f + 0.5f * n.next(); const int off = p >= kL && p < kDrive ? (p - kL) % kPerSide : -1; s.v[p] = k ? valueAt(*k, stepAt(*k, turn == 2 ? std::round(u) : u)) : std::floor(u * (off == oFrom ? 6.99f : off == oWave ? 4.99f : off == oTo || p == kRail ? 2.99f : 1.99f)); } r.go(s, 128 / (double)fs + 1e-9, src, 128, &key); }
            double peak = 0; bool fine = true; for (float v : r.L) { fine = fine && std::isfinite(v); peak = std::max(peak, (double)std::fabs(v)); }
            check(fine && peak < 2.1, "random knobs every block: finite, peak", peak);
        }
    { Run r; r.go(def, 0.2, [](double t, float& l, float& q) { l = t > 0.1 && t < 0.11 ? NAN : 0.1f; q = t > 0.1 && t < 0.11 ? INFINITY : -1e30f; }); r.go(def, 1, sine(200, 0.2f)); bool fine = true; for (size_t i = (size_t)(0.5 * r.fs); i < r.L.size(); ++i) fine = fine && std::isfinite(r.L[i]) && std::isfinite(r.R[i]); check(fine && r.rms(r.L, 0.6, 1.1) > 0.02, "NaN, infinity and 1e30 at the input pass by", r.rms(r.L, 0.6, 1.1)); }
    for (int k = 0; k < kNumProgs; ++k) { Run r; r.play(120); r.go(program(k), 0.5, loop()); r.go(program(k), 6, silence()); const double q = toDb(r.rms(r.L, 5.5, 6.5) + r.rms(r.R, 5.5, 6.5)); if (q > -100) check(false, kProgs[k].name, q); }
    { Run r; r.go(def, 1, silence()); check(r.rms(r.L, 0, 1) == 0, "silence in, silence out", r.rms(r.L, 0, 1)); }
}

static double kLoud(const std::vector<float>& a, const std::vector<float>& b, float fs) { gcd::KWeight w; w.prepare(fs); double q = 0; for (size_t i = 0; i < a.size(); ++i) { const double l = w.tick(0, a[i]), r = w.tick(1, b[i]); if (i > (size_t)fs) q += l * l + r * r; } return 10 * std::log10(q / (double)a.size() + 1e-12); }
static void programs()
{
    for (int k = 0; k < kNumProgs; ++k)
        for (float fs : { 44100.0f, 48000.0f, 96000.0f })
        {
            Run r(fs); r.play(120); std::vector<float> a, b; const Source src = loop(), key = loop();
            r.go(program(k), 4, [&](double t, float& l, float& q) { src(t, l, q); a.push_back(l); b.push_back(q); }, 128, &key);
            double peak = 0; bool fine = true; for (size_t i = 0; i < r.L.size(); ++i) { fine = fine && std::isfinite(r.L[i]) && std::isfinite(r.R[i]); peak = std::max(peak, (double)std::max(std::fabs(r.L[i]), std::fabs(r.R[i]))); }
            const double d = kLoud(r.L, r.R, fs) - kLoud(a, b, fs);
            check(fine && peak < 0.985 && d > -7 && d < 3.5, (std::string(kProgs[k].name) + " at " + std::to_string((int)fs) + ": loudness against the input, dB").c_str(), d);
        }
}

static void trim() { for (int k = 0; k < kNumProgs; ++k) { Run r; r.play(120); std::vector<float> a, b; const Source src = loop(), key = loop(); r.go(program(k), 8, [&](double t, float& l, float& q) { src(t, l, q); a.push_back(l); b.push_back(q); }, 128, &key); std::printf("%.2f %s\n", kLoud(r.L, r.R, r.fs) - kLoud(a, b, r.fs), kProgs[k].name); } }

int main(int argc, char** argv)
{
    if (argc > 1 && std::string(argv[1]) == "trim") { trim(); return 0; }       // for tools/level_trim.py
    const std::string g = argc > 1 ? argv[1] : "";
    struct { const char* n; void (*f)(); } all[] = { { "filter", filter }, { "envelope", envelope }, { "lfo", lfo }, { "link", link }, { "clicks", clicks }, { "bent", bent }, { "qlinks", qlinks }, { "robust", robust }, { "programs", programs } };
    for (auto& a : all) if (g.empty() || g == a.n) { a.f(); std::printf("%s: %d failed\n", a.n, bad); }
    return bad ? 1 : 0;
}
