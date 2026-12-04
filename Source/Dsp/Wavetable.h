#pragma once
#include <memory>
#include <vector>
#include "Common.h"
#include "Fft.h"

namespace wr
{
constexpr int kFrameSize = 2048;          // points per single-cycle frame
constexpr int kNumFrames = 64;            // frames per table (position axis)
constexpr int kNumMips   = 11;            // band-limited copies (anti-aliasing)
constexpr int kRowStride = kFrameSize + 1; // +1 guard point for linear interpolation

enum class SliceMode
{
    Slice = 0,      // creative: every slice of the sample becomes one cycle
    PitchSync = 1   // clean: detects the pitch and takes exactly one period per frame
};

class Wavetable
{
public:
    Wavetable() = default;

    const float* row (int mip, int frame) const noexcept
    {
        return data.data() + ((size_t) mip * kNumFrames + (size_t) frame) * kRowStride;
    }

    // framePos: 0..kNumFrames-1, phase: 0..1
    float read (int mip, float framePos, float phase) const noexcept
    {
        float fp = framePos < 0.0f ? 0.0f : (framePos > (float) (kNumFrames - 1) ? (float) (kNumFrames - 1) : framePos);
        const int f0 = (int) fp;
        const int f1 = f0 + 1 < kNumFrames ? f0 + 1 : f0;
        const float ff = fp - (float) f0;

        const float p = phase * (float) kFrameSize;
        const int pi = (int) p;
        const float fr = p - (float) pi;
        const int i0 = pi & (kFrameSize - 1);

        const float* a = row (mip, f0);
        const float* b = row (mip, f1);
        const float va = a[i0] + (a[i0 + 1] - a[i0]) * fr;
        const float vb = b[i0] + (b[i0 + 1] - b[i0]) * fr;
        return va + (vb - va) * ff;
    }

    // Number of harmonics kept in a mip level
    static int harmonicsForMip (int m) noexcept
    {
        return m == 0 ? (kFrameSize / 2 - 1) : std::max (1, (kFrameSize / 2) >> m);
    }

    // Which mip level is alias-free for a given phase increment (freq / sampleRate)
    static int mipForIncrement (float inc) noexcept
    {
        const float x = inc * (float) kFrameSize;
        if (x <= 1.0f)
            return 0;
        const int m = (int) std::ceil (std::log2 (x));
        return m > kNumMips - 1 ? kNumMips - 1 : m;
    }

    // ---------------------------------------------------------------------
    // Builds a table from kNumFrames single cycles of kFrameSize points each.
    // Removes DC, evens out the loudness of the frames, creates the mip levels.
    static std::shared_ptr<Wavetable> fromCycles (std::vector<std::vector<float>> cycles)
    {
        auto wt = std::make_shared<Wavetable>();
        wt->data.assign ((size_t) kNumMips * kNumFrames * kRowStride, 0.0f);

        std::vector<float> peaks ((size_t) kNumFrames, 0.0f);
        float globalPeak = 0.0f;

        for (int f = 0; f < kNumFrames; ++f)
        {
            auto& c = cycles[(size_t) f];
            double mean = 0.0;
            for (float v : c) mean += v;
            mean /= (double) kFrameSize;
            float pk = 0.0f;
            for (auto& v : c)
            {
                v -= (float) mean;
                pk = std::max (pk, std::fabs (v));
            }
            peaks[(size_t) f] = pk;
            globalPeak = std::max (globalPeak, pk);
        }

        if (globalPeak < 1e-9f)
            globalPeak = 1.0f;
        const float floorPk = 0.05f * globalPeak;

        std::vector<cd> spec ((size_t) kFrameSize), tmp ((size_t) kFrameSize);

        for (int f = 0; f < kNumFrames; ++f)
        {
            const float pk = peaks[(size_t) f];
            // loud frames -> 0.9 peak, very quiet frames fade out proportionally
            const float scale = pk < 1e-9f ? 0.0f : 0.9f * std::min (1.0f, pk / floorPk) / pk;

            for (int i = 0; i < kFrameSize; ++i)
                spec[(size_t) i] = cd ((double) (cycles[(size_t) f][(size_t) i] * scale), 0.0);

            fftInPlace (spec, false);

            for (int m = 0; m < kNumMips; ++m)
            {
                const int H = harmonicsForMip (m);
                std::fill (tmp.begin(), tmp.end(), cd (0.0, 0.0));

                const int taperStart = (int) (0.8 * H);
                for (int k = 1; k <= H; ++k)
                {
                    double w = 1.0;
                    if (H > 8 && k > taperStart)
                        w = 0.5 * (1.0 + std::cos (kPi * (double) (k - taperStart) / (double) (H - taperStart + 1)));
                    tmp[(size_t) k] = spec[(size_t) k] * w;
                    tmp[(size_t) (kFrameSize - k)] = std::conj (tmp[(size_t) k]);
                }

                fftInPlace (tmp, true);

                float* dst = wt->data.data() + ((size_t) m * kNumFrames + (size_t) f) * kRowStride;
                for (int i = 0; i < kFrameSize; ++i)
                    dst[i] = (float) tmp[(size_t) i].real();
                dst[kFrameSize] = dst[0];
            }
        }
        return wt;
    }

