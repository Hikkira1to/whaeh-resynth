// Standalone test of the DSP core (no JUCE needed).
// Build:  g++ -std=c++17 -O2 -Wall -Wextra -I../Source/Dsp dsp_test.cpp -o dsp_test
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "Engine.h"
#include "Effects.h"

using namespace wr;

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { std::printf ("FAIL: %s\n", msg); ++failures; } else std::printf ("ok:   %s\n", msg); } while (0)

static bool finiteBuf (const std::vector<float>& v, float limit)
{
    for (float x : v)
        if (! std::isfinite (x) || std::fabs (x) > limit) return false;
    return true;
}

// fraction of a frame's energy sitting in harmonic bin 1
static double fundamentalShare (const Wavetable& wt, int frame)
{
    std::vector<cd> a ((size_t) kFrameSize);
    const float* r = wt.row (0, frame);
    for (int i = 0; i < kFrameSize; ++i) a[(size_t) i] = cd (r[i], 0);
    fftInPlace (a, false);
    double tot = 0, f1 = 0;
    for (int k = 1; k < kFrameSize / 2; ++k) tot += std::norm (a[(size_t) k]);
    f1 = std::norm (a[1]);
    return tot > 0 ? f1 / tot : 0;
}

int main()
{
    const double sr = 44100.0;

    // ---- 1. resynthesis from a synthetic 220 Hz "sample" with harmonics + slow vibrato
    std::vector<float> x ((size_t) sr * 2);
    double ph = 0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double f = 220.0 * (1.0 + 0.01 * std::sin (kTwoPi * 5.0 * (double) i / sr));
        ph += f / sr;
        float v = 0;
        for (int h = 1; h <= 6; ++h) v += (float) (std::sin (kTwoPi * ph * h) / h);
        x[i] = v * 0.5f;
    }

    auto wtPitch = Wavetable::fromAudio (x, sr, SliceMode::PitchSync);
    auto wtSlice = Wavetable::fromAudio (x, sr, SliceMode::Slice);
    CHECK (wtPitch != nullptr && wtSlice != nullptr, "tables built from audio");

    double shareP = 0, shareS = 0;
    for (int f = 0; f < kNumFrames; ++f) { shareP += fundamentalShare (*wtPitch, f); shareS += fundamentalShare (*wtSlice, f); }
    shareP /= kNumFrames; shareS /= kNumFrames;
    std::printf ("      avg fundamental share: pitch-sync %.3f, slice %.3f\n", shareP, shareS);
    CHECK (shareP > 0.5, "pitch-sync frames are real single cycles (fundamental dominant)");

    // silence / too short must be rejected
    CHECK (Wavetable::fromAudio (std::vector<float> (5000, 0.0f), sr, SliceMode::Slice) == nullptr, "silence rejected");
    CHECK (Wavetable::fromAudio (std::vector<float> (10, 0.5f), sr, SliceMode::Slice) == nullptr, "too-short sample rejected");
    // short and noisy samples must not crash
    { std::vector<float> n ((size_t) 3000); Rng r; for (auto& v : n) v = r.bi();
      CHECK (Wavetable::fromAudio (n, sr, SliceMode::PitchSync) != nullptr, "short noise sample in pitch-sync mode does not crash"); }

    // ---- 2. engine: pitch and level
    auto defA = Wavetable::makeDefault (0), defB = Wavetable::makeDefault (1);
    SynthEngine eng;
    eng.prepare (sr);
    eng.setTables (defA.get(), defB.get());
    SynthParams p;
    p.posA = 1.0f; p.uniVoices = 1; p.aAtk = 0.001f; p.aSus = 1.0f;
    eng.setParams (p);
    eng.noteOn (57, 1.0f); // A3 = 220 Hz

    const int N = (int) sr;
    std::vector<float> L ((size_t) N), R ((size_t) N);
    // render in odd-sized blocks to exercise chunking
    for (int done = 0; done < N;) { int n = std::min (137, N - done); eng.render (L.data() + done, R.data() + done, n); done += n; }
    CHECK (finiteBuf (L, 2.0f) && finiteBuf (R, 2.0f), "engine output finite and bounded");

    int crossings = 0;
    for (int i = N / 2; i + 1 < N; ++i) if (L[(size_t) i] <= 0 && L[(size_t) i + 1] > 0) ++crossings;
    const double est = crossings / (0.5);
    std::printf ("      estimated pitch: %.1f Hz (expected 220)\n", est);
    CHECK (std::fabs (est - 220.0) < 3.0, "pitch of A3 is 220 Hz");

    float pk = 0; for (float v : L) pk = std::max (pk, std::fabs (v));
    std::printf ("      peak level: %.3f\n", pk);
    CHECK (pk > 0.05f && pk < 1.0f, "sensible output level");

    // note off -> silence
    eng.noteOff (57);
    std::vector<float> tail ((size_t) sr * 2), tail2 (tail.size());
    eng.render (tail.data(), tail2.data(), (int) tail.size());
    float lastPk = 0; for (size_t i = tail.size() - 1000; i < tail.size(); ++i) lastPk = std::max (lastPk, std::fabs (tail[i]));
    CHECK (lastPk < 1e-4f, "release ends in silence");

    // ---- 3. every parameter extreme: unison 8, resonance, all filter types, LFOs, 16+ voices
    SynthParams q;
    q.uniVoices = 8; q.uniDetune = 1.0f; q.uniSpread = 1.0f; q.sub = 1.0f; q.noise = 1.0f;
    q.fCut = 300.0f; q.fRes = 1.0f; q.fEnv = 1.0f; q.fKey = 1.0f; q.morph = 0.5f; q.posA = 0.3f; q.posB = 0.9f;
    q.lfo[0] = { 4, 20.0f, 1.0f, 4 }; q.lfo[1] = { 0, 5.0f, 1.0f, 5 };
    bool allOk = true;
    for (int ft = 0; ft < 5; ++ft)
    {
        q.fType = ft;
        SynthEngine e2; e2.prepare (sr); e2.setTables (wtPitch.get(), defB.get()); e2.setParams (q);
        for (int n = 0; n < 24; ++n) e2.noteOn (24 + n * 4, 0.9f); // more notes than voices -> stealing
        std::vector<float> a ((size_t) sr), b (a.size());
        e2.render (a.data(), b.data(), (int) a.size());
        allOk = allOk && finiteBuf (a, 20.0f) && finiteBuf (b, 20.0f);
    }
    CHECK (allOk, "extreme settings: finite output, voice stealing works, all filter types");

    // ---- 4. anti-aliasing: a high note of a bright table should stay clean
    {
        SynthEngine e3; e3.prepare (sr); e3.setTables (defA.get(), defB.get());
        SynthParams sp; sp.posA = 1.0f; sp.aAtk = 0.001f; sp.aSus = 1.0f; e3.setParams (sp);
        e3.noteOn (96, 1.0f); // C7 ~ 2093 Hz
        std::vector<float> a ((size_t) 16384 * 2), b (a.size());
        e3.render (a.data(), b.data(), (int) a.size());
        // dump for offline spectral analysis
        if (FILE* f = std::fopen ("highnote.f32", "wb")) { std::fwrite (a.data() + 16384, sizeof (float), 16384, f); std::fclose (f); }
    }

    // ---- 5. effects: finite and bounded on loud input
    {
        FxChain fx; fx.prepare (sr);
        fx.dist.p.on = fx.phaser.p.on = fx.flanger.p.on = fx.chorus.p.on = true;
        fx.eq.p = { true, 6.0f, -6.0f, 2000.0f, 6.0f };
        fx.comp.p.on = fx.delay.p.on = fx.reverb.p.on = true;
        for (int type = 0; type < 5; ++type)
        {
            fx.dist.p.type = type; fx.dist.p.drive = 1.0f;
            std::vector<float> a ((size_t) sr), b (a.size()); Rng r;
            for (size_t i = 0; i < a.size(); ++i) { a[i] = 0.8f * std::sin ((float) (i * 0.05)) + 0.1f * r.bi(); b[i] = a[i]; }
            for (int done = 0; done < (int) a.size();) { int n = std::min (512, (int) a.size() - done); fx.process (a.data() + done, b.data() + done, n, 133.0); done += n; }
            CHECK (finiteBuf (a, 30.0f) && finiteBuf (b, 30.0f), "fx chain finite (distortion type loop)");
        }
        // delay sync + reverb tail decays
        FxChain fy; fy.prepare (sr); fy.reverb.p.on = true; fy.reverb.p.mix = 0.5f; fy.reverb.p.size = 0.5f;
        std::vector<float> a ((size_t) sr * 6, 0.0f), b (a.size(), 0.0f); a[0] = b[0] = 1.0f;
        fy.process (a.data(), b.data(), (int) a.size(), 120.0);
        float early = 0, late = 0;
        for (size_t i = 4000; i < 14000; ++i) early = std::max (early, std::fabs (a[i]));
        for (size_t i = a.size() - 5000; i < a.size(); ++i) late = std::max (late, std::fabs (a[i]));
        std::printf ("      reverb early %.5f, late %.7f\n", early, late);
        CHECK (early > 1e-4f && late < early * 0.1f, "reverb produces a decaying tail");

        FxChain fd; fd.prepare (sr); fd.delay.p.on = true; fd.delay.p.sync = 3; fd.delay.p.mix = 1.0f; fd.delay.p.pingPong = false;
        std::vector<float> c ((size_t) sr, 0.0f), d (c.size(), 0.0f); c[0] = d[0] = 1.0f;
        fd.process (c.data(), d.data(), (int) c.size(), 120.0); // 1/8 dotted at 120 bpm = 0.375 s
        size_t peakAt = 0; float mx = 0; for (size_t i = 100; i < c.size(); ++i) if (std::fabs (c[i]) > mx) { mx = std::fabs (c[i]); peakAt = i; }
        std::printf ("      delay echo at %.1f ms (expected 375)\n", 1000.0 * (double) peakAt / sr);
        CHECK (std::fabs (1000.0 * (double) peakAt / sr - 375.0) < 15.0, "tempo-synced delay lands on the right time");
    }

    std::printf ("\n%s (%d failures)\n", failures ? "TESTS FAILED" : "ALL TESTS PASSED", failures);
    return failures ? 1 : 0;
}
