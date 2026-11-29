#pragma once
// ============================================================================
//  ScaleEngine.h  -  scale masks + nearest allowed note (no JUCE dependency)
//  Masks are 12-bit; bit n = pitch class n (0 = C ... 11 = B), absolute.
// ============================================================================
#include <cstdint>
#include <cmath>

namespace ScaleEngine
{
    enum Scale { Chromatic = 0, Major, Minor, HarmonicMinor, MelodicMinor, Pentatonic, Custom, NumScales };

    inline uint16_t relativeMask (int scale)
    {
        auto m = [] (std::initializer_list<int> steps) { uint16_t v = 0; for (int s : steps) v |= (uint16_t) (1 << s); return v; };
        switch (scale)
        {
            case Major:         return m ({ 0, 2, 4, 5, 7, 9, 11 });
            case Minor:         return m ({ 0, 2, 3, 5, 7, 8, 10 });
            case HarmonicMinor: return m ({ 0, 2, 3, 5, 7, 8, 11 });
            case MelodicMinor:  return m ({ 0, 2, 3, 5, 7, 9, 11 });
            case Pentatonic:    return m ({ 0, 2, 4, 7, 9 });
            default:            return 0x0FFF;
        }
    }

    inline uint16_t absoluteMask (int scale, int root, uint16_t customAbs)
    {
        if (scale == Custom) return customAbs;
        const uint16_t rel = relativeMask (scale);
        uint16_t m = 0;
        for (int i = 0; i < 12; ++i)
            if (rel & (1 << i)) m |= (uint16_t) (1 << ((i + root) % 12));
        return m;
    }

    /** Nearest allowed (integer) MIDI note to a fractional MIDI value, -1 if mask is empty. */
    inline int nearestAllowed (float midi, uint16_t mask)
    {
        if ((mask & 0x0FFF) == 0) return -1;
        const int base = (int) std::lround (midi);
        int best = -1; float bestD = 1e9f;
        for (int n = base - 7; n <= base + 7; ++n)
        {
            const int pc = ((n % 12) + 12) % 12;
            if (! (mask & (1 << pc))) continue;
            const float dd = std::fabs (midi - (float) n);
            if (dd < bestD) { bestD = dd; best = n; }
        }
        return best;
    }
}
