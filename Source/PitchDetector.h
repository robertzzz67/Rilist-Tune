#pragma once
// ============================================================================
//  PitchDetector.h  -  YIN monophonic pitch detector (no JUCE dependency)
//
//  * Runs on a decimated (~16 kHz) copy of the signal -> very cheap.
//  * Real-time safe: all memory is allocated in prepare().
//  * Parabolic interpolation on the CMND function -> ~1-2 cent accuracy.
// ============================================================================
#include <vector>
#include <cmath>
#include <algorithm>
#include <cstdint>

class PitchDetector
{
public:
    struct Result
    {
        float freq       = 0.f;   // Hz (0 when unvoiced)
        float confidence = 0.f;   // 0..1
        bool  voiced     = false;
    };

    void prepare (double sampleRate, float minHz = 70.f, float maxHz = 900.f)
    {
        sr      = sampleRate;
        decim   = std::max (1, (int) std::lround (sr / 16000.0));
        effSr   = sr / decim;
        tauMin  = std::max (2, (int) std::floor (effSr / maxHz));
        tauMax  = (int) std::ceil (effSr / minHz);
        W       = tauMax + 64;                         // integration window
        N       = W + tauMax + 2;                      // decimated samples needed
        hop     = std::max (64, (int) (sr / 375.0));   // ~2.7 ms analysis rate

        int need = N * decim + 16, size = 1;
        while (size < need * 2) size <<= 1;
        ring.assign ((size_t) size, 0.f);
        mask = size - 1;

        frame.assign ((size_t) N, 0.f);
        d.assign ((size_t) tauMax + 3, 0.f);
        cmnd.assign ((size_t) tauMax + 3, 0.f);
        writePos = 0; sinceHop = 0;
        last = {};
    }

    /** Push one sample. Returns true when a fresh analysis result is available. */
    bool pushSample (float x)
    {
        ring[(size_t) (writePos & mask)] = x;
        ++writePos;
        if (++sinceHop < hop) return false;
        sinceHop = 0;
        if (writePos < (int64_t) N * decim) return false;
        analyse();
        return true;
    }

    const Result& getResult() const { return last; }

private:
    void analyse()
    {
        // 1. decimate by averaging (crude but sufficient low-pass for f0 < 1 kHz)
        for (int i = 0; i < N; ++i)
        {
            const int64_t base = writePos - (int64_t) (N - i) * decim;
            float s = 0.f;
            for (int k = 0; k < decim; ++k) s += ring[(size_t) ((base + k) & mask)];
            frame[(size_t) i] = s / (float) decim;
        }

        // 2. silence gate
        float e = 0.f;
        for (int i = 0; i < W; ++i) e += frame[(size_t) i] * frame[(size_t) i];
        if (std::sqrt (e / (float) W) < 0.004f) { last = {}; return; }

        // 3. difference function + cumulative mean normalised difference
        const int tauTop = tauMax + 1;
        for (int tau = 1; tau <= tauTop; ++tau)
        {
            float sum = 0.f;
            const float* a = frame.data();
            const float* b = frame.data() + tau;
            for (int j = 0; j < W; ++j) { const float v = a[j] - b[j]; sum += v * v; }
            d[(size_t) tau] = sum;
        }
        cmnd[0] = 1.f;
        float running = 0.f;
        for (int tau = 1; tau <= tauTop; ++tau)
        {
            running += d[(size_t) tau];
            cmnd[(size_t) tau] = running > 1e-12f ? d[(size_t) tau] * (float) tau / running : 1.f;
        }

        // 4. absolute threshold -> first dip below threshold, descend to its minimum
        constexpr float threshold = 0.15f;
        int tauEst = -1;
        for (int tau = tauMin; tau <= tauMax; ++tau)
        {
            if (cmnd[(size_t) tau] < threshold)
            {
                while (tau + 1 <= tauMax && cmnd[(size_t) tau + 1] < cmnd[(size_t) tau]) ++tau;
                tauEst = tau;
                break;
            }
        }
        if (tauEst < 0)   // fallback: global minimum if reasonably periodic
        {
            int best = tauMin;
            for (int tau = tauMin; tau <= tauMax; ++tau)
                if (cmnd[(size_t) tau] < cmnd[(size_t) best]) best = tau;
            if (cmnd[(size_t) best] < 0.35f) tauEst = best;
        }
        if (tauEst < 0) { last = {}; return; }

        // 5. parabolic interpolation
        float shift = 0.f;
        {
            const float s0 = cmnd[(size_t) tauEst - 1], s1 = cmnd[(size_t) tauEst], s2 = cmnd[(size_t) tauEst + 1];
            const float den = s0 + s2 - 2.f * s1;
            if (std::fabs (den) > 1e-9f) shift = std::clamp (0.5f * (s0 - s2) / den, -1.f, 1.f);
        }
        last.freq       = (float) (effSr / ((double) tauEst + shift));
        last.confidence = 1.f - std::min (1.f, cmnd[(size_t) tauEst]);
        last.voiced     = true;
    }

    double sr = 48000, effSr = 16000;
    int decim = 3, tauMin = 2, tauMax = 200, W = 260, N = 500, hop = 128;
    int sinceHop = 0, mask = 0;
    int64_t writePos = 0;
    std::vector<float> ring, frame, d, cmnd;
    Result last;
};
