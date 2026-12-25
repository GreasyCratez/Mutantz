// screen_test.cpp - Mutantz: the real plugin object with a fake host that counts announcements and, like the MPC, answers each
// one by writing the value back. The glass and lamps move with the music and rest in silence; Link moves both sides, both ways,
// and a late echo never pulls a knob back; a project comes back as it was. SPDX-License-Identifier: MIT
#include "../src/Mutantz.cpp"

static std::atomic<int> told{ 0 }, toldOf[kNumParams];
static std::atomic<int> redraws{ 0 };
static std::atomic<bool> echo{ true };
static struct Late { std::mutex m; std::vector<std::pair<int, float>> q; } late;       // echoes, delivered later by the test
static VstIntPtr hostCall(AEffect*, VstInt32 op, VstInt32 i, VstIntPtr, void*, float v)
{
    if (op == audioMasterAutomate) { told.fetch_add(1); toldOf[i].fetch_add(1); if (echo.load()) { std::lock_guard<std::mutex> g(late.m); late.q.push_back({ i, v }); } }
    if (op == audioMasterUpdateDisplay) { redraws.fetch_add(1); return 1; }
    return op == audioMasterVersion ? 2400 : 0;
}

int main()
{
    int bad = 0;
    auto check = [&](bool ok, const char* what, double got) { if (!ok) ++bad; std::printf("%s  %-66s %8.3f\n", ok ? "ok  " : "FAIL", what, got); };
    AEffect* e = VSTPluginMain(hostCall);
    auto call = [&](VstInt32 op, VstInt32 i = 0, VstIntPtr v = 0, void* p = nullptr, float o = 0) { return e->dispatcher(e, op, i, v, p, o); };
    call(effOpen); call(effSetSampleRate, 0, 0, nullptr, 48000.0f); call(effSetBlockSize, 0, 128); call(effMainsChanged, 0, 1);
    auto pick = [&](const char* n) { for (int k = 0; k < kNumProgs; ++k) if (std::string(kProgs[k].name) == n) call(effSetProgram, 0, k); };
    auto nap = [](int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); };
    auto deliver = [&] { std::vector<std::pair<int, float>> q; { std::lock_guard<std::mutex> g(late.m); q.swap(late.q); } for (auto& w : q) e->setParameter(e, w.first, w.second); return (int)q.size(); };
    auto get = [&](int p) { return e->getParameter(e, p); };
    auto same = [&] { bool ok = true; for (int p = kL; p < kNumUser; ++p) if (partnerOf(p) >= 0) ok = ok && get(p) == get(partnerOf(p)); return ok; };

    pick("Breaks Opener");
    std::vector<float> l(128), r(128); float* io[2] = { l.data(), r.data() };
    int n = 0; float lo[4] = { 9, 9, 9, 9 }, hi[4] = {}, spot = 0; std::vector<float> least(40, 9.0f), most(40, -1.0f);
    auto run = [&](double sec, float amp)
    {
        const auto t0 = std::chrono::steady_clock::now(); const int from = n;
        while (n - from < (int)(sec * 48000))
        {
            for (int i = 0; i < 128; ++i, ++n) l[(size_t)i] = r[(size_t)i] = amp * std::exp(-(float)(n % 24000) / 5000.0f) * std::sin((float)n * 0.02f);
            e->processReplacing(e, io, io, 128);
            for (int c = 0; c < 4; ++c) { lo[c] = std::min(lo[c], get(kEnvLampL + c)); hi[c] = std::max(hi[c], get(kEnvLampL + c)); }
            for (int c = 0; c < 40; ++c) { least[(size_t)c] = std::min(least[(size_t)c], get(kCurveL + c)); most[(size_t)c] = std::max(most[(size_t)c], get(kCurveL + c)); }
            spot = std::max(spot, get(kLfoPosR)); deliver();
            std::this_thread::sleep_until(t0 + std::chrono::duration<double>((n - from) / 48000.0));
        }
    };
    e->setParameter(e, kL + oRate, 0.55f);
    run(1.0, 0.8f); told = 0; run(3.0, 0.8f); const int loud = told;
    for (int c = 0; c < 4; ++c) check(hi[c] - lo[c] > 0.4f, c < 2 ? "envelope lamp breathes" : "LFO lamp pulses", hi[c] - lo[c]);
    check(spot > 0.9f, "the dot runs along the wave", spot);
    int moving = 0; for (int c = 0; c < 40; ++c) moving += most[(size_t)c] - least[(size_t)c] > 0.1f;
    check(moving >= 16, "curve columns that move with the music", moving);
    check(loud > 60 && loud < 3 * 500, "announcements a second, playing", loud / 3.0);
    run(2.5, 0.0f); told = 0; run(1.0, 0.0f);
    check(told == 0, "announcements a second, silence", told);
    e->setParameter(e, kL + oCutoff, 0.9f); run(0.4, 0.0f); check(told > 4 && get(kCurveL + 12) > 0.55f, "a knob turned in silence still redraws the curve", get(kCurveL + 12));

    // Link, both ways
    pick("Init"); nap(120); deliver();
    for (int p : { (int)kL + oCutoff, (int)kR + oCutoff, (int)kR + oReso, (int)kL + oWave, (int)kLowCutR })
    {
        nap(300); for (auto& t : toldOf) t = 0;
        const float to = get(p) == 0.75f ? 0.5f : 0.75f; e->setParameter(e, p, to); check(get(partnerOf(p)) == to, "linked: the partner has the value at once", get(partnerOf(p)));
        nap(100); check(toldOf[partnerOf(p)] == 1 && toldOf[p] == 0, "   the partner is announced once, the turned knob never", toldOf[partnerOf(p)]); deliver();
    }
    {   // turning for a second while the host's echoes come 250 ms late: the knob never jumps back
        double back = 0, was = 0; const auto t0 = std::chrono::steady_clock::now(); int k = 0; using When = std::chrono::steady_clock::time_point; std::vector<std::pair<When, std::vector<std::pair<int, float>>>> pipe;
        while (std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(1200))
        {
            e->setParameter(e, kL + oCutoff, 0.1f + 0.004f * (float)k++); back = std::max(back, was - get(kL + oCutoff)); was = get(kL + oCutoff);
            { std::lock_guard<std::mutex> g(late.m); pipe.push_back({ std::chrono::steady_clock::now(), late.q }); late.q.clear(); }
            while (!pipe.empty() && std::chrono::steady_clock::now() - pipe.front().first > std::chrono::milliseconds(250)) { for (auto& w : pipe.front().second) e->setParameter(e, w.first, w.second); pipe.erase(pipe.begin()); }
            back = std::max(back, was - get(kL + oCutoff)); nap(7);
        }
        check(back <= 0 && same(), "a turn with late echoes never goes backwards", back);
    }
    nap(400); deliver();
    { const int told0 = told; nap(500); deliver(); check(told == told0 && same(), "then it is quiet: no echo loop", told - told0); }
    e->setParameter(e, kR + oWave, 0.5f); nap(400); deliver(); e->setParameter(e, kL + oWave, 1.0f); nap(400); deliver(); e->setParameter(e, kR + oWave, 0.5f);
    check(get(kL + oWave) == 0.5f, "going back to an earlier choice works", get(kL + oWave));
    e->setParameter(e, kLink, 0.0f); e->setParameter(e, kR + oCutoff, 0.2f); e->setParameter(e, kL + oCutoff, 0.6f);
    check(get(kR + oCutoff) == 0.2f && get(kL + oCutoff) == 0.6f, "Link off: each side its own", get(kR + oCutoff));
    e->setParameter(e, kLink, 1.0f); check(same() && get(kR + oCutoff) == 0.6f, "Link on: right follows left", get(kR + oCutoff));
    // Rate reads as notes after a press of Sync, with one redraw
    char a[64] = {}, b[64] = {}; nap(100); run(0.05, 0); redraws = 0; call(effGetParamDisplay, kL + oRate, 0, a); e->setParameter(e, kSync, 1.0f); call(effGetParamDisplay, kL + oRate, 0, b); run(0.2, 0);
    check(std::string(a).find("Hz") != std::string::npos && std::string(b).find('/') != std::string::npos, (std::string("Rate: ") + a + " becomes " + b).c_str(), 0); check(redraws == 1, "   the texts are redrawn once", redraws);
    // state, linked and not
    for (float linked : { 1.0f, 0.0f })
    {
        e->setParameter(e, kLink, linked); std::vector<float> want; for (int p = 2; p < kNumUser; ++p) e->setParameter(e, p, (float)((p * 37) % 101) / 100.0f);
        for (int p = 0; p < kNumUser; ++p) want.push_back(get(p));
        void* chunk = nullptr; const VstIntPtr size = call(effGetChunk, 0, 0, &chunk); std::vector<char> keep((char*)chunk, (char*)chunk + size);
        pick("Two Minds"); call(effSetChunk, 0, size, keep.data()); nap(120); deliver(); double off = 0; for (int p = 0; p < kNumUser; ++p) off = std::max(off, (double)std::fabs(want[(size_t)p] - get(p)));
        check(off < 1e-6, linked > 0.5f ? "a linked project comes back" : "an unlinked project comes back", off);
    }
    call(effMainsChanged, 0, 0); call(effClose);
    std::printf("screen: %d failed\n", bad);
    return bad ? 1 : 0;
}
