#pragma once
#include <array>
#include <vector>
#include "Common.h"

namespace wr
{
// ---------------------------------------------------------------- helpers
struct DelayLine
{
    std::vector<float> buf;
    int mask = 0, w = 0;

    void init (int maxSamples)
    {
        int n = 1;
        while (n < maxSamples + 4) n <<= 1;
        buf.assign ((size_t) n, 0.0f);
        mask = n - 1;
        w = 0;
    }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }
    void push (float v) { buf[(size_t) w] = v; w = (w + 1) & mask; }

    // d = delay in samples (>= 1). d = 1 returns the most recently pushed sample.
    float read (float d) const
    {
        const float rp = (float) w - d;
        const int i0 = (int) std::floor (rp);
        const float fr = rp - (float) i0;
        const float a = buf[(size_t) (i0 & mask)];
        const float b = buf[(size_t) ((i0 + 1) & mask)];
        return a + (b - a) * fr;
    }
};

struct OnePole
{
    float z = 0.0f, a = 1.0f;
    void setCutoff (float fc, double sr)
    {
        fc = clampf (fc, 10.0f, (float) (0.45 * sr));
        a = 1.0f - std::exp ((float) (-kTwoPi * (double) fc / sr));
    }
    float lp (float x) { z += a * (x - z); return z; }
    void reset() { z = 0.0f; }
};

struct DcBlock
{
    float x1 = 0.0f, y1 = 0.0f;
    float process (float x) { const float y = x - x1 + 0.995f * y1; x1 = x; y1 = y; return y; }
    void reset() { x1 = y1 = 0.0f; }
};

struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void reset() { z1 = z2 = 0.0f; }

    void setCoefs (double B0, double B1, double B2, double A0, double A1, double A2)
    {
        b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0);
        a1 = (float) (A1 / A0); a2 = (float) (A2 / A0);
    }

    void setPeak (double sr, double f, double q, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0), w0 = kTwoPi * f / sr;
        const double c = std::cos (w0), al = std::sin (w0) / (2.0 * q);
        setCoefs (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void setLowShelf (double sr, double f, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0), w0 = kTwoPi * f / sr;
        const double c = std::cos (w0), s = std::sin (w0);
        const double beta = 2.0 * std::sqrt (A) * (s / 2.0 * std::sqrt (2.0));
        setCoefs (A * ((A + 1) - (A - 1) * c + beta), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - beta),
                  (A + 1) + (A - 1) * c + beta, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - beta);
    }
    void setHighShelf (double sr, double f, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0), w0 = kTwoPi * f / sr;
        const double c = std::cos (w0), s = std::sin (w0);
        const double beta = 2.0 * std::sqrt (A) * (s / 2.0 * std::sqrt (2.0));
        setCoefs (A * ((A + 1) + (A - 1) * c + beta), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - beta),
                  (A + 1) - (A - 1) * c + beta, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - beta);
    }
};

// ---------------------------------------------------------------- Distortion
class Distortion
{
public:
    struct P { bool on = false; int type = 0; float drive = 0.3f, tone = 0.8f, mix = 1.0f; } p;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (int c = 0; c < 2; ++c) { lp[c].reset(); dc[c].reset(); hold[c] = 0.0f; }
        holdCount = 0;
    }

    void process (float* l, float* r, int n)
    {
        if (! p.on) return;

        const float drv = 1.0f + p.drive * p.drive * 60.0f;
        const float fc = 200.0f * std::exp2 (p.tone * 6.6f);
        for (auto& f : lp) f.setCutoff (fc, sr);

        const float bits = 16.0f - 12.0f * p.drive;
        const float steps = std::exp2 (bits - 1.0f);
        const int holdN = 1 + (int) (p.drive * 24.0f);

        float* ch[2] = { l, r };
        for (int i = 0; i < n; ++i)
        {
            const bool newHold = (holdCount == 0);
            for (int c = 0; c < 2; ++c)
            {
                const float x = ch[c][i];
                float y;
                switch (p.type)
                {
                    case 1:  y = clampf (x * drv, -1.0f, 1.0f); break;
                    case 2:  y = std::sin (x * drv * 1.5707963f); break;
                    case 3:
                        if (newHold) hold[c] = std::round (x * steps) / steps;
                        y = hold[c] * 1.5f;
                        break;
                    case 4:  y = std::tanh (x * drv * 0.8f + 0.25f) - std::tanh (0.25f); break;
                    default: y = std::tanh (x * drv); break;
                }
                y = dc[c].process (y) * 0.5f;
                y = lp[c].lp (y);
                ch[c][i] = x + p.mix * (y - x);
            }
            if (++holdCount >= holdN) holdCount = 0;
        }
    }

