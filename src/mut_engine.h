// mut_engine.h - Mutantz: the sound. A 1990s stereo filter rack: per side a 24 dB/oct resonant low-pass, a VCA, an envelope
// follower and an LFO.
//
// SPDX-License-Identifier: MIT
//
//   in -> Drive -> four one-poles in a loop (the filter) -> VCA -> Chop -> Make Up -> safety clip -> Mix with the dry -> Output
//          |                    ^ cutoff            ^ level
//          +-> Low Cut -> magnitude -> Attack / Release or Gate (Env From: own, both, other side, SC 1..4)
//                               ^ LFO (free or in note values, Phase between the sides)
//
// The filter follows the family law of the 1980s four-pole filter chips (docs/DESIGN.md has the sources): four equal real
// poles, each -3 dB at the cutoff, negative feedback k round all of them, a pure sine at the cutoff once k reaches 4. The
// feedback would take the low end away; the input gain gives it back except 6 dB * (k / 4)^2.
// Solved without a delay in the loop, so the tuning holds at every rate and the cutoff may jump without a click.
//
// Control values (envelope, LFO, cutoff) are worked out every 16 samples and ramped per sample; no per-sample sin / exp.
// Nothing here allocates or locks. NaN and infinities at the input read as 0.
#ifndef MUT_ENGINE_H
#define MUT_ENGINE_H

#include "gc_dyn.h"
#include "mut_controls.h"
#include "mut_params.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace mtz {

struct Settings { float v[kNumUser] = {}; };                    // real units: Hz, %, ms, dB, choice numbers
struct Clock { bool valid = false, playing = false; double bpm = 120.0, ppq = 0.0; };

constexpr int kTick = 16;                                       // samples between control values
constexpr float kSweepOct = 6.0f, kLfoOct = 4.0f;               // full Env Sweep, full LFO Depth
constexpr float kScreenSec = 0.075f;                            // sound per picture

// resonance knob 0..1 -> loop gain: slow, then steep (the "reverse audio" law the data sheets ask for); above 4 it sings
inline float loopGain(float r)
{
    const float a = 1.0f - r, r2 = r * r, r4 = r2 * r2;
    return 4.0f * (1.0f - std::pow(a, 1.7f)) + 0.25f * r4 * r4;
}
inline float loopMakeUp(float k)                                // input gain that leaves 6 dB * (k / 4)^2 of the loss
{
    const float q = std::min(k, 4.0f) * 0.25f;
    return (1.0f + k) * gcd::dbToAmp(-6.0f * q * q);
}
// magnitude of the filter at f for a cutoff fc and a loop gain k (without the VCA)
inline float response(float f, float fc, float k)
{
    const float w = f / fc, w2 = w * w;                         // (1 + jw)^4 + k
    const float re = 1.0f - 6.0f * w2 + w2 * w2 + k, im = 4.0f * w - 4.0f * w * w2;
    return loopMakeUp(k) / std::sqrt(re * re + im * im + 1e-6f);
}

// The glass: column 0 = 40 Hz .. column 19 = 16 kHz; dot rows from -30 dB to +18 dB.
inline float columnHz(int i) { return 40.0f * std::pow(400.0f, (float)i / (float)(kColumns - 1)); }
inline float rowOf(float amp) { return (20.0f * std::log10(std::max(amp, 1.0e-6f)) + 30.0f) / 48.0f; }

// What the glass shows: written by the audio thread, read by the screen thread.
struct Screen
{
    std::atomic<float> cutoff[2], loop[2], gain[2], env[2], lfo[2], in[2];
    std::atomic<int> spot[2];
    std::atomic<uint32_t> count{ 0 };
    Screen() { for (int s = 0; s < 2; ++s) { cutoff[s] = 1000.0f; loop[s] = 0; gain[s] = 1; env[s] = 0; lfo[s] = 0; in[s] = 0; spot[s] = 0; } }
};

