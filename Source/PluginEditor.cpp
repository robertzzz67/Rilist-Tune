#include "PluginEditor.h"
#include "BinaryData.h"

using namespace neon;
using juce::Colour; using juce::Graphics; using juce::Rectangle;

//==============================================================================
NeonLookAndFeel::NeonLookAndFeel()
{
    setColour (juce::ComboBox::backgroundColourId, Colour (0xff17171f));
    setColour (juce::ComboBox::outlineColourId, dim);
    setColour (juce::ComboBox::textColourId, juce::Colours::white);
    setColour (juce::ComboBox::arrowColourId, cyan);
    setColour (juce::PopupMenu::backgroundColourId, Colour (0xff14141c));
    setColour (juce::PopupMenu::highlightedBackgroundColourId, purple);
    setColour (juce::TextButton::buttonColourId, Colour (0xff17171f));
    setColour (juce::TextButton::buttonOnColourId, purple);
    setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
    setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    setColour (juce::ToggleButton::textColourId, juce::Colours::lightgrey);
    setColour (juce::ToggleButton::tickColourId, cyan);
    setColour (juce::Slider::trackColourId, purple);
    setColour (juce::Slider::backgroundColourId, Colour (0xff17171f));
    setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
}

void NeonLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                        float startAngle, float endAngle, juce::Slider& s)
{
    auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.f);
    const float r = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float lw = juce::jmax (3.f, r * 0.13f), ar = r - lw * 0.5f;

    g.setColour (Colour (0xff0b0b11));
    g.fillEllipse (c.x - r, c.y - r, r * 2.f, r * 2.f);

    juce::Path track;
    track.addCentredArc (c.x, c.y, ar, ar, 0.f, startAngle, endAngle, true);
    g.setColour (Colour (0xff262633));
    g.strokePath (track, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::butt));

    const float ang = startAngle + pos * (endAngle - startAngle);
    juce::Path val;
    val.addCentredArc (c.x, c.y, ar, ar, 0.f, startAngle, ang, true);
    g.setGradientFill (juce::ColourGradient (cyan, c.x - r, c.y, magenta, c.x + r, c.y, false));
    g.strokePath (val, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::butt));

    // pointer dot
    const float pr = ar - lw * 1.6f;
    g.setColour (juce::Colours::white);
    g.fillEllipse (c.x + std::sin (ang) * pr - 2.5f, c.y - std::cos (ang) * pr - 2.5f, 5.f, 5.f);

    g.setColour (juce::Colours::white);
    g.setFont (font (r * 0.38f, true));
    g.drawText (s.getTextFromValue (s.getValue()), Rectangle<float> (c.x - r * 0.7f, c.y - r * 0.2f, r * 1.4f, r * 0.4f),
                juce::Justification::centred);
}

//==============================================================================
OrbComponent::OrbComponent (NeonTuneAudioProcessor& p) : proc (p)
{
    face = juce::ImageCache::getFromMemory (BinaryData::face_png, BinaryData::face_pngSize);
}