    // ---------------------------------------------------------------------
    // Resynthesis: sample -> wavetable
    static std::shared_ptr<Wavetable> fromAudio (const std::vector<float>& x, double sampleRate, SliceMode mode)
    {
        const int len = (int) x.size();
        if (len < 64)
            return nullptr;

        float maxAbs = 0.0f;
        for (float v : x) maxAbs = std::max (maxAbs, std::fabs (v));
        if (maxAbs < 1e-6f)
            return nullptr; // silence

        auto sampleAt = [&] (double pos) -> float
        {
            if (pos <= 0.0) return x[0];
            if (pos >= (double) (len - 1)) return x[(size_t) (len - 1)];
            const int i = (int) pos;
            const float fr = (float) (pos - (double) i);
            return x[(size_t) i] + (x[(size_t) i + 1] - x[(size_t) i]) * fr;
        };

        std::vector<std::vector<float>> cycles ((size_t) kNumFrames, std::vector<float> ((size_t) kFrameSize, 0.0f));
        const double slice = (double) len / (double) kNumFrames;

        for (int f = 0; f < kNumFrames; ++f)
        {
            bool done = false;

            if (mode == SliceMode::PitchSync)
            {
                double period = 0.0, start = 0.0;
                if (detectCycle (x, sampleRate, (int) ((f + 0.5) * slice), period, start))
                {
                    for (int i = 0; i < kFrameSize; ++i)
                        cycles[(size_t) f][(size_t) i] = sampleAt (start + period * (double) i / (double) kFrameSize);
                    done = true;
                }
            }

            if (! done)
            {
                const double s0 = (double) f * slice;
                const double L = std::max (slice, 16.0);
                for (int i = 0; i < kFrameSize; ++i)
                    cycles[(size_t) f][(size_t) i] = sampleAt (s0 + L * (double) i / (double) kFrameSize);
            }
        }

        return fromCycles (std::move (cycles));
    }

