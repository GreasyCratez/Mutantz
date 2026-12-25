// Mutantz.cpp - Mutantz: a 1990s stereo analogue filter rack. Insert effect for standalone MPCs.
//
// SPDX-License-Identifier: MIT
//
// The sound is in src/mut_engine.h (signal flow in its header); the parameter list and the programs are in
// src/mut_params.h; ranges and value texts are in src/mut_controls.h. This file feeds the engine, keeps the two sides
// together while Link is lit, and moves the glass and the lamps.
//
// Link: a two-way gang, done where the host writes a parameter (linkedWrite, plain atomics). Turning either side's control
// sets its partner in the same call, so sound and saved state always agree; the screen thread then tells the host about the
// partner, so its knob follows. The MPC answers such a report by writing the value back; that echo is recognised, because
// an old echo would otherwise pull the knob back while it is still being turned. Switching Link on copies left to right.
//
// Threads: the screen thread writes and announces the read-only parameters, the way Pumpz, Limitz and Wavez do: one
// picture per 75 ms of sound, only what changed, nothing at rest. process() never calls the host (two exceptions: the short
// report after a preset pick, gc_preset_report.h, and one request to redraw the value texts after a press of Sync) and shares only relaxed atomics with that thread.
//
// prepare() / reset() may arrive on another thread while process() runs, so they only leave a note.
// The MPC gives effects no side chain input: SC 1..4 hear another track through the companion plugin DualBank SC Send
// (src/scbus.h: a small shared-memory file, mapped once in the constructor; the audio thread only does relaxed atomic
// loads). That signal arrives one or two blocks late.

#include "mpc_plugin.h"
#include "gc_preset_report.h"   // the MPC's knobs follow a preset pick
#include "mut_engine.h"
#include "scbus.h"              // DualBank SC Send's channels, the same file as in DualBank 2

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace mtz;

