// probe.h - small helpers shared by the Mutantz tests. SPDX-License-Identifier: MIT
#pragma once
#include "mut_engine.h"
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>
using namespace mtz;
using Source = std::function<void(double, float&, float&)>;
inline Settings program(int k) { Settings s; std::copy(kProgs[k].v, kProgs[k].v + kNumUser, s.v); return s; }
inline int programOf(const char* name) { for (int k = 0; k < kNumProgs; ++k) if (std::string(kProgs[k].name) == name) return k; return -1; }
inline Settings both(Settings s, int off, float v) { s.v[kL + off] = v; s.v[kR + off] = v; return s; }
inline Settings plain(float cutoff = 1000, float reso = 0)       // everything out of the way: just the filter
{
    Settings s = program(0);
    for (int c : { kL, kR }) { s.v[c + oDepth] = 0; s.v[c + oSweep] = 0; s.v[c + oCutoff] = cutoff; s.v[c + oReso] = reso; }
    s.v[kDrive] = 0;
    return s;
}
struct Run
{
    std::unique_ptr<Engine> e{ new Engine }; float fs; Clock clk; double t = 0; std::vector<float> L, R, key;
    explicit Run(float rate = 48000.0f) : fs(rate) { e->prepare(rate); }
    void play(double bpm) { clk.valid = clk.playing = true; clk.bpm = bpm; clk.ppq = 0; }
    void go(const Settings& s, double sec, const Source& src, int block = 128, const Source* keySrc = nullptr)
    {
        std::vector<float> a((size_t)block), b((size_t)block), k((size_t)block), u((size_t)block);
        for (int left = (int)(sec * fs); left > 0; left -= block)
        {
            const int n = std::min(left, block);
            for (int i = 0; i < n; ++i) { src(t, a[(size_t)i], b[(size_t)i]); if (keySrc) (*keySrc)(t, k[(size_t)i], u[(size_t)i]); t += 1.0 / fs; }
            e->process(s, clk, a.data(), b.data(), a.data(), b.data(), n, keySrc ? k.data() : nullptr, keySrc ? k.data() : nullptr);     // in place, as the MPC does
            if (clk.valid) clk.ppq += n * clk.bpm / 60.0 / fs;
            L.insert(L.end(), a.begin(), a.begin() + n); R.insert(R.end(), b.begin(), b.begin() + n);
        }
    }
    double rms(const std::vector<float>& x, double from, double to) const
    { double q = 0; const size_t a = (size_t)(from * fs), b = std::min((size_t)(to * fs), x.size()); for (size_t i = a; i < b; ++i) q += (double)x[i] * x[i]; return std::sqrt(q / (double)std::max<size_t>(1, b - a)); }
    double tone(const std::vector<float>& x, double hz, double from, double to) const          // amplitude of one sine, Hann window
    {
        double re = 0, im = 0, w = 0; const size_t a = (size_t)(from * fs), b = std::min((size_t)(to * fs), x.size());
        for (size_t i = a; i < b; ++i) { const double h = 0.5 - 0.5 * std::cos(6.283185307179586 * (double)(i - a) / (double)(b - a)), p = 6.283185307179586 * hz * (double)i / fs; re += h * x[i] * std::cos(p); im += h * x[i] * std::sin(p); w += h; }
        return 2.0 * std::sqrt(re * re + im * im) / w;
    }
};
inline Source sine(double hz, float amp) { return [=](double t, float& l, float& r) { l = r = amp * (float)std::sin(6.283185307179586 * hz * t); }; }
inline Source silence() { return [](double, float& l, float& r) { l = r = 0.0f; }; }
struct Noise { uint32_t s = 1; float next() { s = s * 1664525u + 1013904223u; return (float)(int32_t)s * 4.6566129e-10f; } };
inline Source noise(float amp) { auto n = std::make_shared<Noise>(); return [=](double, float& l, float& r) { l = amp * n->next(); r = amp * n->next(); }; }
inline Source loop()                                              // drums, bass and a wide chord
{
    auto n = std::make_shared<Noise>();
    return [=](double t, float& l, float& r)
    {
        const double beat = std::fmod(t, 0.5), off = std::fmod(t + 0.25, 0.5);
        const double kick = 0.45 * std::sin(6.2831853 * (50 * beat + 3.6 * (1 - std::exp(-beat / 0.03)))) * std::exp(-beat / 0.15), nz = n->next();
        const double rest = 0.10 * nz * std::exp(-off / 0.03) + (std::fmod(t, 1.0) >= 0.5 ? 0.2 * nz * std::exp(-beat / 0.08) : 0.0) + 0.12 * (2 * std::fmod(t * 55.0, 1.0) - 1);
        const double a = 0.05 * (2 * std::fmod(t * 220.0, 1.0) - 1), b = 0.05 * (2 * std::fmod(t * 329.6, 1.0) - 1);
        l = (float)(kick + rest + a + 0.3 * b); r = (float)(kick + rest + 0.3 * a + b);
    };
}
inline double toDb(double x) { return 20.0 * std::log10(std::max(x, 1e-9)); }
inline double gainAt(const Settings& s, double hz, float fs = 48000.0f, float amp = 0.004f)      // small signal, dB
{ Run r(fs); r.go(s, 0.6, sine(hz, amp)); return toDb(r.tone(r.L, hz, 0.3, 0.6) / amp); }