// The loudness of one signal without ripple: a pair of all-pass chains 90 degrees apart gives the length of a turning
// pointer instead of a wave going up and down, so a 40 Hz bass does not flutter the filter however fast the release is.
// (Own design, 0.6 degrees of error from 28 Hz up; build notes in docs/DESIGN.md.)
struct Magnitude
{
    static constexpr float c[8] = { 0.151774351f, 0.457421597f, 0.711459855f, 0.861243553f, 0.936588647f, 0.971976329f, 0.988444688f, 0.996877364f };
    float x1[8] = {}, x2[8] = {}, y1[8] = {}, y2[8] = {}, late = 0.0f, h1 = 0.0f, h2 = 0.0f;
    inline float square(float x, float a)                       // a: low cut coefficient, two poles
    {
        h1 += a * (x - h1); x -= h1;
        h2 += a * (x - h2); x -= h2;
        float p = x, q = late;
        for (int i = 0; i < 8; i += 2)
        {
            const float o = c[i] * (p + y2[i]) - x2[i];
            x2[i] = x1[i]; x1[i] = p; y2[i] = y1[i]; y1[i] = o; p = o;
        }
        late = x;
        for (int i = 1; i < 8; i += 2)
        {
            const float o = c[i] * (q + y2[i]) - x2[i];
            x2[i] = x1[i]; x1[i] = q; y2[i] = y1[i]; y1[i] = o; q = o;
        }
        return p * p + q * q;
    }
};

class Engine
{
public:
    void prepare(float fs)
    {
        fs_ = std::min(std::max(fs, 8000.0f), 384000.0f);
        dt_ = (float)kTick / fs_;
        top_ = gcd::fastLog2(std::min(20000.0f, 0.46f * fs_));
        screenEvery_ = std::max(1, (int)(kScreenSec * fs_));
        fastK_ = 1.0f - std::exp(-1.0f / (0.002f * fs_));
        reset();
    }
    void reset()
    {
        for (Side& s : side_) s = Side();
        for (Magnitude& m : mag_) m = Magnitude();
        left_ = 0; first_ = true; quiet_ = 0; fade_ = 1.0f; load_ = 0.0f; drift_ = 0.0f; driftTo_ = 0.0f; driftIn_ = 0.0f;
        mix_ = -1.0f; out_ = -1.0f; make_ = -1.0f; rng_ = gcd::Rng(0x4d75746eu); shotIn_ = 0; busy_ = 0;
    }
    Screen& screen() { return screen_; }

    // keyL, keyR: the side chain track each side listens to (mono) or nullptr. in and out may be the same buffers.
    void process(const Settings& s, const Clock& clk, const float* inL, const float* inR, float* outL, float* outR, int n,
                 const float* keyL = nullptr, const float* keyR = nullptr)
    {
        if (std::memcmp(&s, &last_, sizeof s) != 0 || first_) { last_ = s; learn(s); busy_ = std::max(busy_, (int)(0.4f * fs_)); }
        const double perSample = clk.bpm / 60.0 / (double)fs_;
        bpm_ = clk.bpm > 1.0 ? clk.bpm : 120.0;
        const bool bent = s.v[kBend] >= 0.5f;
        for (int i = 0; i < n;)
        {
            if (left_ == 0) { tick(clk, clk.ppq + perSample * i, bent); left_ = kTick; }
            const int m = std::min(left_, n - i);
            if (bent) run<true>(inL + i, inR + i, outL + i, outR + i, keyL ? keyL + i : nullptr, keyR ? keyR + i : nullptr, m);
            else run<false>(inL + i, inR + i, outL + i, outR + i, keyL ? keyL + i : nullptr, keyR ? keyR + i : nullptr, m);
            left_ -= m; i += m;
        }
    }

private:
    struct Ramp                                                 // a value that arrives at its target after kTick samples
    {
        float y = 0.0f, d = 0.0f;
        inline void to(float target, bool now) { if (now) y = target; d = (target - y) * (1.0f / (float)kTick); if (std::fabs(d) < 1e-8f) { y = target; d = 0.0f; } }
        inline float next() { y += d; return y; }
    };
    struct Side
    {
        float z[4] = {};                                        // the four poles
        float e = 0.0f, fast = 0.0f; bool open = false, hit = false; int hold = 0;
        double turn = 0.0, shift = 0.0; float lfo = 0.0f, chop = 1.0f, lc = -1.0f, k = -1.0f, knob = 9.0f, sweep = 0.0f, dripTo = 0.0f, dripIn = 0.0f, wet = 0.0f, peak = 0.0f;
        Ramp g[2], loop, gin, vca;
        float shownLc = 9.0f, shownVca = 1.0f; int spot = 0;
    };
    struct Set                                                  // one side's knobs, prepared
    {
        int from = 0, wave = 0, to = 0; bool gate = false, vca = false;
        float sens2 = 1.0f, up = 1.0f, down = 1.0f, hz = 1.0f, depth = 0.0f, sweep = 0.0f, lc = 9.0f, k = 0.0f, cutK = 0.0f; double beats = 1.0;
    };

