#pragma once
#include "PluginProcessor.h"

namespace neon
{
    inline const juce::Colour bg      { 0xff07070c };
    inline const juce::Colour panel   { 0xff101018 };
    inline const juce::Colour dim     { 0xff2a2a38 };
    inline const juce::Colour cyan    { 0xff35e8ff };
    inline const juce::Colour purple  { 0xff8a5cff };
    inline const juce::Colour magenta { 0xffff4fd8 };
    inline juce::Font font (float h, bool bold = false)
    { return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain)); }
}

//==============================================================================
class NeonLookAndFeel : public juce::LookAndFeel_V4
{
public:
    NeonLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
};

//==============================================================================
/** Orb with the user's face in the centre + cents meter underneath. */
class OrbComponent : public juce::Component
{
public:
    explicit OrbComponent (NeonTuneAudioProcessor& p);
    void paint (juce::Graphics&) override;
private:
    NeonTuneAudioProcessor& proc;
    juce::Image face;
};

/** Real-time pitch graph: input line, target note blocks, corrected curve. */
class PitchGraph : public juce::Component
{
public:
    explicit PitchGraph (NeonTuneAudioProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
private:
    NeonTuneAudioProcessor& proc;
    float centre = 60.f;
};

/** One-octave interactive piano roll with in/out heat maps. */
class PianoRoll : public juce::Component
{
public:
    explicit PianoRoll (NeonTuneAudioProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool showHeat = true, showDetected = true;
private:
    juce::Rectangle<float> keyRect (int pc) const;
    int hitTest (juce::Point<float>) const;
    NeonTuneAudioProcessor& proc;
};

/** Big "E custom" note read-out. */
class NoteBox : public juce::Component
{
public:
    explicit NoteBox (NeonTuneAudioProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
private:
    NeonTuneAudioProcessor& proc;
};

//==============================================================================
class NeonTuneAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit NeonTuneAudioProcessorEditor (NeonTuneAudioProcessor&);
    ~NeonTuneAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void addKnob (juce::Slider& s, const char* paramId, const juce::String& name, std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>& att);

    NeonTuneAudioProcessor& proc;
    NeonLookAndFeel laf;

    OrbComponent orb;  PitchGraph graph;  PianoRoll piano;  NoteBox noteBox;

    juce::ComboBox keyBox, scaleBox, presetBox;
    juce::Slider refSlider;
    juce::Slider speedKnob, sustainKnob, amountKnob, heatKnob, toneKnob, widthKnob, dblAmtKnob, mixKnob, outKnob;
    juce::Slider stabSlider;
    juce::TextButton stabNone { "None" }, stabShort { "Short" }, stabMid { "Mid" }, stabLong { "Long" };
    juce::ToggleButton lowLatencyBtn { "Low Latency" }, bypassBtn { "Global Bypass" },
                       heatMapBtn { "In/Out HeatMaps" }, detectedBtn { "Detected Notes" };
    juce::Label refLabel;

    struct KnobName { juce::Slider* s; juce::String name; };
    std::vector<KnobName> knobNames;
    juce::Rectangle<int> fxPanel;

    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<SA> speedA, sustainA, amountA, heatA, toneA, widthA, dblAmtA, mixA, outA, stabA, refA;
    std::unique_ptr<CA> keyA, scaleA;
    std::unique_ptr<BA> lowLatA, bypassA;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NeonTuneAudioProcessorEditor)
};