void OrbComponent::paint (Graphics& g)
{
    auto& t = proc.telemetry;
    auto area = getLocalBounds().toFloat();
    auto meter = area.removeFromBottom (38.f).reduced (14.f, 6.f);
    auto orbArea = area.reduced (6.f);

    const float level = juce::jlimit (0.f, 1.f, t.level.load() * 3.f);
    const bool voiced = t.voiced.load();
    const float cents = t.cents.load();
    const double time = juce::Time::getMillisecondCounterHiRes() * 0.001;

    const float R = juce::jmin (orbArea.getWidth(), orbArea.getHeight()) * 0.5f;
    const auto c = orbArea.getCentre();

    // outer sphere
    g.setGradientFill (juce::ColourGradient (Colour (0xff050508), c.x, c.y, Colour (0xff30303a), c.x, c.y - R, true));
    g.fillEllipse (c.x - R, c.y - R, R * 2.f, R * 2.f);

    // sparkly rim
    juce::Random rng (1234);
    for (int i = 0; i < 260; ++i)
    {
        const float a = rng.nextFloat() * 6.2832f + (float) time * 0.04f * (float) ((i % 3) - 1);
        const float rr = R * (0.80f + 0.20f * rng.nextFloat()) * (1.f + 0.015f * level);
        g.setColour (juce::Colours::white.withAlpha (0.12f + 0.5f * rng.nextFloat() * (0.4f + 0.6f * level)));
        g.fillEllipse (c.x + std::cos (a) * rr, c.y + std::sin (a) * rr, 1.6f, 1.6f);
    }

    // purple ring (glow = 3 strokes)
    const float ringR = R * 0.64f * (1.f + 0.03f * level);
    for (int k = 3; k >= 1; --k)
    {
        g.setColour (purple.withAlpha (0.10f * (float) (4 - k) + (voiced ? 0.15f : 0.f)));
        g.drawEllipse (c.x - ringR, c.y - ringR, ringR * 2.f, ringR * 2.f, 3.f + 3.f * (float) k);
    }
    g.setColour (purple);
    g.drawEllipse (c.x - ringR, c.y - ringR, ringR * 2.f, ringR * 2.f, 3.f);

    // rotating arcs (only while a voice is detected)
    if (voiced)
    {
        const float a0 = (float) time * 1.4f;
        juce::Path arc;
        arc.addCentredArc (c.x, c.y, ringR, ringR, 0.f, a0, a0 + 2.0f, true);
        g.setGradientFill (juce::ColourGradient (cyan, c.x - ringR, c.y, magenta, c.x + ringR, c.y, false));
        g.strokePath (arc, juce::PathStrokeType (4.f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // inner sphere: colour follows tuning error (blue = flat, magenta = sharp)
    const float innerR = R * 0.46f;
    const float hue = juce::jmap (cents, -50.f, 50.f, 0.52f, 0.88f);
    g.setGradientFill (juce::ColourGradient (Colour::fromHSV (hue, 0.65f, 1.f, 0.85f), c.x, c.y,
                                             Colour (0xff140a2a), c.x, c.y + innerR, true));
    g.fillEllipse (c.x - innerR, c.y - innerR, innerR * 2.f, innerR * 2.f);

    // the face drawing
    if (face.isValid())
    {
        const float fs = innerR * 1.55f;
        g.setOpacity (voiced ? 1.f : 0.75f);
        g.drawImageWithin (face, (int) (c.x - fs * 0.5f), (int) (c.y - fs * 0.5f), (int) fs, (int) fs,
                           juce::RectanglePlacement::centred);
    }

    // cents meter  (-50 .. +50)
    g.setColour (Colour (0xff1a1a24));
    g.fillRoundedRectangle (meter, 4.f);
    for (int i = -50; i <= 50; i += 10)
    {
        const float x = meter.getX() + (float) (i + 50) / 100.f * meter.getWidth();
        g.setColour (i == 0 ? juce::Colours::white.withAlpha (0.7f) : juce::Colours::white.withAlpha (0.2f));
        g.drawLine (x, meter.getY() + 3.f, x, meter.getBottom() - 3.f, i == 0 ? 2.f : 1.f);
    }
    const float nx = meter.getX() + (cents + 50.f) / 100.f * meter.getWidth();
    g.setColour (voiced ? (std::abs (cents) < 8.f ? Colour (0xff4dffb0) : cyan) : juce::Colours::grey);
    g.fillRoundedRectangle (nx - 3.f, meter.getY() + 1.f, 6.f, meter.getHeight() - 2.f, 2.f);
    g.setColour (juce::Colours::white.withAlpha (0.8f));
    g.setFont (font (11.f));
    g.drawText ("CENTS", meter.toNearestInt().withTrimmedLeft (4), juce::Justification::centredLeft);
    g.drawText (voiced ? juce::String (cents, 0) : "--", meter.toNearestInt().withTrimmedRight (4), juce::Justification::centredRight);
}

//==============================================================================
void PitchGraph::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (2.f);
    g.setColour (panel);
    g.fillRoundedRectangle (b, 8.f);

    auto& t = proc.telemetry;
    constexpr int N = Telemetry::N;
    std::array<float, N> in, tg, out;
    const int w = t.writeIdx.load (std::memory_order_acquire);
    float sum = 0.f; int cnt = 0;
    for (int i = 0; i < N; ++i)                       // oldest -> newest
    {
        const size_t idx = (size_t) ((w + i) % N);
        in[(size_t) i] = t.inHist[idx].load (std::memory_order_relaxed);
        tg[(size_t) i] = t.tgtHist[idx].load (std::memory_order_relaxed);
        out[(size_t) i] = t.outHist[idx].load (std::memory_order_relaxed);
        if (tg[(size_t) i] > 0.f) { sum += tg[(size_t) i]; ++cnt; }
    }
    if (cnt > 0) centre += 0.08f * (sum / (float) cnt - centre);

    const float lo = centre - 8.5f, hi = centre + 8.5f;
    auto yFor = [&] (float m) { return b.getBottom() - (m - lo) / (hi - lo) * b.getHeight(); };
    auto xFor = [&] (int i) { return b.getX() + (float) i / (float) (N - 1) * b.getWidth(); };

    // semitone rows (allowed notes shaded purple)
    const uint16_t mask = proc.getActiveMask();
    g.setFont (font (10.f));
    for (int n = (int) std::floor (lo) - 1; n <= (int) std::ceil (hi) + 1; ++n)
    {
        const int pc = ((n % 12) + 12) % 12;
        const float y0 = yFor ((float) n + 0.5f), y1 = yFor ((float) n - 0.5f);
        if (y1 < b.getY() || y0 > b.getBottom()) continue;
        if (mask & (1 << pc)) { g.setColour (purple.withAlpha (0.13f)); g.fillRect (b.getX(), juce::jmax (y0, b.getY()), b.getWidth(), juce::jmin (y1, b.getBottom()) - juce::jmax (y0, b.getY())); }
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawHorizontalLine ((int) y1, b.getX(), b.getRight());
        g.setColour (juce::Colours::white.withAlpha ((mask & (1 << pc)) ? 0.55f : 0.2f));
        g.drawText (NeonTuneAudioProcessor::noteNames()[pc], (int) b.getX() + 4, (int) y0, 30, (int) (y1 - y0), juce::Justification::centredLeft);
    }

    // target blocks
    const float step = b.getWidth() / (float) (N - 1) + 1.f;
    for (int i = 0; i < N; ++i)
        if (tg[(size_t) i] > 0.f)
        {
            const float y0 = yFor (tg[(size_t) i] + 0.38f), y1 = yFor (tg[(size_t) i] - 0.38f);
            g.setColour (purple.withAlpha (0.55f));
            g.fillRect (xFor (i), y0, step, y1 - y0);
        }

    auto strokeLine = [&] (const std::array<float, N>& v, Colour col, float width, float glow)
    {
        juce::Path p; bool pen = false;
        for (int i = 0; i < N; ++i)
        {
            if (v[(size_t) i] <= 0.f) { pen = false; continue; }
            const float y = juce::jlimit (b.getY(), b.getBottom(), yFor (v[(size_t) i]));
            if (! pen) { p.startNewSubPath (xFor (i), y); pen = true; } else p.lineTo (xFor (i), y);
        }
        if (glow > 0.f) { g.setColour (col.withAlpha (0.18f)); g.strokePath (p, juce::PathStrokeType (width + glow)); }
        g.setColour (col);
        g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    strokeLine (in,  juce::Colours::white.withAlpha (0.55f), 1.3f, 0.f);
    strokeLine (out, cyan, 2.4f, 6.f);

    g.setFont (font (11.f, true));
    g.setColour (juce::Colours::white.withAlpha (0.6f)); g.drawText ("IN",  (int) b.getRight() - 120, (int) b.getY() + 4, 30, 14, juce::Justification::centred);
    g.setColour (purple);                                g.drawText ("TARGET", (int) b.getRight() - 90, (int) b.getY() + 4, 50, 14, juce::Justification::centred);
    g.setColour (cyan);                                  g.drawText ("OUT", (int) b.getRight() - 40, (int) b.getY() + 4, 34, 14, juce::Justification::centred);
}

//==============================================================================
static const int whitePcs[7] = { 0, 2, 4, 5, 7, 9, 11 };
static bool isBlack (int pc) { return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }

Rectangle<float> PianoRoll::keyRect (int pc) const
{
    auto b = getLocalBounds().toFloat();
    auto keys = b.withTrimmedTop (showHeat ? 26.f : 0.f);
    const float kw = keys.getWidth() / 7.f;
    if (! isBlack (pc))
    {
        int idx = 0; for (int i = 0; i < 7; ++i) if (whitePcs[i] == pc) idx = i;
        return { keys.getX() + (float) idx * kw, keys.getY(), kw, keys.getHeight() };
    }
    int left = 0; for (int i = 0; i < 7; ++i) if (whitePcs[i] == pc - 1) left = i;
    return { keys.getX() + ((float) left + 1.f) * kw - kw * 0.3f, keys.getY(), kw * 0.6f, keys.getHeight() * 0.62f };
}

int PianoRoll::hitTest (juce::Point<float> pt) const
{
    for (int pc = 0; pc < 12; ++pc) if (isBlack (pc) && keyRect (pc).contains (pt)) return pc;
    for (int pc = 0; pc < 12; ++pc) if (! isBlack (pc) && keyRect (pc).contains (pt)) return pc;
    return -1;
}

void PianoRoll::mouseDown (const juce::MouseEvent& e)
{
    const int pc = hitTest (e.position);
    if (pc >= 0) proc.setCustomMask ((uint16_t) (proc.getActiveMask() ^ (1 << pc)));   // toggle -> Custom scale
}

void PianoRoll::paint (Graphics& g)
{
    auto& t = proc.telemetry;
    const uint16_t mask = proc.getActiveMask();
    const int tgPc = t.targetPc.load(), inPc = t.inputPc.load();
    auto b = getLocalBounds().toFloat();

    if (showHeat)    // input / output heat strips
    {
        for (int pc = 0; pc < 12; ++pc)
        {
            auto kr = keyRect (pc);
            const float cx = kr.getCentreX(), wd = isBlack (pc) ? kr.getWidth() : kr.getWidth() * 0.55f;
            const float hi = t.inHeat[(size_t) pc].load(), ho = t.outHeat[(size_t) pc].load();
            g.setColour (Colour (0xff15151d)); g.fillRect (cx - wd * 0.5f, b.getY(), wd, 11.f); g.fillRect (cx - wd * 0.5f, b.getY() + 13.f, wd, 11.f);
            g.setColour (Colour::fromHSV (0.58f, 0.6f, 1.f, juce::jlimit (0.f, 1.f, hi * 1.3f))); g.fillRect (cx - wd * 0.5f, b.getY(), wd, 11.f);
            g.setColour (Colour::fromHSV (0.78f, 0.6f, 1.f, juce::jlimit (0.f, 1.f, ho * 1.3f))); g.fillRect (cx - wd * 0.5f, b.getY() + 13.f, wd, 11.f);
        }
    }

    auto drawKey = [&] (int pc)
    {
        auto r = keyRect (pc).reduced (1.f);
        const bool allowed = (mask >> pc) & 1;
        Colour col = isBlack (pc) ? (allowed ? Colour (0xff5a3cc8) : Colour (0xff15151b))
                                  : (allowed ? Colour (0xff8f78f0) : Colour (0xffb8b8c4));
        if (pc == tgPc && t.voiced.load()) col = cyan;
        g.setColour (col);
        g.fillRoundedRectangle (r, 3.f);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawRoundedRectangle (r, 3.f, 1.f);
        if (! isBlack (pc)) { g.setColour (juce::Colours::black.withAlpha (0.55f)); g.setFont (font (12.f)); g.drawText (NeonTuneAudioProcessor::noteNames()[pc], r.withTrimmedBottom (6.f), juce::Justification::centredBottom); }
        if (showDetected && pc == inPc) { g.setColour (juce::Colours::white); g.fillEllipse (r.getCentreX() - 4.f, r.getY() + 6.f, 8.f, 8.f); }
    };
    for (int pc = 0; pc < 12; ++pc) if (! isBlack (pc)) drawKey (pc);
    for (int pc = 0; pc < 12; ++pc) if (isBlack (pc)) drawKey (pc);
}

void NoteBox::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (Colour (0xff0d0d14)); g.fillRoundedRectangle (b, 8.f);
    const int pc = proc.telemetry.targetPc.load();
    g.setColour (juce::Colours::white);
    g.setFont (font (56.f, true));
    g.drawText (pc >= 0 ? NeonTuneAudioProcessor::noteNames()[pc] : "-", b.withTrimmedBottom (28.f), juce::Justification::centred);
    g.setColour (cyan); g.setFont (font (13.f));
    g.drawText (NeonTuneAudioProcessor::scaleNames()[(int) *proc.apvts.getRawParameterValue (ParamID::scale)].toLowerCase(),
                b.withTrimmedTop (b.getHeight() - 30.f), juce::Justification::centred);
}

//==============================================================================
void NeonTuneAudioProcessorEditor::addKnob (juce::Slider& s, const char* id, const juce::String& name,
                                            std::unique_ptr<SA>& att)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    s.setRotaryParameters (juce::degreesToRadians (225.f), juce::degreesToRadians (495.f), true);
    addAndMakeVisible (s);
    att = std::make_unique<SA> (proc.apvts, id, s);
    knobNames.push_back ({ &s, name });
}

NeonTuneAudioProcessorEditor::NeonTuneAudioProcessorEditor (NeonTuneAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), orb (p), graph (p), piano (p), noteBox (p)
{
    setLookAndFeel (&laf);
    setSize (980, 680);

    for (auto* c : std::initializer_list<juce::Component*> { &orb, &graph, &piano, &noteBox }) addAndMakeVisible (c);

    keyBox.addItemList (NeonTuneAudioProcessor::noteNames(), 1);
    scaleBox.addItemList (NeonTuneAudioProcessor::scaleNames(), 1);
    addAndMakeVisible (keyBox); addAndMakeVisible (scaleBox);
    keyA = std::make_unique<CA> (proc.apvts, ParamID::root, keyBox);
    scaleA = std::make_unique<CA> (proc.apvts, ParamID::scale, scaleBox);

    for (int i = 0; i < proc.getNumPrograms(); ++i) presetBox.addItem (proc.getProgramName (i), i + 1);
    presetBox.setTextWhenNothingSelected ("No preset selected");
    presetBox.onChange = [this] { proc.setCurrentProgram (presetBox.getSelectedItemIndex()); };
    addAndMakeVisible (presetBox);

    refSlider.setSliderStyle (juce::Slider::LinearBar);
    refSlider.setTextBoxIsEditable (true);
    refSlider.setTextValueSuffix (" Hz");
    refSlider.setDoubleClickReturnValue (true, 440.0);
    addAndMakeVisible (refSlider);
    refA = std::make_unique<SA> (proc.apvts, ParamID::refPitch, refSlider);

    addKnob (speedKnob,   ParamID::speed,     "SPEED",     speedA);
    addKnob (sustainKnob, ParamID::sustain,   "SUSTAIN",   sustainA);
    addKnob (amountKnob,  ParamID::amount,    "AMOUNT",    amountA);
    addKnob (heatKnob,    ParamID::heat,      "HEAT",      heatA);
    addKnob (toneKnob,    ParamID::heatTone,  "TONE",      toneA);
    addKnob (widthKnob,   ParamID::dblWidth,  "WIDTH",     widthA);
    addKnob (dblAmtKnob,  ParamID::dblAmount, "DOUBLER",   dblAmtA);
    addKnob (mixKnob,     ParamID::mix,       "MIX",       mixA);
    addKnob (outKnob,     ParamID::outGain,   "OUTPUT",    outA);
    speedKnob.setDoubleClickReturnValue (true, 25.0);

    stabSlider.setSliderStyle (juce::Slider::LinearBar);
    stabSlider.setTextBoxIsEditable (true);
    stabSlider.setTextValueSuffix (" %");
    addAndMakeVisible (stabSlider);
    stabA = std::make_unique<SA> (proc.apvts, ParamID::stabilizer, stabSlider);

    int idx = 0;
    for (auto* b : { &stabNone, &stabShort, &stabMid, &stabLong })
    {
        const float val = (float) idx++ * 33.3333f;
        b->onClick = [this, val] { if (auto* prm = proc.apvts.getParameter (ParamID::stabilizer)) prm->setValueNotifyingHost (prm->convertTo0to1 (val)); };
        addAndMakeVisible (b);
    }

    addAndMakeVisible (lowLatencyBtn); addAndMakeVisible (bypassBtn);
    addAndMakeVisible (heatMapBtn);    addAndMakeVisible (detectedBtn);
    lowLatA = std::make_unique<BA> (proc.apvts, ParamID::lowLatency, lowLatencyBtn);
    bypassA = std::make_unique<BA> (proc.apvts, ParamID::bypass, bypassBtn);
    heatMapBtn.setToggleState (true, juce::dontSendNotification);
    detectedBtn.setToggleState (true, juce::dontSendNotification);
    heatMapBtn.onClick = [this] { piano.showHeat = heatMapBtn.getToggleState(); piano.repaint(); };
    detectedBtn.onClick = [this] { piano.showDetected = detectedBtn.getToggleState(); };

    refLabel.setJustificationType (juce::Justification::centred);
    refLabel.setColour (juce::Label::textColourId, cyan);
    addAndMakeVisible (refLabel);

    startTimerHz (30);
}

NeonTuneAudioProcessorEditor::~NeonTuneAudioProcessorEditor() { stopTimer(); setLookAndFeel (nullptr); }

void NeonTuneAudioProcessorEditor::timerCallback()
{
    orb.repaint(); graph.repaint(); piano.repaint(); noteBox.repaint();

    const float st = (float) *proc.apvts.getRawParameterValue (ParamID::stabilizer);
    stabNone.setToggleState (st < 16.f, juce::dontSendNotification);
    stabShort.setToggleState (st >= 16.f && st < 50.f, juce::dontSendNotification);
    stabMid.setToggleState (st >= 50.f && st < 83.f, juce::dontSendNotification);
    stabLong.setToggleState (st >= 83.f, juce::dontSendNotification);

    const float ref = (float) *proc.apvts.getRawParameterValue (ParamID::refPitch);
    refLabel.setText ("Pitch Reference\n" + juce::String (juce::roundToInt (1200.f * std::log2 (ref / 440.f))) + " cts  "
                      + juce::String (ref, 1) + " Hz", juce::dontSendNotification);
}

void NeonTuneAudioProcessorEditor::paint (Graphics& g)
{
    g.fillAll (bg);
    // top bar
    g.setColour (Colour (0xff0e0e15)); g.fillRect (0, 0, getWidth(), 46);
    g.setColour (cyan);  g.setFont (font (20.f, true)); g.drawText ("NEON", 16, 0, 60, 46, juce::Justification::centredLeft);
    g.setColour (purple); g.drawText ("TUNE", 62, 0, 60, 46, juce::Justification::centredLeft);
    // FX panel
    g.setColour (panel); g.fillRoundedRectangle (fxPanel.toFloat(), 10.f);
    g.setColour (juce::Colours::white.withAlpha (0.45f)); g.setFont (font (11.f, true));
    for (auto& k : knobNames)
        g.drawText (k.name, k.s->getBounds().withY (k.s->getBottom() - 4).withHeight (14), juce::Justification::centred);
    g.setColour (cyan.withAlpha (0.8f));
    g.drawText ("HEAT", fxPanel.getX() + 14, fxPanel.getY() + 4, 100, 14, juce::Justification::centredLeft);
    g.drawText ("DOUBLER", fxPanel.getX() + 300, fxPanel.getY() + 4, 100, 14, juce::Justification::centredLeft);
    g.drawText ("MIX / OUT", fxPanel.getX() + 640, fxPanel.getY() + 4, 100, 14, juce::Justification::centredLeft);
    g.setColour (juce::Colours::white.withAlpha (0.8f));
    g.drawText ("NOTE STABILIZER", 380, getHeight() - 110 - 150 - 36, 120, 36, juce::Justification::centredLeft);
}

void NeonTuneAudioProcessorEditor::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (46).reduced (8, 8);
    top.removeFromLeft (120);
    keyBox.setBounds (top.removeFromLeft (70));   top.removeFromLeft (6);
    scaleBox.setBounds (top.removeFromLeft (150)); top.removeFromLeft (6);
    refSlider.setBounds (top.removeFromLeft (110)); top.removeFromLeft (14);
    presetBox.setBounds (top.removeFromLeft (220));

    fxPanel = r.removeFromBottom (112).reduced (8, 4);
    auto pianoArea = r.removeFromBottom (150).reduced (8, 4);
    auto stabRow = r.removeFromBottom (36).reduced (8, 4);
    auto main = r.reduced (8, 4);

    // main row: orb | graph | knobs
    orb.setBounds (main.removeFromLeft (330));
    auto knobs = main.removeFromRight (250);
    graph.setBounds (main.reduced (4, 0));
    speedKnob.setBounds   (knobs.getX(),       knobs.getY() + 4,   170, 170);
    sustainKnob.setBounds (knobs.getX() + 165, knobs.getY() + 60,  80,  80);
    amountKnob.setBounds  (knobs.getX() + 40,  knobs.getY() + 160, 150, 150);

    // stabilizer row
    stabRow.removeFromLeft (130);
    for (auto* b : { &stabNone, &stabShort, &stabMid, &stabLong }) { b->setBounds (stabRow.removeFromLeft (62).reduced (2)); }
    stabRow.removeFromLeft (150);
    stabSlider.setBounds (stabRow.removeFromLeft (110).reduced (2));
    stabRow.removeFromLeft (20);
    lowLatencyBtn.setBounds (stabRow.removeFromLeft (130));

    // piano row: note box | keys | right column
    noteBox.setBounds (pianoArea.removeFromLeft (130).reduced (0, 4));
    auto right = pianoArea.removeFromRight (150);
    piano.setBounds (pianoArea.reduced (6, 0));
    heatMapBtn.setBounds (right.removeFromTop (30));
    detectedBtn.setBounds (right.removeFromTop (30));
    bypassBtn.setBounds (right.removeFromTop (30));
    refLabel.setBounds (right.reduced (0, 4));

    // FX panel
    auto f = fxPanel.withTrimmedTop (18);
    const int ks = 74;
    heatKnob.setBounds   (f.getX() + 20,  f.getY(), ks, ks);
    toneKnob.setBounds   (f.getX() + 130, f.getY(), ks, ks);
    widthKnob.setBounds  (f.getX() + 310, f.getY(), ks, ks);
    dblAmtKnob.setBounds (f.getX() + 420, f.getY(), ks, ks);
    mixKnob.setBounds    (f.getX() + 650, f.getY(), ks, ks);
    outKnob.setBounds    (f.getX() + 760, f.getY(), ks, ks);
}