    static float onePole(float ms, float fs) { return 1.0f - std::exp(-1000.0f / (std::max(ms, 0.02f) * fs)); }

    void learn(const Settings& s)
    {
        for (int c = 0; c < 2; ++c)
        {
            const float* v = s.v + (c ? kR : kL);
            Set& q = set_[c];
            q.from = (int)(v[oFrom] + 0.5f); q.gate = v[oMode] >= 0.5f; q.wave = (int)(v[oWave] + 0.5f); q.to = (int)(v[oTo] + 0.5f); q.vca = v[oVca] >= 0.5f;
            const float sens = gcd::dbToAmp(-12.0f + 0.48f * v[oSens]);
            q.sens2 = sens * sens;
            q.up = onePole(v[oAttack], fs_); q.down = onePole(v[oRelease], fs_);
            q.hz = rateHz(v[oRate]); q.beats = kNotes[noteOf(v[oRate])].beats;
            q.depth = 0.01f * v[oDepth]; q.sweep = 0.01f * v[oSweep] * kSweepOct;
            q.lc = gcd::fastLog2(std::max(v[oCutoff], 1.0f)) + (c ? 0.5f : -0.5f) * s.v[kOffset];
            q.k = loopGain(0.01f * gcd::clampf(v[oReso], 0.0f, 100.0f));
            const float cut = s.v[c ? kLowCutR : kLowCutL];
            q.cutK = 1.0f - std::exp(-6.2831853f * (cut < 20.3f ? 5.0f : cut) / fs_);
        }
        const float d = 0.01f * s.v[kDrive];
        drive_ = d;
    }

    static float hash(int64_t n) { uint32_t h = (uint32_t)n * 2654435761u + 0x9e3779b9u; h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; h ^= h >> 15; return (float)(int32_t)h * 4.6566129e-10f; }

    static float wave(int w, double turn)                       // -1..1
    {
        const double fl = std::floor(turn);
        const float p = (float)(turn - fl);
        switch (w)
        {
            case kTri: return p < 0.25f ? 4.0f * p : p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f;
            case kSquare: return p < 0.5f ? 1.0f : -1.0f;
            case kUp: return 2.0f * p - 1.0f;
            case kDown: return 1.0f - 2.0f * p;
            default: return hash((int64_t)fl);
        }
    }

