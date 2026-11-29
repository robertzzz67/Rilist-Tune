#pragma once
// ============================================================================
//  Retuner.h  -  pitch-correction brain (no JUCE dependency)
//  detected pitch  ->  target note (scale + stabilizer hysteresis)
//                  ->  smoothed correction in semitones (retune speed / sustain)
//
//  NEGATIVE SPEED (our interpretation - MetaTune's algorithm is proprietary):
//    speed < 0  =  zero smoothing  +  "transition kill": the note switch happens
//    EARLY (after only a fraction of the interval has been travelled), so the
//    natural glide between two notes is removed -> hard "trap/pop" tuning.
//    -100 ms = most aggressive (switch after ~15% of the way).
// ============================================================================
#include <cmath>
#include <algorithm>
#include "PitchDetector.h"
#include "ScaleEngine.h"

class Retuner
{
public:
    struct Params
    {
        uint16_t mask       = 0x0FFF;
        float    refHz      = 440.f;
        float    speedMs    = 20.f;    // -100 .. 400
        float    stabilizer = 0.f;     // 0..1
        float    sustain    = 0.f;     // 0..1
        float    amount     = 1.f;     // 0..1 correction depth
        float    minHz      = 0.f;     // ignore detections below this (low-latency mode)
    };

    void prepare (double sampleRate) { sr = sampleRate; reset(); }

    void reset()
    {
        voiced_ = false; hadPitch_ = false; curNote_ = -1;
        detMidi_ = 60.f; curSemi_ = 0.f; lastTarget_ = 0.f;
        sinceVoiced_ = 1 << 30; periodSamples_ = (float) (sr / 200.0);
    }

    /** Call whenever the detector delivers a new result. */
    void feed (const PitchDetector::Result& r, const Params& p)
    {
        if (r.voiced && r.freq > 20.f && r.freq >= p.minHz)
        {
            const float midi = 69.f + 12.f * std::log2 (r.freq / p.refHz);
            if (! hadPitch_ || ! voiced_ || std::fabs (midi - detMidi_) > 1.5f) detMidi_ = midi;
            else detMidi_ += (p.speedMs < 0.f ? 1.f : 0.6f) * (midi - detMidi_);   // light jitter smoothing

            periodSamples_ = (float) (sr / r.freq);
            hadPitch_ = true; voiced_ = true; sinceVoiced_ = 0;
            updateNote (detMidi_, p);
        }
        else voiced_ = false;
    }

    /** Per-sample: returns pitch ratio (output Hz / input Hz) to feed the shifter. */
    float tick (const Params& p)
    {
        float target;
        float tauMs = p.speedMs < 0.f ? 0.f : p.speedMs;

        if (voiced_)
        {
            target = (curNote_ >= 0) ? ((float) curNote_ - detMidi_) * p.amount : 0.f;
            lastTarget_ = target;
        }
        else
        {
            ++sinceVoiced_;
            // SUSTAIN: keep the last correction for up to 350 ms when the pitch tracker drops out
            const double hold = (double) p.sustain * 0.35 * sr;
            if ((double) sinceVoiced_ < hold) target = lastTarget_;
            else { target = 0.f; tauMs = 40.f; }          // relax back to neutral
        }

        const float coef = tauMs <= 0.05f ? 0.f : std::exp (-1000.f / (tauMs * (float) sr));
        curSemi_ = target + coef * (curSemi_ - target);
        return std::clamp (std::exp2 (curSemi_ / 12.f), 0.5f, 2.f);
    }

    // --- read-outs for DSP / UI -------------------------------------------------
    bool  voiced()        const { return voiced_; }
    float periodSamples() const { return periodSamples_; }
    float inMidi()        const { return detMidi_; }
    int   targetNote()    const { return curNote_; }
    float outMidi()       const { return detMidi_ + curSemi_; }
    float centsDeviation()const { return curNote_ >= 0 ? std::clamp ((detMidi_ - (float) curNote_) * 100.f, -50.f, 50.f) : 0.f; }

private:
    void updateNote (float midi, const Params& p)
    {
        const int cand = ScaleEngine::nearestAllowed (midi, p.mask);
        if (cand < 0) { curNote_ = -1; return; }
        if (curNote_ < 0 || ! (p.mask & (1 << (((curNote_ % 12) + 12) % 12)))) { curNote_ = cand; return; }
        if (cand == curNote_) return;

        // switch only after travelling fraction f of the gap towards the candidate
        const float snapBias = p.speedMs < 0.f ? 0.35f * std::min (1.f, -p.speedMs / 100.f) : 0.f;
        const float f = std::clamp (0.5f - snapBias + p.stabilizer * 0.4f, 0.1f, 0.9f);
        const float progress = (midi - (float) curNote_) / (float) (cand - curNote_);
        if (progress > f) curNote_ = cand;
    }

    double sr = 48000;
    bool voiced_ = false, hadPitch_ = false;
    int  curNote_ = -1;
    float detMidi_ = 60.f, curSemi_ = 0.f, lastTarget_ = 0.f, periodSamples_ = 240.f;
    long long sinceVoiced_ = 1 << 30;
};
