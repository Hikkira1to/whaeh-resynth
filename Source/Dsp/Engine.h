#pragma once
#include <array>
#include <cstring>
#include "Common.h"
#include "Wavetable.h"

namespace wr
{
constexpr int kMaxVoices = 16;
constexpr int kMaxUnison = 8;
constexpr int kChunk = 8; // control-rate block size (samples)

struct LfoParams
{
    int shape = 0;     // 0 sine, 1 tri, 2 saw, 3 square, 4 sample&hold
    float rate = 2.0f; // Hz
    float amt = 0.0f;  // 0..1
    int dest = 0;      // 0 off, 1 posA, 2 posB, 3 morph, 4 cutoff, 5 pitch, 6 level
};

struct SynthParams
{
    float posA = 0.0f, posB = 0.0f, morph = 0.0f;   // 0..1
    float octave = 0.0f, fine = 0.0f;               // octaves, cents
    int uniVoices = 1;
    float uniDetune = 0.2f, uniSpread = 0.6f;
    float sub = 0.0f, noise = 0.0f;

    float aAtk = 0.005f, aDec = 0.3f, aSus = 0.8f, aRel = 0.3f;
    int fType = 0;                                  // 0 LP12, 1 HP12, 2 BP, 3 Notch, 4 LP24
    float fCut = 20000.0f, fRes = 0.1f, fEnv = 0.0f, fKey = 0.0f;
    float eAtk = 0.005f, eDec = 0.3f, eSus = 0.0f, eRel = 0.3f;

    LfoParams lfo[2];
    float bendRange = 2.0f;
};

struct EnvCoefs
{
    float attInc = 0.01f, decCoef = 0.01f, sus = 1.0f, relCoef = 0.01f;

    void set (float a, float d, float s, float r, double sr)
    {
        attInc = (float) (1.0 / std::max (1.0, (double) a * sr));
        decCoef = (float) (1.0 - std::exp (-4.6 / std::max (1.0, (double) d * sr)));
        relCoef = (float) (1.0 - std::exp (-4.6 / std::max (1.0, (double) r * sr)));
        sus = clampf (s, 0.0f, 1.0f);
    }
};

struct Adsr
{
    enum Stage { Idle, Att, Dec, Sus, Rel };
    Stage st = Idle;
    float v = 0.0f;

    void noteOn()  { st = Att; }
    void noteOff() { if (st != Idle) st = Rel; }
    bool isReleasing() const { return st == Rel; }

    float next (const EnvCoefs& c)
    {
        switch (st)
        {
            case Att:
                v += c.attInc;
                if (v >= 1.0f) { v = 1.0f; st = Dec; }
                break;
            case Dec:
                v += (c.sus - v) * c.decCoef;
                if (std::fabs (v - c.sus) < 1e-5f) { v = c.sus; st = Sus; }
                break;
            case Sus:
                v = c.sus;
                break;
            case Rel:
                v -= v * c.relCoef;
                if (v < 1e-5f) { v = 0.0f; st = Idle; }
                break;
            default:
                v = 0.0f;
                break;
        }
        return v;
    }
};

// Zavalishin TPT state variable filter
struct Svf
{
    float ic1 = 0.0f, ic2 = 0.0f;

    struct Coef { float a1 = 0, a2 = 0, a3 = 0, k = 1; };

    static Coef makeCoef (float cutoffHz, float res, double sr)
    {
        const float fc = clampf (cutoffHz, 15.0f, (float) (0.45 * sr));
        const float g = (float) std::tan (kPi * (double) fc / sr);
        Coef c;
        c.k = 2.0f - 1.8f * clampf (res, 0.0f, 1.0f); // max Q = 5 (about +14 dB peak)
        c.a1 = 1.0f / (1.0f + g * (g + c.k));
        c.a2 = g * c.a1;
        c.a3 = g * c.a2;
        return c;
    }