    void tick(const Clock& clk, double ppq, bool bent)
    {
        const Settings& s = last_;
        const bool link = s.v[kLink] >= 0.5f, sync = s.v[kSync] >= 0.5f, restart = s.v[kRestart] >= 0.5f;
        const float smooth = 0.01f * s.v[kSmooth], chop = 0.01f * s.v[kChop], width = 0.01f * s.v[kWidth];
        const float glide = dt_ / (0.006f + dt_);
        if (quiet_ > (int)(2.0f * fs_)) fade_ = std::max(0.0f, fade_ - dt_); else fade_ = std::min(1.0f, fade_ + dt_ * 200.0f);
        const bool bMelt = bent && s.v[kMelt] > 0.0f, bDrip = bent && s.v[kDrip] > 0.0f;
        if (bMelt)                                              // the supply: droops with the load, wanders on its own
        {
            load_ += (std::min(1.0f, std::max(side_[0].peak, side_[1].peak)) - load_) * dt_ * 6.0f;
            driftIn_ -= dt_;
            if (driftIn_ <= 0.0f) { driftIn_ = 0.35f + 0.6f * rng_.uni(); driftTo_ = rng_.next(); }
            drift_ += (driftTo_ - drift_) * dt_ * 2.5f;
        }
        for (int c = 0; c < 2; ++c)
        {
            Side& d = side_[c];
            const Set& q = set_[c];
            const Set& lead = link ? set_[0] : q;               // linked: one clock for both, so they cannot drift apart
            const double speed = sync ? bpm_ / 60.0 / lead.beats : (double)lead.hz;
            if (sync && clk.valid && clk.playing) d.turn = ppq / lead.beats;
            else if (c == 1 && link) d.turn = side_[0].turn;
            else { d.turn += speed * dt_; if (d.turn > 1.0e6) d.turn -= 1.0e6; }
            if (restart) { if (d.hit) d.shift = -d.turn; } else d.shift = 0.0;
            d.hit = false;
            if (c == 1 && link && restart) d.shift = side_[0].shift;
            const double turn = d.turn + d.shift + (c == 1 ? (double)s.v[kPhase] / 360.0 : 0.0);
            const float base = std::min(0.0015f, 0.05f / (float)speed), tc = base + smooth * smooth * 0.30f / (float)speed;
            d.lfo += (wave(q.wave, turn) - d.lfo) * (first_ ? 1.0f : dt_ / (tc + dt_));
            const float p = (float)(turn - std::floor(turn));
            d.spot = std::min(kLfoSpots - 1, (int)(p * (float)kLfoSpots));
            d.chop += ((p < width ? 1.0f : 0.0f) - d.chop) * (first_ ? 1.0f : dt_ / (0.0008f + dt_));

            // a hand on a knob glides over 6 ms; the envelope and the LFO keep their full speed
            d.knob += (q.lc - d.knob) * (first_ ? 1.0f : glide); d.sweep += (q.sweep - d.sweep) * (first_ ? 1.0f : glide);
            float lc = d.knob + d.sweep * d.e + (q.to != kToVca ? kLfoOct * q.depth * d.lfo : 0.0f);
            if (bMelt) lc -= 0.01f * s.v[kMelt] * (2.6f * load_ + 1.1f * drift_ + 0.3f);
            if (bDrip)                                          // the cutoff waits, then falls to a new step
            {
                const float a = 0.01f * s.v[kDrip];
                d.dripIn -= dt_;
                if (d.dripIn <= 0.0f) { d.dripIn = 0.01f + 0.30f * a * rng_.uni(); const float st = 0.1f + 1.2f * a; d.dripTo = std::floor(lc / st + 0.5f) * st - a * rng_.uni(); }
                lc = d.dripTo;
            }
            lc = gcd::clampf(lc, 4.3f, top_);
            if (first_) { d.lc = lc; d.k = q.k; }
            d.lc += (lc - d.lc) * (bDrip ? 1.0f : dt_ / (0.0005f + dt_));
            d.k += (q.k - d.k) * glide;
            const float split = bent ? 0.013f * s.v[kSplit] : 0.0f, ch = bent ? std::cosh(0.6931472f * split) : 1.0f, k = d.k * ch * ch;     // poles apart by 2^split sing at k = 4 cosh^2
            for (int j = 0; j < 2; ++j)
            {
                const float l = gcd::clampf(d.lc + (j ? -split : split), 4.0f, top_), g = std::tan(3.14159265f * std::min(gcd::fastExp2(l) / fs_, 0.46f));
                d.g[j].to(g / (1.0f + g), first_);
            }
            d.loop.to(k, first_);
            d.gin.to(loopMakeUp(d.k), first_);
            float a = (q.vca ? d.e : 1.0f) * (q.to != kToVcf ? 1.0f - q.depth * (0.5f - 0.5f * d.lfo) : 1.0f);
            a *= 1.0f - chop * (1.0f - d.chop);
            if (bMelt) a *= 1.0f - 0.004f * s.v[kMelt] * load_;
            d.shownLc = d.lc; d.shownVca = a;
            d.vca.to(a * fade_, first_);
            if (!(std::fabs(d.z[0]) + std::fabs(d.z[1]) + std::fabs(d.z[2]) + std::fabs(d.z[3]) < 1.0e4f)) for (float& z : d.z) z = 0.0f;
        }
        auto reach = [&](float& y, float target, Ramp& r)       // knob glide that lands exactly on its value
        {
            y = first_ || std::fabs(target - y) < 1e-5f ? target : y + (target - y) * glide;
            r.to(y, first_);
        };
        now_ = first_ || std::fabs(drive_ - now_) < 1e-5f ? drive_ : now_ + (drive_ - now_) * glide;
        slope_.to((1.0f + 3.0f * now_) / (1.0f + 1.6f * now_), first_); bend_.to(36.0f * now_ * now_, first_);
        reach(mix_, 0.01f * s.v[kMix], rMix_);
        reach(out_, s.v[kOutput] == 0.0f ? 1.0f : gcd::dbToAmp(s.v[kOutput]), rOut_);
        reach(make_, s.v[kMakeUp] == 0.0f ? 1.0f : gcd::dbToAmp(s.v[kMakeUp]), rMake_);
        const float swap = 0.006f * s.v[kSwap], cross = 0.012f * s.v[kCross], choke = 0.0022f * s.v[kChoke];
        swap_ = swap; cross_ = cross; choke2_ = choke * choke;
        const int rail = bent ? (int)(s.v[kRail] + 0.5f) : 0;
        room_ = rail == 0 ? 2.0f : rail == 1 ? 0.42f : 0.12f;
        lift_ = rail == 0 ? 1.0f : rail == 1 ? 1.25f : 2.6f;
        first_ = false;
        shot();
    }