    // ---------------------------------------------------------------------
    // Built-in tables so the synth makes sound before any sample is loaded.
    // kind 0: sine -> saw      kind 1: wide square -> narrow pulse
    static std::shared_ptr<Wavetable> makeDefault (int kind)
    {
        std::vector<std::vector<float>> cycles ((size_t) kNumFrames, std::vector<float> ((size_t) kFrameSize, 0.0f));

        for (int f = 0; f < kNumFrames; ++f)
        {
            const double t = (double) f / (double) (kNumFrames - 1);
            for (int h = 1; h <= 300; ++h)
            {
                double amp;
                if (kind == 0)
                    amp = (h == 1 ? (1.0 - t) : 0.0) + t / (double) h;
                else
                {
                    const double w = 0.5 - 0.45 * t;
                    amp = std::sin (kPi * (double) h * w) / (double) h;
                }

                if (std::fabs (amp) < 1e-9) continue;
                for (int i = 0; i < kFrameSize; ++i)
                    cycles[(size_t) f][(size_t) i] += (float) (amp * (kind == 0
                        ? std::sin (kTwoPi * (double) h * (double) i / (double) kFrameSize)
                        : std::cos (kTwoPi * (double) h * (double) i / (double) kFrameSize)));
            }
        }
        return fromCycles (std::move (cycles));
    }

private:
    std::vector<float> data;

    // Autocorrelation pitch detection around `center`. Returns the period (in samples)
    // and a start position aligned to an upward zero crossing.
    static bool detectCycle (const std::vector<float>& x, double sr, int center, double& period, double& start)
    {
        const int len = (int) x.size();
        const int minLag = std::max (16, (int) (sr / 2000.0));
        const int maxLag = std::min (2048, (int) (sr / 40.0));
        const int win = 2048;

        if (len < win + 2 * maxLag + 8)
            return false;

        const int cc = std::min (center, len - 2 * maxLag - 4);
        const int s = std::clamp (cc - win / 2, 0, len - win - maxLag - 1);

        double e0 = 0.0;
        for (int i = 0; i < win; ++i)
            e0 += (double) x[(size_t) (s + i)] * (double) x[(size_t) (s + i)];
        if (e0 < 1e-9)
            return false;

        double eLag = 0.0;
        for (int i = 0; i < win; ++i)
            eLag += (double) x[(size_t) (s + minLag + i)] * (double) x[(size_t) (s + minLag + i)];

        std::vector<double> r ((size_t) maxLag + 2, 0.0);
        for (int lag = minLag; lag <= maxLag; ++lag)
        {
            double dot = 0.0;
            const float* a = x.data() + s;
            const float* b = x.data() + s + lag;
            for (int i = 0; i < win; ++i)
                dot += (double) a[i] * (double) b[i];

            r[(size_t) lag] = dot / std::sqrt (e0 * eLag + 1e-12);

            if (lag < maxLag)
            {
                const double outV = x[(size_t) (s + lag)];
                const double inV = x[(size_t) (s + lag + win)];
                eLag = std::max (0.0, eLag - outV * outV + inV * inV);
            }
        }

        double best = 0.0;
        for (int lag = minLag; lag <= maxLag; ++lag)
            best = std::max (best, r[(size_t) lag]);
        if (best < 0.5)
            return false;

        int pick = -1;
        for (int lag = minLag + 1; lag < maxLag; ++lag)
        {
            if (r[(size_t) lag] >= 0.9 * best && r[(size_t) lag] >= r[(size_t) lag - 1] && r[(size_t) lag] >= r[(size_t) lag + 1])
            {
                pick = lag;
                break;
            }
        }
        if (pick < 0)
            return false;

        double p = (double) pick;
        const double ra = r[(size_t) pick - 1], rb = r[(size_t) pick], rc = r[(size_t) pick + 1];
        const double den = ra - 2.0 * rb + rc;
        if (std::fabs (den) > 1e-12)
            p += 0.5 * (ra - rc) / den;

        double st = (double) cc;
        const int searchEnd = cc + (int) p;
        for (int i = cc; i < searchEnd && i + 1 < len; ++i)
        {
            if (x[(size_t) i] <= 0.0f && x[(size_t) i + 1] > 0.0f)
            {
                st = (double) i + (double) (-x[(size_t) i]) / (double) (x[(size_t) i + 1] - x[(size_t) i]);
                break;
            }
        }

        if (st + p >= (double) (len - 1))
            return false;

        period = p;
        start = st;
        return true;
    }
};
} // namespace wr