    // returns { lp, bp, hp, notch } via type index
    float process (float v0, const Coef& c, int mode)
    {
        const float v3 = v0 - ic2;
        const float v1 = c.a1 * ic1 + c.a2 * v3;
        const float v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;

        switch (mode)
        {
            case 1:  return v0 - c.k * v1 - v2;  // high pass
            case 2:  return v1;                   // band pass
            case 3:  return v0 - c.k * v1;        // notch
            default: return v2;                   // low pass
        }
    }
    void reset() { ic1 = ic2 = 0.0f; }
};

struct ModValues
{
    float posA = 0, posB = 0, morph = 0;
    float cutoffOct = 0, pitchSemis = 0;
    float level = 1;
};

struct Lfo
{
    float phase = 0.0f, sh = 0.0f;
    Rng rng;

    float tick (const LfoParams& p, int n, double sr)
    {
        phase += p.rate * (float) n / (float) sr;
        if (phase >= 1.0f)
        {
            phase -= std::floor (phase);
            sh = rng.bi();
        }
        switch (p.shape)
        {
            case 1:  return 4.0f * std::fabs (phase - 0.5f) - 1.0f;
            case 2:  return 2.0f * phase - 1.0f;
            case 3:  return phase < 0.5f ? 1.0f : -1.0f;
            case 4:  return sh;
            default: return std::sin ((float) kTwoPi * phase);
        }
    }
};

class SynthEngine
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (auto& v : voices) v = Voice();
        lfos[0] = Lfo(); lfos[1] = Lfo();
        lfos[0].rng.s = 0xA341316Cu;
        lfos[1].rng.s = 0xC8013EA4u;
        setParams (params);
    }

    void setTables (const Wavetable* a, const Wavetable* b)
    {
        if (a) tabA = a;
        if (b) tabB = b;
    }

    void setParams (const SynthParams& p)
    {
        params = p;
        params.uniVoices = std::clamp (params.uniVoices, 1, kMaxUnison);
        ampC.set (p.aAtk, p.aDec, p.aSus, p.aRel, sr);
        fltC.set (p.eAtk, p.eDec, p.eSus, p.eRel, sr);

        // unison layout
        const int n = params.uniVoices;
        const float det = params.uniDetune * params.uniDetune * 100.0f; // cents at full
        maxRatio = 1.0f;
        for (int i = 0; i < n; ++i)
        {
            const float pos = n > 1 ? ((float) i / (float) (n - 1)) * 2.0f - 1.0f : 0.0f;
            uniRatio[(size_t) i] = std::pow (2.0f, pos * det / 1200.0f);
            maxRatio = std::max (maxRatio, uniRatio[(size_t) i]);
            const float pan = pos * params.uniSpread;          // -1..1
            const float ang = (pan * 0.5f + 0.5f) * (float) (kPi * 0.5);
            uniGainL[(size_t) i] = std::cos (ang);
            uniGainR[(size_t) i] = std::sin (ang);
        }
        uniNorm = 1.0f / std::sqrt ((float) n);
        // centre pan -> cos(pi/4) = 0.707, compensate so mono sum stays comparable
        for (int i = 0; i < n; ++i)
        {
            uniGainL[(size_t) i] *= 1.4142f;
            uniGainR[(size_t) i] *= 1.4142f;
        }
    }

    void noteOn (int note, float velocity)
    {
        Voice* v = nullptr;

        // retrigger same note
        for (auto& c : voices)
            if (c.active && c.note == note && ! c.gateReleased()) { v = &c; break; }

        if (v == nullptr)
            for (auto& c : voices)
                if (! c.active) { v = &c; break; }

        if (v == nullptr) // steal: quietest releasing voice, else the oldest
        {
            float best = 1e9f;
            for (auto& c : voices)
                if (c.amp.isReleasing() && c.amp.v < best) { best = c.amp.v; v = &c; }
            if (v == nullptr)
            {
                uint32_t oldest = 0xFFFFFFFFu;
                for (auto& c : voices)
                    if (c.age < oldest) { oldest = c.age; v = &c; }
            }
        }

        const bool fresh = ! v->active;
        v->active = true;
        v->note = note;
        v->vel = clampf (velocity, 0.0f, 1.0f);
        v->held = false;
        v->age = ++ageCounter;
        v->baseFreq = 440.0 * std::pow (2.0, ((double) note - 69.0) / 12.0);
        if (fresh)
        {
            v->amp.v = 0.0f;
            v->flt.v = 0.0f;
            v->f1[0].reset(); v->f1[1].reset(); v->f2[0].reset(); v->f2[1].reset();
            v->subPhase = 0.0f;
        }
        for (int i = 0; i < kMaxUnison; ++i)
            v->phase[(size_t) i] = (i == 0 && params.uniVoices == 1) ? 0.0f : rng.uni();
        v->amp.noteOn();
        v->flt.noteOn();
    }

    void noteOff (int note)
    {
        for (auto& c : voices)
            if (c.active && c.note == note && ! c.gateReleased())
            {
                if (sustainDown) c.held = true;
                else { c.amp.noteOff(); c.flt.noteOff(); }
            }
    }

    void setSustain (bool down)
    {
        sustainDown = down;
        if (! down)
            for (auto& c : voices)
                if (c.active && c.held) { c.held = false; c.amp.noteOff(); c.flt.noteOff(); }
    }

    void allNotesOff()
    {
        for (auto& c : voices) { c.amp.noteOff(); c.flt.noteOff(); c.held = false; }
    }

    void pitchBend (float norm) { bend = clampf (norm, -1.0f, 1.0f); }

    // Overwrites outL/outR with n samples.
    void render (float* outL, float* outR, int n)
    {
        std::memset (outL, 0, sizeof (float) * (size_t) n);
        std::memset (outR, 0, sizeof (float) * (size_t) n);

        if (tabA == nullptr || tabB == nullptr)
            return;

        int done = 0;
        while (done < n)
        {
            const int chunk = std::min (kChunk, n - done);

            ModValues m;
            for (int k = 0; k < 2; ++k)
            {
                const auto& lp = params.lfo[k];
                const float raw = lfos[k].tick (lp, chunk, sr); // -1..1
                const float v = raw * lp.amt;
                switch (lp.dest)
                {
                    case 1: m.posA += v; break;
                    case 2: m.posB += v; break;
                    case 3: m.morph += v; break;
                    case 4: m.cutoffOct += v * 4.0f; break;
                    case 5: m.pitchSemis += v * 2.0f; break;
                    case 6: m.level *= 1.0f - lp.amt * (0.5f - 0.5f * raw); break; // tremolo
                    default: break;
                }
            }

            for (auto& v : voices)
                if (v.active)
                    renderVoice (v, m, chunk, outL + done, outR + done);

            done += chunk;
        }
    }