    static inline float bow(float x)                            // tanh, close enough and never above 1
    {
        x = gcd::clampf(x, -3.0f, 3.0f);
        const float q = x * x;
        return x * (27.0f + q) / (27.0f + 9.0f * q);
    }

    template <bool Bent>
    void run(const float* inL, const float* inR, float* outL, float* outR, const float* keyL, const float* keyR, int n)
    {
        const bool k0 = keyL != nullptr && set_[0].from >= kFromSc1, k1 = keyR != nullptr && set_[1].from >= kFromSc1;
        const float roomInv = 1.0f / room_;
        for (int i = 0; i < n; ++i)
        {
            const float dry[2] = { inL[i], inR[i] };
            const float x[2] = { gcd::finite(dry[0]), gcd::finite(dry[1]) };
            const float m[2] = { mag_[0].square(x[0], set_[0].cutK), mag_[1].square(x[1], set_[1].cutK) };
            const float mk[2] = { k0 ? mag_[2].square(gcd::finite(keyL[i]), set_[0].cutK) : 0.0f, k1 ? mag_[3].square(gcd::finite(keyR[i]), set_[1].cutK) : 0.0f };
            quiet_ = m[0] + m[1] + mk[0] + mk[1] > 1.0e-9f ? 0 : std::min(quiet_ + 1, 1 << 28);
            const float slope = slope_.next(), bow2 = bend_.next(), mix = rMix_.next(), out = rOut_.next(), make = rMake_.next();
            const float was[2] = { side_[0].wet, side_[1].wet };
            for (int c = 0; c < 2; ++c)
            {
                Side& d = side_[c];
                const Set& q = set_[c];
                // the follower
                const float m2 = q.from == kFromOwn ? m[c] : q.from == kFromBoth ? 0.5f * (m[0] + m[1]) : q.from == kFromOther ? m[1 - c] : mk[c];
                const float t = m2 * q.sens2;
                d.fast = t > d.fast ? t : d.fast + (t - d.fast) * fastK_;
                if (d.hold > 0) --d.hold;
                if (d.open) d.open = d.fast > 0.10f;
                else if (d.fast > 0.25f) { d.open = true; if (d.hold == 0) { d.hit = true; d.hold = (int)(0.04f * fs_); } }
                const float aim = q.gate ? (d.open ? 1.0f : 0.0f) : std::sqrt(t / (1.0f + t));
                d.e += (aim - d.e) * (aim > d.e ? q.up : q.down);
                d.peak = std::max(d.peak * 0.9998f, std::fabs(x[c]));
                // the filter
                float v = x[c];
                if (Bent) v += swap_ * was[1 - c];
                v = v * slope / std::sqrt(1.0f + bow2 * v * v);
                const float k = d.loop.next(), gin = d.gin.next();
                float g1 = d.g[0].next(), g2 = d.g[1].next();
                float* z = d.z;
                float y;
                if (Bent)
                {
                    const float wob = 1.0f + cross_ * gcd::clampf(4.0f * was[1 - c], -0.8f, 2.0f);
                    g1 = gcd::clampf(g1 * wob, 1.0e-4f, 0.96f); g2 = gcd::clampf(g2 * wob, 1.0e-4f, 0.96f);
                    const float b1 = 1.0f - g1, b2 = 1.0f - g2, g22 = g2 * g2;
                    const float rest = b2 * (z[3] + g2 * z[2]) + g22 * b1 * (z[1] + g1 * z[0]);
                    float u = (v * gin - k * rest) / (1.0f + k * g1 * g1 * g22);
                    if (choke2_ > 0.0f) { const float u2 = u * u; u *= u2 / (u2 + choke2_); }
                    u = room_ * bow(u * roomInv);
                    y = pole(z[0], u, g1); y = pole(z[1], y, g1); y = pole(z[2], y, g2); y = pole(z[3], y, g2);
                    y *= lift_;
                }
                else
                {
                    const float g = g1, sq = g * g, rest = (1.0f - g) * (((z[0] * g + z[1]) * g + z[2]) * g + z[3]);
                    const float u = 2.0f * bow(0.5f * (v * gin - k * rest) / (1.0f + k * sq * sq));
                    y = pole(z[0], u, g); y = pole(z[1], y, g); y = pole(z[2], y, g); y = pole(z[3], y, g);
                }
                y *= d.vca.next() * make;
                y = safe(y);
                d.wet = y;
                (c ? outR : outL)[i] = (mix >= 1.0f ? y : mix <= 0.0f ? dry[c] : x[c] + (y - x[c]) * mix) * out;
            }
        }
    }
    static inline float pole(float& z, float x, float g) { const float v = (x - z) * g, y = v + z; z = y + v; return y; }
    static inline float safe(float x)                           // straight to 0.7, then bends over and stops at 0.98
    {
        const float a = std::fabs(x);
        if (a <= 0.7f) return x;
        const float o = (a - 0.7f) * (1.0f / 0.28f), y = o >= 2.0f ? 0.98f : 0.7f + 0.28f * (o - 0.25f * o * o);
        return x < 0.0f ? -y : y;
    }