private:
    double sr = 44100.0;
    OnePole lp[2];
    DcBlock dc[2];
    float hold[2] = { 0, 0 };
    int holdCount = 0;
};

// ---------------------------------------------------------------- Phaser
class Phaser
{
public:
    struct P { bool on = false; float rate = 0.4f, depth = 0.7f, fb = 0.3f, mix = 0.5f; } p;

    void prepare (double sampleRate)
    {
        sr = sampleRate; phase = 0.0f;
        for (auto& c : z) for (auto& s : c) s = 0.0f;
        fbState[0] = fbState[1] = 0.0f;
    }

    void process (float* l, float* r, int n)
    {
        if (! p.on) return;
        float* ch[2] = { l, r };
        const float inc = p.rate / (float) sr;

        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < 2; ++c)
            {
                float ph = phase + (c == 1 ? 0.25f : 0.0f);
                ph -= std::floor (ph);
                const float lfo = 0.5f + 0.5f * std::sin ((float) kTwoPi * ph);
                const float f = 250.0f * std::exp2 (lfo * p.depth * 4.0f);
                const float t = std::tan ((float) kPi * std::min (f, (float) (0.45 * sr)) / (float) sr);
                const float a = (t - 1.0f) / (t + 1.0f);

                const float x = ch[c][i];
                float in = x + fbState[c] * p.fb;
                for (int s = 0; s < 6; ++s)
                {
                    const float y = a * in + z[c][s];
                    z[c][s] = in - a * y;
                    in = y;
                }
                fbState[c] = in;
                ch[c][i] = x + p.mix * 0.5f * (in - x);
            }
            phase += inc;
            if (phase >= 1.0f) phase -= 1.0f;
        }
    }

private:
    double sr = 44100.0;
    float phase = 0.0f, z[2][6] = {}, fbState[2] = { 0, 0 };
};

// ---------------------------------------------------------------- Flanger
class Flanger
{
public:
    struct P { bool on = false; float rate = 0.25f, depth = 0.6f, fb = 0.5f, mix = 0.5f; } p;

    void prepare (double sampleRate)
    {
        sr = sampleRate; phase = 0.0f;
        for (auto& d : dl) d.init ((int) (0.02 * sr));
        fbState[0] = fbState[1] = 0.0f;
    }

    void process (float* l, float* r, int n)
    {
        if (! p.on) return;
        float* ch[2] = { l, r };
        const float inc = p.rate / (float) sr;
        const float fb = clampf (p.fb, -0.95f, 0.95f);

        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < 2; ++c)
            {
                float ph = phase + (c == 1 ? 0.25f : 0.0f);
                ph -= std::floor (ph);
                const float lfo = 0.5f - 0.5f * std::cos ((float) kTwoPi * ph);
                const float dMs = 0.3f + p.depth * 6.0f * lfo;
                const float d = std::max (1.0f, dMs * 0.001f * (float) sr);

                const float x = ch[c][i];
                const float y = dl[c].read (d);
                dl[c].push (x + fb * y);
                ch[c][i] = x + p.mix * 0.5f * (y - x);
            }
            phase += inc;
            if (phase >= 1.0f) phase -= 1.0f;
        }
    }

private:
    double sr = 44100.0;
    float phase = 0.0f, fbState[2] = { 0, 0 };
    DelayLine dl[2];
};

// ---------------------------------------------------------------- Chorus
class Chorus
{
public:
    struct P { bool on = false; float rate = 0.6f, depth = 0.5f, mix = 0.5f; } p;

    void prepare (double sampleRate)
    {
        sr = sampleRate; phase = 0.0f;
        for (auto& d : dl) d.init ((int) (0.06 * sr));
    }

    void process (float* l, float* r, int n)
    {
        if (! p.on) return;
        float* ch[2] = { l, r };
        const float inc = p.rate / (float) sr;

        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < 2; ++c)
            {
                const float x = ch[c][i];
                dl[c].push (x);

                float wet = 0.0f;
                for (int k = 0; k < 3; ++k)
                {
                    float ph = phase + (float) k / 3.0f + (c == 1 ? 0.5f / 3.0f : 0.0f);
                    ph -= std::floor (ph);
                    const float lfo = std::sin ((float) kTwoPi * ph);
                    const float dMs = 15.0f + lfo * p.depth * 8.0f;
                    wet += dl[c].read (std::max (1.0f, dMs * 0.001f * (float) sr));
                }
                wet *= (1.0f / 3.0f);
                ch[c][i] = x + p.mix * (wet - x);
            }
            phase += inc;
            if (phase >= 1.0f) phase -= 1.0f;
        }
    }

