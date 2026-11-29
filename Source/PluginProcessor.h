#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include "PitchDetector.h"
#include "PitchShifter.h"
#include "ScaleEngine.h"
#include "Retuner.h"
#include "VocalFX.h"

namespace ParamID
{
    inline const char* root = "root";           inline const char* scale = "scale";
    inline const char* refPitch = "refPitch";   inline const char* speed = "speed";
    inline const char* stabilizer = "stabilizer"; inline const char* sustain = "sustain";
    inline const char* amount = "amount";       inline const char* mix = "mix";
    inline const char* lowLatency = "lowLatency"; inline const char* bypass = "bypass";
    inline const char* heat = "heat";           inline const char* heatTone = "heatTone";
    inline const char* dblWidth = "dblWidth";   inline const char* dblAmount = "dblAmount";
    inline const char* outGain = "outGain";
    inline juce::String note (int i) { return "note" + juce::String (i); }   // note0..note11 (custom scale)
}

/** Lock-free audio -> GUI data (written by audio thread only, read by GUI). */
struct Telemetry
{
    static constexpr int N = 300;                       // history points (10 ms each = 3 s)
    std::array<std::atomic<float>, N> inHist, tgtHist, outHist;   // MIDI values, 0 = none
    std::atomic<int>   writeIdx { 0 };
    std::atomic<float> cents { 0.f }, level { 0.f };
    std::atomic<bool>  voiced { false };
    std::atomic<int>   targetPc { -1 }, inputPc { -1 };
    std::array<std::atomic<float>, 12> inHeat, outHeat;

    Telemetry()
    {
        for (auto& a : inHist)  a.store (0.f);
        for (auto& a : tgtHist) a.store (0.f);
        for (auto& a : outHist) a.store (0.f);
        for (auto& a : inHeat)  a.store (0.f);
        for (auto& a : outHeat) a.store (0.f);
    }
};

class NeonTuneAudioProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    NeonTuneAudioProcessor();
    ~NeonTuneAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "NeonTune"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // --- GUI helpers (message thread) ---
    uint16_t getActiveMask() const;                  // absolute 12-bit mask currently in use
    void     setCustomMask (uint16_t mask);          // switches to "Custom" and sets the 12 notes

    juce::AudioProcessorValueTreeState apvts;
    Telemetry telemetry;

    static const juce::StringArray& noteNames();
    static const juce::StringArray& scaleNames();

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void applyLatencyMode (bool low, bool fromAudioThread);
    void handleAsyncUpdate() override { setLatencySamples (pendingLatency.load()); }
    void setParam (const juce::String& id, float realValue);

    // DSP
    PitchDetector detector;
    PsolaShifter  shifter;
    Retuner       retuner;
    Heat          heat;
    Doubler       doubler;
    juce::SmoothedValue<float> mixSm, gainSm;

    double sr = 48000.0;
    bool   lastLowLatency = false;
    int    telemetryCounter = 0, telemetryInterval = 480;
    float  envLevel = 0.f;
    int    currentProgram = 0;
    std::atomic<int> pendingLatency { 0 };

    // cached raw parameter pointers (atomic floats) -> lock-free reads on the audio thread
    std::atomic<float> *pRoot, *pScale, *pRef, *pSpeed, *pStab, *pSustain, *pAmount, *pMix, *pLowLat,
                       *pBypass, *pHeat, *pTone, *pDblW, *pDblA, *pOut;
    std::array<std::atomic<float>*, 12> pNote;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NeonTuneAudioProcessor)
};