    void shot()                                                 // one picture per kScreenSec of sound; none at rest
    {
        shotIn_ -= kTick;
        const bool heard = quiet_ < (int)fs_;
        if (heard) busy_ = std::max(busy_, (int)(0.4f * fs_));
        if (busy_ <= 0 || shotIn_ > 0) { busy_ = std::max(0, busy_ - kTick); if (shotIn_ < 0) shotIn_ = 0; return; }
        busy_ = std::max(0, busy_ - kTick);
        shotIn_ = screenEvery_;
        for (int c = 0; c < 2; ++c)
        {
            const Side& d = side_[c];
            const auto r = std::memory_order_relaxed;
            // nothing playing: the curve stands where the knobs put it, the lamps are out
            screen_.cutoff[c].store(gcd::fastExp2(heard ? d.shownLc : gcd::clampf(set_[c].lc, 4.3f, top_)), r);
            screen_.loop[c].store(d.k, r);
            screen_.gain[c].store(heard ? d.shownVca : 1.0f, r);
            screen_.env[c].store(heard ? d.e : 0.0f, r);
            screen_.lfo[c].store(heard ? 0.5f + 0.5f * d.lfo : 0.0f, r);
            screen_.spot[c].store(heard ? d.spot : 0, r);
            screen_.in[c].store(heard ? d.peak : 0.0f, r);
        }
        screen_.count.fetch_add(1, std::memory_order_release);
    }

    float fs_ = 48000.0f, dt_ = 1.0f / 3000.0f, top_ = 14.0f, fastK_ = 0.01f;
    Settings last_; Set set_[2]; Side side_[2]; Magnitude mag_[4];
    Ramp rMix_, rOut_, rMake_, slope_, bend_;
    float mix_ = -1.0f, out_ = -1.0f, make_ = -1.0f, drive_ = 0.0f, now_ = 0.0f;
    float swap_ = 0.0f, cross_ = 0.0f, choke2_ = 0.0f, room_ = 2.0f, lift_ = 1.0f;
    float load_ = 0.0f, drift_ = 0.0f, driftTo_ = 0.0f, driftIn_ = 0.0f, fade_ = 1.0f;
    double bpm_ = 120.0;
    int left_ = 0, quiet_ = 0, screenEvery_ = 3600, shotIn_ = 0, busy_ = 0;
    bool first_ = true;
    gcd::Rng rng_{ 0x4d75746eu };
    Screen screen_;
};

}  // namespace mtz
#endif
