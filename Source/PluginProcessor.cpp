#include "PluginProcessor.h"
#include "PluginEditor.h"

using juce::ParameterID;

const juce::StringArray& NeonTuneAudioProcessor::noteNames()
{ static const juce::StringArray n { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return n; }

const juce::StringArray& NeonTuneAudioProcessor::scaleNames()
{ static const juce::StringArray n { "Chromatic", "Major", "Minor", "Harmonic Minor", "Melodic Minor", "Pentatonic", "Custom" }; return n; }

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout NeonTuneAudioProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto pid = [] (const String& id) { return ParameterID { id, 1 }; };
    auto pct = [] (float def) { return std::make_pair (NormalisableRange<float> (0.f, 100.f, 0.1f), def); };

    p.push_back (std::make_unique<AudioParameterChoice> (pid (ParamID::root), "Key", noteNames(), 0));
    p.push_back (std::make_unique<AudioParameterChoice> (pid (ParamID::scale), "Scale", scaleNames(), 0));
    p.push_back (std::make_unique<AudioParameterFloat> (pid (ParamID::refPitch), "Reference Pitch",
                    NormalisableRange<float> (415.f, 465.f, 0.1f), 440.f, AudioParameterFloatAttributes().withLabel ("Hz")));

    NormalisableRange<float> speedRange (-100.f, 400.f, 0.1f);      // negative = "Negative Speed" mode
    speedRange.setSkewForCentre (40.f);
    p.push_back (std::make_unique<AudioParameterFloat> (pid (ParamID::speed), "Speed", speedRange, 25.f,
                    AudioParameterFloatAttributes().withLabel ("ms")));

    auto addPct = [&] (const char* id, const char* name, float def)
    {
        p.push_back (std::make_unique<AudioParameterFloat> (pid (id), name, pct (def).first, def,
                        AudioParameterFloatAttributes().withLabel ("%")));
    };
    addPct (ParamID::stabilizer, "Note Stabilizer", 25.f);
    addPct (ParamID::sustain,    "Sustain", 0.f);
    addPct (ParamID::amount,     "Amount", 100.f);
    addPct (ParamID::mix,        "Mix", 100.f);
    addPct (ParamID::heat,       "Heat Drive", 0.f);
    p.push_back (std::make_unique<AudioParameterFloat> (pid (ParamID::heatTone), "Heat Tone",
                    NormalisableRange<float> (-100.f, 100.f, 0.1f), 0.f, AudioParameterFloatAttributes().withLabel ("%")));
    addPct (ParamID::dblWidth,   "Doubler Width", 50.f);
    addPct (ParamID::dblAmount,  "Doubler Amount", 0.f);
    p.push_back (std::make_unique<AudioParameterFloat> (pid (ParamID::outGain), "Output Gain",
                    NormalisableRange<float> (-24.f, 12.f, 0.1f), 0.f, AudioParameterFloatAttributes().withLabel ("dB")));
    p.push_back (std::make_unique<AudioParameterBool> (pid (ParamID::lowLatency), "Low Latency", false));
    p.push_back (std::make_unique<AudioParameterBool> (pid (ParamID::bypass), "Global Bypass", false));

    // 12 custom-scale keys, default = C major
    const uint16_t cMajor = ScaleEngine::absoluteMask (ScaleEngine::Major, 0, 0);
    for (int i = 0; i < 12; ++i)
        p.push_back (std::make_unique<AudioParameterBool> (pid (ParamID::note (i)), "Note " + noteNames()[i], (cMajor >> i) & 1));

    return { p.begin(), p.end() };
}

//==============================================================================
NeonTuneAudioProcessor::NeonTuneAudioProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    auto raw = [this] (const juce::String& id) { return apvts.getRawParameterValue (id); };
    pRoot = raw (ParamID::root);  pScale = raw (ParamID::scale);  pRef = raw (ParamID::refPitch);
    pSpeed = raw (ParamID::speed); pStab = raw (ParamID::stabilizer); pSustain = raw (ParamID::sustain);
    pAmount = raw (ParamID::amount); pMix = raw (ParamID::mix); pLowLat = raw (ParamID::lowLatency);
    pBypass = raw (ParamID::bypass); pHeat = raw (ParamID::heat); pTone = raw (ParamID::heatTone);
    pDblW = raw (ParamID::dblWidth); pDblA = raw (ParamID::dblAmount); pOut = raw (ParamID::outGain);
    for (int i = 0; i < 12; ++i) pNote[(size_t) i] = raw (ParamID::note (i));
}