private:
    struct Voice
    {
        bool active = false, held = false;
        int note = -1;
        float vel = 0.0f;
        uint32_t age = 0;
        double baseFreq = 440.0;
        std::array<float, kMaxUnison> phase {};
        float subPhase = 0.0f;
        Adsr amp, flt;
        Svf f1[2], f2[2];

        bool gateReleased() const { return amp.st == Adsr::Rel || amp.st == Adsr::Idle; }
    };

    void renderVoice (Voice& v, const ModValues& m, int n, float* outL, float* outR)
    {
        const int nUni = params.uniVoices;

        // ----- control-rate values
        const float semis = params.octave * 12.0f + params.fine * 0.01f + bend * params.bendRange + m.pitchSemis;
        const double fBase = v.baseFreq * std::pow (2.0, (double) semis / 12.0);
        const float incBase = clampf ((float) (fBase / sr), 0.0f, 0.2f);
        float inc[kMaxUnison];
        for (int i = 0; i < nUni; ++i)
            inc[i] = std::min (0.45f, incBase * uniRatio[(size_t) i]);
        const int mip = Wavetable::mipForIncrement (std::min (0.45f, incBase * maxRatio));

        const float posA = clampf (params.posA + m.posA, 0.0f, 1.0f) * (float) (kNumFrames - 1);
        const float posB = clampf (params.posB + m.posB, 0.0f, 1.0f) * (float) (kNumFrames - 1);
        const float mo = clampf (params.morph + m.morph, 0.0f, 1.0f);
        const float wA = std::cos (mo * (float) (kPi * 0.5));
        const float wB = std::sin (mo * (float) (kPi * 0.5));

        const float cutOct = params.fEnv * 5.0f * v.flt.v + m.cutoffOct
                             + params.fKey * ((float) v.note - 60.0f) / 12.0f;
        const float cutoff = params.fCut * std::exp2 (cutOct);
        const auto fc = Svf::makeCoef (cutoff, params.fRes, sr);
        const auto fc2 = Svf::makeCoef (cutoff, 0.3f, sr); // calm second stage for the 24 dB slope
        const bool lp24 = params.fType == 4;
        const int fmode = lp24 ? 0 : params.fType;

        const float velGain = 0.35f + 0.65f * v.vel;
        const float voiceGain = 0.25f * velGain * m.level * uniNorm;
        const float subInc = incBase * 0.5f;

        for (int s = 0; s < n; ++s)
        {
            const float a = v.amp.next (ampC);
            v.flt.next (fltC);
            if (v.amp.st == Adsr::Idle)
            {
                v.active = false;
                break;
            }

            float sl = 0.0f, sr_ = 0.0f;
            for (int u = 0; u < nUni; ++u)
            {
                float ph = v.phase[(size_t) u] + inc[u];
                if (ph >= 1.0f) ph -= 1.0f;
                v.phase[(size_t) u] = ph;

                float x = 0.0f;
                if (wA > 1e-4f) x += wA * tabA->read (mip, posA, ph);
                if (wB > 1e-4f) x += wB * tabB->read (mip, posB, ph);

                sl += x * uniGainL[(size_t) u];
                sr_ += x * uniGainR[(size_t) u];
            }

            if (params.sub > 0.0f)
            {
                v.subPhase += subInc;
                if (v.subPhase >= 1.0f) v.subPhase -= 1.0f;
                const float sub = std::sin ((float) kTwoPi * v.subPhase) * params.sub * 0.7f * (1.0f / uniNorm) * 0.5f;
                sl += sub;
                sr_ += sub;
            }
            if (params.noise > 0.0f)
            {
                sl += rng.bi() * params.noise * 0.35f * (1.0f / uniNorm) * 0.5f;
                sr_ += rng.bi() * params.noise * 0.35f * (1.0f / uniNorm) * 0.5f;
            }

            float l = v.f1[0].process (sl, fc, fmode);
            float r = v.f1[1].process (sr_, fc, fmode);
            if (lp24)
            {
                l = v.f2[0].process (l, fc2, 0);
                r = v.f2[1].process (r, fc2, 0);
            }

            const float g = a * voiceGain;
            outL[s] += l * g;
            outR[s] += r * g;
        }
    }

    double sr = 44100.0;
    SynthParams params;
    EnvCoefs ampC, fltC;
    const Wavetable* tabA = nullptr;
    const Wavetable* tabB = nullptr;
    std::array<Voice, kMaxVoices> voices;
    Lfo lfos[2];
    Rng rng;
    uint32_t ageCounter = 0;
    bool sustainDown = false;
    float bend = 0.0f;

    std::array<float, kMaxUnison> uniRatio {}, uniGainL {}, uniGainR {};
    float uniNorm = 1.0f, maxRatio = 1.0f;
};
} // namespace wr
