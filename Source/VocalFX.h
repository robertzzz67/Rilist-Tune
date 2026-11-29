#pragma once
// ============================================================================
//  VocalFX.h  -  Heat (saturation + tone tilt) and Doubler (mono-safe widener)
//  (no JUCE dependency)
// ============================================================================
#include <vector>
#include <cmath>
#include <algorithm>

// ---------------------------------------------------------------------------
//  HEAT : asymmetric tanh "tube-ish" saturator + DC blocker + tilt EQ
// ---------------------------------------------------------------------------
class Heat
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        tiltCoef = 1.f - std::exp (-2.f * 3.14159265f * 800.f / (float) sr);
        dcCoef   = 1.f - std::exp (-2.f * 3.14159265f * 20.f  / (float) sr);
        lp = dc = 0.f;
    }

    /** drive01: 0..1, tone: -1..+1 (dark .. bright) */
    void setParams (float drive01, float tone)
    {
        drive = std::clamp (drive01, 0.f, 1.f);
        pre   = 1.f + drive * 11.f;                 // up to ~ +21 dB
        bias  = 0.15f * drive;                      // even harmonics
        comp  = 1.f / std::sqrt (pre);
        gHi   = std::pow (10.f, (6.f * tone) / 20.f);
        gLo   = std::pow (10.f, (-6.f * tone) / 20.f);
    }

    float process (float x)
    {
        float y = x;
        if (drive > 0.001f)
        {
            y = std::tanh (pre * x + bias) - std::tanh (bias);
            y *= comp;
            dc += dcCoef * (y - dc);                // DC blocker
            y -= dc;
        }
        lp += tiltCoef * (y - lp);                  // tilt EQ around 800 Hz
        return lp * gLo + (y - lp) * gHi;
    }

private:
    double sr = 48000;
    float drive = 0, pre = 1, bias = 0, comp = 1, gHi = 1, gLo = 1, tiltCoef = 0.1f, dcCoef = 0.001f, lp = 0, dc = 0;
};

// ---------------------------------------------------------------------------
//  DOUBLER : two LFO-modulated micro-delays (Haas range, 14 ms / 22 ms) whose
//  difference is added as pure SIDE signal (L +s, R -s) -> mono sum == input.
// ---------------------------------------------------------------------------
class Doubler
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        size = 1; while (size < (int) (0.06 * sr) + 8) size <<= 1;
        buf.assign ((size_t) size, 0.f); mask = size - 1; w = 0;
        pA = 0.f; pB = 1.7f;
        incA = 2.f * 3.14159265f * 0.31f / (float) sr;
        incB = 2.f * 3.14159265f * 0.23f / (float) sr;
    }

    void setParams (float width01, float amount01)
    {
        gain = std::clamp (amount01, 0.f, 1.f) * (0.3f + 0.7f * std::clamp (width01, 0.f, 1.f));
        active = amount01 > 0.001f;
    }

    void process (float x, float& outL, float& outR)
    {
        buf[(size_t) (w & mask)] = x;
        if (! active) { outL = outR = x; ++w; return; }

        const float dA = (0.014f + 0.0012f * std::sin (pA)) * (float) sr;
        const float dB = (0.022f + 0.0015f * std::sin (pB)) * (float) sr;
        pA += incA; pB += incB;
        if (pA > 6.2831853f) pA -= 6.2831853f;
        if (pB > 6.2831853f) pB -= 6.2831853f;

        const float side = 0.5f * (read (dA) - read (dB)) * gain;
        outL = x + side;
        outR = x - side;
        ++w;
    }

private:
    float read (float delay) const
    {
        const float rp = (float) w - delay;
        const int   i0 = (int) std::floor (rp);
        const float fr = rp - (float) i0;
        return buf[(size_t) (i0 & mask)] * (1.f - fr) + buf[(size_t) ((i0 + 1) & mask)] * fr;
    }

    double sr = 48000;
    std::vector<float> buf;
    int size = 0, mask = 0, w = 0;
    float pA = 0, pB = 0, incA = 0, incB = 0, gain = 0;
    bool active = false;
};