bool NeonTuneAudioProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto o = l.getMainOutputChannelSet();
    if (o != juce::AudioChannelSet::mono() && o != juce::AudioChannelSet::stereo()) return false;
    return o == l.getMainInputChannelSet();
}

void NeonTuneAudioProcessor::applyLatencyMode (bool low, bool fromAudioThread)
{
    // low latency: lowest supported voice ~140 Hz (shorter grains) instead of ~85 Hz
    const int maxPeriod = (int) std::ceil (sr / (low ? 140.0 : 85.0));
    shifter.setLatencyPeriod (maxPeriod);
    lastLowLatency = low;
    pendingLatency.store (shifter.getLatency());
    if (fromAudioThread) triggerAsyncUpdate(); else setLatencySamples (shifter.getLatency());
}

void NeonTuneAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    detector.prepare (sr, 70.f, 900.f);
    shifter.prepare (sr, (int) std::ceil (sr / 70.0));      // allocate for the lowest voice
    applyLatencyMode (*pLowLat > 0.5f, false);
    retuner.prepare (sr);
    heat.prepare (sr);
    doubler.prepare (sr);
    mixSm.reset (sr, 0.02);  mixSm.setCurrentAndTargetValue (*pMix * 0.01f);
    gainSm.reset (sr, 0.02); gainSm.setCurrentAndTargetValue (juce::Decibels::decibelsToGain ((float) *pOut));
    telemetryInterval = (int) (sr / 100.0);
    telemetryCounter = 0; envLevel = 0.f;
}

//==============================================================================
void NeonTuneAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = buffer.getNumChannels(), ns = buffer.getNumSamples();
    for (int c = getTotalNumInputChannels(); c < numCh; ++c) buffer.clear (c, 0, ns);
    if (numCh == 0) return;

    // ---- read parameters (lock-free) ----
    const bool lowLat = *pLowLat > 0.5f;
    if (lowLat != lastLowLatency) applyLatencyMode (lowLat, true);

    uint16_t custom = 0;
    for (int i = 0; i < 12; ++i) if (*pNote[(size_t) i] > 0.5f) custom |= (uint16_t) (1 << i);

    Retuner::Params rp;
    rp.mask       = ScaleEngine::absoluteMask ((int) *pScale, (int) *pRoot, custom);
    rp.refHz      = *pRef;
    rp.speedMs    = *pSpeed;
    rp.stabilizer = *pStab * 0.01f;
    rp.sustain    = *pSustain * 0.01f;
    rp.amount     = *pAmount * 0.01f;
    rp.minHz      = lowLat ? 140.f : 0.f;

    const bool bypass = *pBypass > 0.5f;
    mixSm.setTargetValue (*pMix * 0.01f);
    gainSm.setTargetValue (juce::Decibels::decibelsToGain ((float) *pOut));
    heat.setParams (*pHeat * 0.01f, *pTone * 0.01f);
    doubler.setParams (*pDblW * 0.01f, *pDblA * 0.01f);

    float* L = buffer.getWritePointer (0);
    float* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;

    for (int i = 0; i < ns; ++i)
    {
        const float inL = L[i], inR = R ? R[i] : inL;
        const float mono = 0.5f * (inL + inR);              // vocals are processed as mono

        if (detector.pushSample (mono)) retuner.feed (detector.getResult(), rp);
        const float ratio = retuner.tick (rp);

        float dry = 0.f;
        const float wet = shifter.process (mono, retuner.periodSamples(), ratio, dry);

        const float m = mixSm.getNextValue();
        float sig = bypass ? dry : dry + m * (wet - dry);
        if (! bypass) sig = heat.process (sig);

        float oL, oR;
        doubler.process (sig, oL, oR);
        const float g = gainSm.getNextValue();
        L[i] = oL * g;
        if (R) R[i] = oR * g;

        // ---- telemetry for the GUI (10 ms rate) ----
        envLevel = juce::jmax (std::abs (mono), envLevel * 0.9997f);
        if (++telemetryCounter >= telemetryInterval)
        {
            telemetryCounter = 0;
            const bool v = retuner.voiced();
            const int  w = telemetry.writeIdx.load (std::memory_order_relaxed);
            telemetry.inHist[(size_t) w].store  (v ? retuner.inMidi() : 0.f, std::memory_order_relaxed);
            telemetry.tgtHist[(size_t) w].store (v && retuner.targetNote() >= 0 ? (float) retuner.targetNote() : 0.f, std::memory_order_relaxed);
            telemetry.outHist[(size_t) w].store (v ? retuner.outMidi() : 0.f, std::memory_order_relaxed);
            telemetry.writeIdx.store ((w + 1) % Telemetry::N, std::memory_order_release);
            telemetry.voiced.store (v);
            telemetry.cents.store (retuner.centsDeviation());
            telemetry.level.store (envLevel);

            for (int k = 0; k < 12; ++k)
            {
                telemetry.inHeat[(size_t) k].store  (telemetry.inHeat[(size_t) k].load()  * 0.97f);
                telemetry.outHeat[(size_t) k].store (telemetry.outHeat[(size_t) k].load() * 0.97f);
            }
            int inPc = -1, tgPc = -1;
            if (v)
            {
                inPc = ((int) std::lround (retuner.inMidi()) % 12 + 12) % 12;
                tgPc = retuner.targetNote() >= 0 ? (retuner.targetNote() % 12 + 12) % 12 : -1;
                telemetry.inHeat[(size_t) inPc].store (juce::jmin (1.f, telemetry.inHeat[(size_t) inPc].load() + 0.08f));
                if (tgPc >= 0) telemetry.outHeat[(size_t) tgPc].store (juce::jmin (1.f, telemetry.outHeat[(size_t) tgPc].load() + 0.08f));
            }
            telemetry.inputPc.store (inPc);
            telemetry.targetPc.store (tgPc);
        }
    }
}