class Mutantz : public mpc::Plugin
{
public:
    Mutantz() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        knob("output", "Output", kOutput);                         // 0: our output trim
        addParam(boolParam("link", "Link", true));                 // the two sides move together
        side("l_", "L ", kL);                                      // the front panel, left side
        side("r_", "R ", kR);                                      // and right side
        knob("drive", "Drive", kDrive);                            // how hard the filter is hit
        knob("mix", "Mix", kMix);
        addParam(boolParam("sync", "Sync", false));                // both rates in note values, locked to the song
        knob("phase", "Phase", kPhase);                            // how far the right LFO runs ahead
        knob("smooth", "Smooth", kSmooth);                         // rounds the LFO's corners
        addParam(boolParam("restart", "Restart", false));          // a hit starts the LFO again
        knob("chop", "Chop", kChop);                               // a rhythmic gate at the LFO's speed
        knob("width", "Chop Width", kWidth);
        knob("offset", "Offset", kOffset);                         // cutoffs apart, in octaves
        knob("l_lowcut", "L Low Cut", kLowCutL);                   // lows the follower ignores
        knob("r_lowcut", "R Low Cut", kLowCutR);
        knob("makeup", "Make Up", kMakeUp);                        // level of the filtered sound
        knob("b_split", "Split", kSplit);                          // BENT
        knob("b_cross", "Cross", kCross);
        knob("b_drip", "Drip", kDrip);
        knob("b_melt", "Melt", kMelt);
        knob("b_choke", "Choke", kChoke);
        knob("b_swap", "Swap", kSwap);
        list("b_rail", "Rail", { "15V", "9V", "3V" }, 0);
        addParam(boolParam("bend", "Bend", false));
        char id[16], name[20];
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < kColumns; ++i)
            {
                std::snprintf(id, sizeof id, "d_%c%02d", c ? 'r' : 'l', i);
                std::snprintf(name, sizeof name, "Curve %c %d", c ? 'R' : 'L', i + 1);
                lamp(id, name);
            }
        lamp("d_envl", "Env Lamp L"); lamp("d_envr", "Env Lamp R"); lamp("d_lfol", "LFO Lamp L"); lamp("d_lfor", "LFO Lamp R");
        lamp("d_posl", "LFO Spot L"); lamp("d_posr", "LFO Spot R"); lamp("d_inl", "In Level L"); lamp("d_inr", "In Level R");
        if (numParams() != kNumParams) mpc::log("Mutantz: parameter count mismatch");
        for (const Prog& p : kProgs)
        {
            std::vector<float> v((size_t)kNumParams, 0.0f);
            for (int i = 0; i < kNumUser; ++i) { const Control* k = controlOf(i); v[(size_t)i] = k ? positionOf(*k, p.v[i]) : p.v[i]; }
            addProgram(p.name, v);
        }
        for (int i = 0; i < kNumUser; ++i)                         // the grids, so process() needs no pow()
            if (const Control* k = controlOf(i))
            {
                grid_[i].resize((size_t)k->steps);
                for (int j = 0; j < k->steps; ++j) grid_[i][(size_t)j] = valueAt(*k, j);
            }
        std::fill(std::begin(shown_), std::end(shown_), -1.0f);
    }

    ~Mutantz() override { stopScreen(); }

    // Called by the entry point below: the thread never sees a half-built or half-deleted plugin.
    void startScreen()
    {
#if !defined(__wasm__)
        if (!screen_.joinable()) screen_ = std::thread([this] { screenLoop(); });
#endif
    }
    void stopScreen()
    {
        { std::lock_guard<std::mutex> lk(mutex_); stop_.store(true); }
        wake_.notify_all();
        if (screen_.joinable()) screen_.join();
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        pendingFs_.store(sampleRate > 1000.0 ? sampleRate : 44100.0, std::memory_order_release);
    }
    void reset() override
    {
        for (auto& t : tell_) t.store(false, std::memory_order_relaxed);   // a load or a pick has set both sides
        resetPending_.store(true, std::memory_order_release);
        resync_.store(true, std::memory_order_release);            // a load: show every lamp again
    }

    // Every value the host writes comes through here. Any thread; atomics only.
    void linkedWrite(int i, float v)
    {
        if (i < 0 || i >= numParams()) return;
        v = v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f;               // NaN reads as 0
        const int other = partnerOf(i);
        if (i == kLink)
        {
            const bool was = getBool(kLink);
            setNormalised(i, v);
            if (getBool(kLink) && !was)
                for (int p = kL; p < kNumUser; ++p) if (partnerOf(p) > p) follow(partnerOf(p), getNormalised(p));
            return;
        }
        if (other < 0 || !getBool(kLink))
        {
            if (i == kSync && (getNormalised(i) >= 0.5f) != (v >= 0.5f)) refresh_.store(true, std::memory_order_release);   // Rate reads as notes now, or as Hz
            setNormalised(i, v);
            return;
        }
        for (Echo& x : echo_[i])                                   // the host's answer to one of our reports, not a hand on the knob
            if (x.until.load(std::memory_order_relaxed) != 0 && x.value.load(std::memory_order_relaxed) == v)
            {
                const bool fresh = x.until.load(std::memory_order_relaxed) > nowMs();
                x.until.store(0, std::memory_order_relaxed);
                if (fresh) return;
            }
        setNormalised(i, v);
        follow(other, v);
    }

    void process(mpc::ProcessContext& ctx) override
    {
        mpc::ScopedDenormalsOff noDenormals;
        const double fs = pendingFs_.exchange(0.0, std::memory_order_acq_rel);
        if (fs > 0.0) { engine_.prepare((float)fs); resetPending_.store(false, std::memory_order_relaxed); }
        if (resetPending_.exchange(false, std::memory_order_acq_rel)) engine_.reset();
        if (refresh_.exchange(false, std::memory_order_acq_rel)) requestDisplayUpdate();     // once after a press of Sync: the value texts
        if (ctx.numInputs < 1 || ctx.numOutputs < 1) return;
        Settings s;
        for (int i = 0; i < kNumUser; ++i)
        {
            const Control* k = controlOf(i);
            s.v[i] = k ? grid_[i][(size_t)stepAt(*k, getNormalised(i))] : get(i);
        }
        Clock clk;
        clk.valid = ctx.transport.ppqValid;
        clk.playing = ctx.transport.playing;
        clk.bpm = ctx.transport.tempoValid ? ctx.transport.bpm : 120.0;
        clk.ppq = ctx.transport.ppqPos;
        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : inL;
        const float* key[2] = { nullptr, nullptr };
        for (int pos = 0; pos < ctx.numFrames; pos += kScratch)
        {
            const int n = std::min(kScratch, ctx.numFrames - pos);
            for (int c = 0; c < 2; ++c)                            // each side may listen to its own channel
            {
                const int sc = (int)(s.v[(c ? kR : kL) + oFrom] + 0.5f) - kFromSc1;      // 0..3 = SC 1..4
                if (sc != scChannel_[c]) { reader_[c] = dualbank::ScReader(); scChannel_[c] = sc; }      // never replay an old ring
                if (sc >= 0) { reader_[c].read(bus_.bus(), sc, key_[c], n); key[c] = key_[c]; }
            }
            engine_.process(s, clk, inL + pos, inR + pos, ctx.outputs[0] + pos, ctx.numOutputs > 1 ? ctx.outputs[1] + pos : scratch_, n, key[0], key[1]);
            clk.ppq += clk.bpm / 60.0 * n / ctx.sampleRate;
        }
    }

    bool formatValue(int index, float v, std::string& out) override
    {
        if (index >= kNumUser) { out.clear(); return true; }       // the glass and the lamps
        const Control* k = controlOf(index);
        if (k == nullptr) return false;
        out = textOf(*k, valueAt(*k, stepAt(*k, v)), getBool(kSync));
        return true;
    }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Mutantz";
        i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('M', 't', 'n', 'z');   // == "uid" in plugin.json
        i.version = 1000;                                 // 0.1.0 = X*10000 + Y*1000 + Z*10
        i.isInstrument = false;
        i.numInputs = 2;
        i.numOutputs = 2;
        i.sendsMidi = false;
        i.wantsMidi = false;
        i.tailSamples = 0;
        return i;
    }

    void knob(const char* id, const char* name, int p)
    {
        const Control& k = *controlOf(p);
        addParam(mpc::floatParam(id, name, 0.0f, 1.0f, positionOf(k, k.def), "", 4));
    }
    void list(const char* id, const char* name, std::vector<std::string> items, int def) { addParam(mpc::choiceParam(id, name, std::move(items), def)); }
    void lamp(const char* id, const char* name) { mpc::Param p = mpc::floatParam(id, name, 0.0f, 1.0f, 0.0f, "", 4); p.automatable = false; addParam(p); }
    void side(const std::string& id, const std::string& name, int at)
    {
        auto k = [&](const char* i, const char* n, int o) { knob((id + i).c_str(), (name + n).c_str(), at + o); };
        list((id + "from").c_str(), (name + "Env From").c_str(), { "Own", "Both", "Other", "SC 1", "SC 2", "SC 3", "SC 4" }, kFromBoth);   // what the follower hears
        list((id + "mode").c_str(), (name + "Mode").c_str(), { "Env", "Gate" }, 0);
        k("sens", "Sens", oSens);
        k("attack", "Attack", oAttack);
        k("release", "Release", oRelease);
        k("rate", "Rate", oRate);
        list((id + "wave").c_str(), (name + "Wave").c_str(), { "Triangle", "Square", "Ramp Up", "Ramp Down", "Random" }, 0);
        k("depth", "Depth", oDepth);
        list((id + "to").c_str(), (name + "LFO To").c_str(), { "VCF", "Both", "VCA" }, 0);
        k("sweep", "Env Sweep", oSweep);
        k("cutoff", "Cutoff", oCutoff);
        k("reso", "Reso", oReso);
        list((id + "vca").c_str(), (name + "VCA").c_str(), { "Out", "In" }, 0);                       // in: the envelope opens the level too
    }

    static int64_t nowMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

    void follow(int p, float v)                                    // the partner of a control that was just turned
    {
        if (getNormalised(p) == v) return;
        setNormalised(p, v);
        tell_[p].store(true, std::memory_order_release);
    }

    // ---- screen thread ----
    static constexpr int kLampCount = kNumParams - kNumUser;

    void screenLoop()
    {
        std::unique_lock<std::mutex> lk(mutex_);
        while (!stop_.load())
        {
            wake_.wait_for(lk, std::chrono::milliseconds(30), [this] { return stop_.load(); });
            if (stop_.load()) break;
            tellPartners();
            screenTick();
        }
    }

    void tellPartners()
    {
        for (int p = kL; p < kNumUser; ++p)
            if (tell_[p].exchange(false, std::memory_order_acq_rel))
            {
                Echo& x = echo_[p][echoAt_[p]++ % kEchoes];        // several reports can be on their way at once
                x.value.store(getNormalised(p), std::memory_order_relaxed);
                x.until.store(nowMs() + kEchoMs, std::memory_order_relaxed);
                notifyHostParameterChanged(p);
            }
    }

    void show(int p, float norm)       // announced only when it changed (or something else wrote it)
    {
        const int i = p - kNumUser;
        if (getNormalised(p) == norm && shown_[i] == norm) return;
        setNormalised(p, norm);
        shown_[i] = norm;
        notifyHostParameterChanged(p);
    }

    static float steps(float v, int n) { return (float)(int)(std::min(std::max(v, 0.0f), 1.0f) * (float)n + 0.5f) / (float)n; }

    void screenTick()
    {
        const bool again = resync_.exchange(false, std::memory_order_acq_rel);
        if (again) std::fill(std::begin(shown_), std::end(shown_), -1.0f);
        Screen& sc = engine_.screen();
        const uint32_t count = sc.count.load(std::memory_order_acquire);
        if (count == lastCount_ && !again) return;
        lastCount_ = count;
        for (int c = 0; c < 2; ++c)
        {
            const float fc = sc.cutoff[c].load(std::memory_order_relaxed), k = sc.loop[c].load(std::memory_order_relaxed);
            const float gain = std::max(sc.gain[c].load(std::memory_order_relaxed), 1.0e-3f);
            for (int i = 0; i < kColumns; ++i)
                show((c ? kCurveR : kCurveL) + i, steps(rowOf(response(columnHz(i), fc, k) * gain), kRows));
            show(kEnvLampL + c, steps(sc.env[c].load(std::memory_order_relaxed), kSteps));
            show(kLfoLampL + c, steps(sc.lfo[c].load(std::memory_order_relaxed), kSteps));
            show(kLfoPosL + c, (float)sc.spot[c].load(std::memory_order_relaxed) / (float)(kLfoSpots - 1));
            show(kInL + c, steps(1.0f + 20.0f * std::log10(sc.in[c].load(std::memory_order_relaxed) + 1.0e-6f) / 48.0f, kSteps));
        }
    }

    static constexpr int kScratch = 1024;
    Engine engine_;
    std::vector<float> grid_[kNumUser];
    std::atomic<double> pendingFs_{ 44100.0 };
    std::atomic<bool> resetPending_{ false };
    float scratch_[kScratch] = {}, key_[2][kScratch] = {};
    dualbank::ScBus bus_;
    dualbank::ScReader reader_[2];
    int scChannel_[2] = { -9, -9 };

    // Link: partners to announce, and the echoes to expect
    std::atomic<bool> tell_[kNumUser] = {}, refresh_{ false };
    static constexpr int kEchoes = 24, kEchoMs = 600;
    struct Echo { std::atomic<float> value{ 0.0f }; std::atomic<int64_t> until{ 0 }; };
    Echo echo_[kNumUser][kEchoes];
    unsigned echoAt_[kNumUser] = {};                               // screen thread only

    // screen thread only, apart from the atomics
    float shown_[kLampCount];
    uint32_t lastCount_ = 0;
    std::thread screen_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::atomic<bool> stop_{ false }, resync_{ false };
};