private:
    double sr = 44100.0;
    float phase = 0.0f;
    DelayLine dl[2];
};

// ---------------------------------------------------------------- EQ (low shelf / mid peak / high shelf)
class Eq3
{
public:
    struct P { bool on = false; float low = 0.0f, mid = 0.0f, midFreq = 1000.0f, high = 0.0f; } p;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (int c = 0; c < 2; ++c) { lo[c].reset(); md[c].reset(); hi[c].reset(); }
        last = { -999, -999, -999, -999 };
    }

    void process (float* l, float* r, int n)
    {
        if (! p.on) return;
        if (last[0] != p.low || last[1] != p.mid || last[2] != p.midFreq || last[3] != p.high)
        {
            last = { p.low, p.mid, p.midFreq, p.high };
            for (int c = 0; c < 2; ++c)
            {
                lo[c].setLowShelf (sr, 120.0, p.low);
                md[c].setPeak (sr, std::min ((double) p.midFreq, 0.45 * sr), 0.9, p.mid);
                hi[c].setHighShelf (sr, std::min (6000.0, 0.45 * sr), p.high);
            }
        }
        float* ch[2] = { l, r };
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
                ch[c][i] = hi[c].process (md[c].process (lo[c].process (ch[c][i])));
    }

private:
    double sr = 44100.0;
    Biquad lo[2], md[2], hi[2];
    std::array<float, 4> last { -999, -999, -999, -999 };
};

// ---------------------------------------------------------------- Compressor
class Compressor
{
public:
    struct P { bool on = false; float thr = -18.0f, ratio = 4.0f, atk = 10.0f, rel = 120.0f, makeup = 0.0f, mix = 1.0f; } p;

    void prepare (double sampleRate) { sr = sampleRate; env = 0.0f; }

    void process (float* l, float* r, int n)
    {
        if (! p.on) return;
        const float atkC = 1.0f - std::exp (-1.0f / (std::max (0.1f, p.atk) * 0.001f * (float) sr));
        const float relC = 1.0f - std::exp (-1.0f / (std::max (1.0f, p.rel) * 0.001f * (float) sr));
        const float slope = 1.0f - 1.0f / std::max (1.0f, p.ratio);
        const float makeup = dbToGain (p.makeup);

        for (int i = 0; i < n; ++i)
        {
            const float level = std::max (std::fabs (l[i]), std::fabs (r[i]));
            const float lv = 20.0f * std::log10 (std::max (level, 1e-6f));
            const float over = lv - p.thr;

            float gr; // gain reduction in dB (>= 0)
            if (over <= -3.0f) gr = 0.0f;
            else if (over >= 3.0f) gr = over * slope;
            else { const float t = over + 3.0f; gr = slope * t * t / 12.0f; }

            env += (gr - env) * (gr > env ? atkC : relC);
            const float g = dbToGain (-env) * makeup;

            l[i] += p.mix * (l[i] * g - l[i]);
            r[i] += p.mix * (r[i] * g - r[i]);
        }
    }

private:
    double sr = 44100.0;
    float env = 0.0f;
};

// ---------------------------------------------------------------- Delay
class StereoDelay
{
public:
    struct P { bool on = false; float timeMs = 350.0f; int sync = 0; float fb = 0.4f, tone = 0.6f; bool pingPong = true; float mix = 0.3f; } p;
    double bpm = 120.0;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (auto& d : dl) d.init ((int) (4.0 * sr));
        for (auto& f : lp) f.reset();
        cur[0] = cur[1] = (float) (0.35 * sr);
    }

    void process (float* l, float* r, int n)
    {
        if (! p.on) return;
        static const float beats[] = { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f };
        const int si = std::clamp (p.sync, 0, 6);
        double seconds = si == 0 ? (double) p.timeMs * 0.001 : (double) beats[si] * 60.0 / std::max (30.0, bpm);
        const float target = (float) clampf ((float) (seconds * sr), 2.0f, (float) (3.9 * sr));

        const float smooth = 1.0f - std::exp (-1.0f / (0.03f * (float) sr));
        const float fbk = clampf (p.fb, 0.0f, 0.95f);
        const float fc = 500.0f * std::exp2 (p.tone * 5.3f);
        for (auto& f : lp) f.setCutoff (fc, sr);

        for (int i = 0; i < n; ++i)
        {
            cur[0] += (target - cur[0]) * smooth;
            cur[1] = cur[0];

            const float inL = l[i], inR = r[i];
            const float wl = dl[0].read (cur[0]);
            const float wr_ = dl[1].read (cur[1]);
            const float fl = lp[0].lp (wl) * fbk;
            const float fr = lp[1].lp (wr_) * fbk;

            if (p.pingPong)
            {
                dl[0].push ((inL + inR) * 0.5f + fr);
                dl[1].push (fl);
            }
            else
            {
                dl[0].push (inL + fl);
                dl[1].push (inR + fr);
            }

            l[i] = inL + p.mix * (wl - inL);
            r[i] = inR + p.mix * (wr_ - inR);
        }
    }