//==============================================================================
uint16_t NeonTuneAudioProcessor::getActiveMask() const
{
    uint16_t custom = 0;
    for (int i = 0; i < 12; ++i) if (*pNote[(size_t) i] > 0.5f) custom |= (uint16_t) (1 << i);
    return ScaleEngine::absoluteMask ((int) *pScale, (int) *pRoot, custom);
}

void NeonTuneAudioProcessor::setParam (const juce::String& id, float realValue)
{
    if (auto* prm = apvts.getParameter (id))
        prm->setValueNotifyingHost (prm->convertTo0to1 (realValue));
}

void NeonTuneAudioProcessor::setCustomMask (uint16_t mask)
{
    for (int i = 0; i < 12; ++i) setParam (ParamID::note (i), (mask >> i) & 1 ? 1.f : 0.f);
    setParam (ParamID::scale, (float) ScaleEngine::Custom);
}

//==============================================================================
// Factory presets
namespace
{
    struct PresetDef { const char* name; std::vector<std::pair<const char*, float>> values; };
    const std::vector<PresetDef>& presets()
    {
        static const std::vector<PresetDef> p {
            { "Natural Vocal",        { { "speed", 80.f },  { "stabilizer", 40.f }, { "sustain", 20.f } } },
            { "Pop Tight",            { { "speed", 12.f },  { "stabilizer", 30.f } } },
            { "Trap Hard (Negative)", { { "speed", -60.f }, { "stabilizer", 0.f },  { "heat", 25.f }, { "dblAmount", 25.f } } },
            { "Robot (Max Negative)", { { "speed", -100.f }, { "stabilizer", 0.f }, { "heat", 40.f }, { "heatTone", 30.f } } },
            { "Wide Doubled Lead",    { { "speed", 20.f },  { "dblAmount", 55.f }, { "dblWidth", 80.f }, { "heat", 15.f } } },
        };
        return p;
    }
}

int NeonTuneAudioProcessor::getNumPrograms() { return (int) presets().size(); }
const juce::String NeonTuneAudioProcessor::getProgramName (int i)
{ return juce::isPositiveAndBelow (i, getNumPrograms()) ? presets()[(size_t) i].name : juce::String(); }

void NeonTuneAudioProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPrograms())) return;
    currentProgram = index;
    // reset the "sound" parameters first, then apply the preset (key/scale/notes are left alone)
    for (auto [id, v] : std::initializer_list<std::pair<const char*, float>> {
             { "speed", 25.f }, { "stabilizer", 25.f }, { "sustain", 0.f }, { "amount", 100.f }, { "mix", 100.f },
             { "heat", 0.f }, { "heatTone", 0.f }, { "dblWidth", 50.f }, { "dblAmount", 0.f }, { "outGain", 0.f } })
        setParam (id, v);
    for (auto& kv : presets()[(size_t) index].values) setParam (kv.first, kv.second);
}

//==============================================================================
void NeonTuneAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void NeonTuneAudioProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* NeonTuneAudioProcessor::createEditor() { return new NeonTuneAudioProcessorEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new NeonTuneAudioProcessor(); }