// Entry: the shared one (gc_preset_report.h), plus three things of our own: the screen thread starts once the plugin object is
// completely built, it stops on effClose before the object is deleted, and the host's parameter writes pass through Link.
namespace {
Mutantz* mutantzOf(AEffect* e) { return e != nullptr && e->object != nullptr ? static_cast<Mutantz*>(static_cast<mpc::Plugin*>(e->object)) : nullptr; }
VstIntPtr mutantzDispatcher(AEffect* e, VstInt32 opcode, VstInt32 index, VstIntPtr value, void* ptr, float opt)
{
    if (opcode == effClose) if (Mutantz* p = mutantzOf(e)) p->stopScreen();
    return gc::PresetReporting<Mutantz>::dispatcher(e, opcode, index, value, ptr, opt);
}
void mutantzSetParameter(AEffect* e, VstInt32 index, float value) { if (Mutantz* p = mutantzOf(e)) p->linkedWrite((int)index, value); }
}  // namespace

template <> inline AEffect* gc::PresetReporting<Mutantz>::create(audioMasterCallback host)
{
    if (host != nullptr && host(nullptr, audioMasterVersion, 0, 0, nullptr, 0.0f) == 0) return nullptr;   // host is VST1 only
    AEffect* e = mpc::detail::createEffect(new PresetReporting<Mutantz>(), host);
    if (e == nullptr) return nullptr;
    e->dispatcher = &mutantzDispatcher;
    e->setParameter = &mutantzSetParameter;
    if (Mutantz* p = mutantzOf(e)) p->startScreen();
    return e;
}

GC_PLUGIN_ENTRY(Mutantz)