private:
    double sr = 44100.0;
    DelayLine dl[2];
    OnePole lp[2];
    float cur[2] = { 0, 0 };
};

// ---------------------------------------------------------------- Reverb (Freeverb)
class Reverb
{
public:
    struct P { bool on = false; float size = 0.6f, damp = 0.4f, width = 1.0f, mix = 0.25f; } p;

    void prepare (double sampleRate)
    {
        static const int combT[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
        static const int apT[4] = { 556, 441, 341, 225 };
        const double k = sampleRate / 44100.0;
        for (int c = 0; c < 2; ++c)
        {
            const int spread = c == 1 ? 23 : 0;
            for (int i = 0; i < 8; ++i) comb[c][i].init (std::max (1, (int) ((combT[i] + spread) * k)));
            for (int i = 0; i < 4; ++i) ap[c][i].init (std::max (1, (int) ((apT[i] + spread) * k)));
        }
    }

    void process (float* l, float* r, int n)
    {
        if (! p.on) return;
        const float fb = p.size * 0.28f + 0.7f;
        const float d1 = p.damp * 0.4f;
        const float wet1 = p.mix * 3.0f * (p.width * 0.5f + 0.5f);
        const float wet2 = p.mix * 3.0f * ((1.0f - p.width) * 0.5f);
        const float dry = 1.0f - p.mix * 0.5f;

        for (int i = 0; i < n; ++i)
        {
            const float in = (l[i] + r[i]) * 0.015f;
            float o[2] = { 0, 0 };
            for (int c = 0; c < 2; ++c)
            {
                for (int k = 0; k < 8; ++k) o[c] += comb[c][k].process (in, fb, d1);
                for (int k = 0; k < 4; ++k) o[c] = ap[c][k].process (o[c]);
            }
            l[i] = l[i] * dry + o[0] * wet1 + o[1] * wet2;
            r[i] = r[i] * dry + o[1] * wet1 + o[0] * wet2;
        }
    }

private:
    struct Comb
    {
        std::vector<float> buf; int idx = 0; float store = 0.0f;
        void init (int size) { buf.assign ((size_t) size, 0.0f); idx = 0; store = 0.0f; }
        float process (float in, float fb, float damp)
        {
            const float out = buf[(size_t) idx];
            store = out * (1.0f - damp) + store * damp;
            buf[(size_t) idx] = in + store * fb;
            if (++idx >= (int) buf.size()) idx = 0;
            return out;
        }
    };
    struct Allpass
    {
        std::vector<float> buf; int idx = 0;
        void init (int size) { buf.assign ((size_t) size, 0.0f); idx = 0; }
        float process (float in)
        {
            const float b = buf[(size_t) idx];
            const float out = -in + b;
            buf[(size_t) idx] = in + b * 0.5f;
            if (++idx >= (int) buf.size()) idx = 0;
            return out;
        }
    };
    Comb comb[2][8];
    Allpass ap[2][4];
};

// ---------------------------------------------------------------- Chain
class FxChain
{
public:
    Distortion dist; Phaser phaser; Flanger flanger; Chorus chorus;
    Eq3 eq; Compressor comp; StereoDelay delay; Reverb reverb;

    void prepare (double sr)
    {
        dist.prepare (sr); phaser.prepare (sr); flanger.prepare (sr); chorus.prepare (sr);
        eq.prepare (sr); comp.prepare (sr); delay.prepare (sr); reverb.prepare (sr);
    }

    void process (float* l, float* r, int n, double bpm)
    {
        delay.bpm = bpm;
        dist.process (l, r, n);
        phaser.process (l, r, n);
        flanger.process (l, r, n);
        chorus.process (l, r, n);
        eq.process (l, r, n);
        comp.process (l, r, n);
        delay.process (l, r, n);
        reverb.process (l, r, n);
    }
};
} // namespace wr
