#pragma once
// ============================================================================
//  PitchShifter.h  -  Real-time pitch-synchronous OLA shifter ("PSOLA-style")
//                     (no JUCE dependency)
//
//  How it works
//  ------------
//  Grains of 2 input periods (Hann window) are cut from the input at centres
//  that are always an INTEGER number of periods apart (-> phase coherent), and
//  overlap-added at a spacing of Tout = Tin / ratio.  Grains are never
//  resampled, so the spectral envelope (formants) stays where it is:
//  no "chipmunk" effect for moderate shifts (+-6 semitones or so).
//  At ratio == 1 the process is a perfect reconstruction (pure delay).
//
//  Latency = 2 * maxPeriod samples (reported to the host).
// ============================================================================
#include <vector>
#include <cmath>
#include <cstdint>
#include <algorithm>

class PsolaShifter
{
public:
    void prepare (double /*sampleRate*/, int maxAllowedPeriod)
    {
        allocPeriod = maxAllowedPeriod;
        int s = 8192; while (s < allocPeriod * 8) s <<= 1;
        in.assign ((size_t) s, 0.f);
        out.assign ((size_t) s, 0.f);
        size = s; mask = s - 1;
        setLatencyPeriod (maxAllowedPeriod);
    }

    /** Real-time safe (no allocation). */
    void setLatencyPeriod (int maxPeriodSamples)
    {
        maxPeriod = std::clamp (maxPeriodSamples, 32, allocPeriod);
        latency   = 2 * maxPeriod;
        reset();
    }

    int getLatency() const { return latency; }
    int getMaxPeriod() const { return maxPeriod; }

    void reset()
    {
        std::fill (in.begin(), in.end(), 0.f);
        std::fill (out.begin(), out.end(), 0.f);
        n = 0; started = false; haveCenter = false;
    }

    /** One sample in -> one (delayed) shifted sample out.
        period : current input period in samples,  ratio : output/input frequency
        dryDelayed : the unprocessed input, delayed by the same latency. */
    float process (float x, float periodSamples, float ratio, float& dryDelayed)
    {
        in[(size_t) (n & mask)] = x;

        const int    Tin  = std::clamp ((int) std::lround (periodSamples), 24, maxPeriod);
        const double Tout = (double) Tin / (double) std::clamp (ratio, 0.5f, 2.f);
        const int64_t readIdx = n - latency;

        if (! started) { nextMark = (double) (readIdx + Tin); started = true; }
        if (nextMark < (double) (readIdx - 4 * Tin)) { nextMark = (double) (readIdx + Tin); haveCenter = false; }

        for (int guard = 0; guard < 4 && nextMark - Tin <= (double) readIdx; ++guard)
        {
            // choose analysis centre: previous centre + k * Tin (phase coherent)
            int64_t c;
            if (! haveCenter) c = (int64_t) std::llround (nextMark);
            else
            {
                int k = (int) std::floor ((nextMark - (double) lastCenter) / (double) Tin + 0.5);
                if (k < 0) k = 0;
                c = lastCenter + (int64_t) k * Tin;
            }
            while (c + Tin > n - 1) c -= Tin;          // never read the future
            lastCenter = c; haveCenter = true;

            const float norm = (float) (Tout / (double) Tin);   // keeps overall level constant
            const int64_t pos = (int64_t) std::llround (nextMark);
            const float invT = 3.14159265358979f / (float) Tin;
            for (int j = -Tin; j < Tin; ++j)
            {
                const float w = 0.5f + 0.5f * std::cos (invT * (float) j);
                out[(size_t) ((pos + j) & mask)] += in[(size_t) ((c + j) & mask)] * w * norm;
            }
            nextMark += Tout;
        }

        const size_t r = (size_t) (readIdx & mask);
        const float wet = out[r];
        out[r] = 0.f;
        dryDelayed = in[r];
        ++n;
        return wet;
    }

private:
    std::vector<float> in, out;
    int size = 0, mask = 0, allocPeriod = 1024, maxPeriod = 1024, latency = 2048;
    int64_t n = 0, lastCenter = 0;
    double nextMark = 0;
    bool started = false, haveCenter = false;
};
