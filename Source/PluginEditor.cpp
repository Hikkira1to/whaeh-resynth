#include "PluginEditor.h"

//==============================================================================
//  WaveView
//==============================================================================
WaveView::WaveView (WhaehProcessor& p, int slotIndex, juce::Colour accentColour)
    : proc (p), slot (slotIndex), accent (accentColour)
{
    posParam = proc.apvts.getRawParameterValue (slot == 0 ? pid::posA : pid::posB);
    lines.assign ((size_t) wr::kNumFrames * kPts, 0.0f);
    startTimerHz (30);
}

void WaveView::rebuild()
{
    lastVersion = proc.getTableVersion();
    auto t = proc.getTable (slot);
    if (t == nullptr)
        return;

    for (int f = 0; f < wr::kNumFrames; ++f)
    {
        const float* row = t->row (0, f);
        for (int i = 0; i < kPts; ++i)
        {
            const int a = i * wr::kFrameSize / kPts;
            const int b = juce::jmax (a + 1, (i + 1) * wr::kFrameSize / kPts);
            float s = 0.0f;
            for (int k = a; k < b; ++k) s += row[k];
            lines[(size_t) f * kPts + (size_t) i] = s / (float) (b - a);
        }
    }
    repaint();
}

void WaveView::timerCallback()
{
    if (proc.getTableVersion() != lastVersion)
        rebuild();

    const float p = posParam->load();
    if (std::abs (p - lastPos) > 1e-4f)
    {
        lastPos = p;
        repaint();
    }
}

void WaveView::paint (juce::Graphics& g)
{
    const auto full = getLocalBounds().toFloat();
    g.setColour (ui::bg);
    g.fillRoundedRectangle (full, 10.0f);

    const auto area = full.reduced (12.0f, 14.0f);
    const float hw = area.getHeight() * 0.42f;                 // height of one waveform
    const float depth = area.getHeight() - hw;                 // vertical room for the stack
    const float dy = depth / (float) (wr::kNumFrames - 1);
    const float top = area.getY() + hw * 0.5f;
    const float stepX = area.getWidth() / (float) (kPts - 1);

    auto yAt = [&] (float frame, float v) { return top + frame * dy - v * hw * 0.5f; };

    auto buildPath = [&] (juce::Path& p, float frame, int f0, int f1, float fr, bool close)
    {
        p.clear();
        for (int i = 0; i < kPts; ++i)
        {
            const float a = lines[(size_t) f0 * kPts + (size_t) i];
            const float b = lines[(size_t) f1 * kPts + (size_t) i];
            const float x = area.getX() + (float) i * stepX;
            const float y = yAt (frame, a + (b - a) * fr);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        if (close)
        {
            p.lineTo (area.getRight(), area.getBottom() + 14.0f);
            p.lineTo (area.getX(), area.getBottom() + 14.0f);
            p.closeSubPath();
        }
    };

    g.saveState();
    g.reduceClipRegion (full.toNearestInt());

    juce::Path path;
    for (int f = 0; f < wr::kNumFrames; ++f)
    {
        buildPath (path, (float) f, f, f, 0.0f, true);
        g.setColour (ui::bg);
        g.fillPath (path);

        const float t = (float) f / (float) (wr::kNumFrames - 1);
        g.setColour (accent.interpolatedWith (ui::dim, 0.55f).withAlpha (0.18f + 0.45f * t));
        buildPath (path, (float) f, f, f, 0.0f, false);
        g.strokePath (path, juce::PathStrokeType (1.0f));
    }

    // current position, interpolated between two frames, always on top
    const float pos = juce::jlimit (0.0f, 1.0f, posParam->load()) * (float) (wr::kNumFrames - 1);
    const int f0 = juce::jmin ((int) pos, wr::kNumFrames - 1);
    const int f1 = juce::jmin (f0 + 1, wr::kNumFrames - 1);
    buildPath (path, pos, f0, f1, pos - (float) f0, false);
    g.setColour (accent.withAlpha (0.22f));
    g.strokePath (path, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (accent);
    g.strokePath (path, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.restoreState();
    g.setColour (ui::outline);
    g.drawRoundedRectangle (full.reduced (0.5f), 10.0f, 1.0f);
}

//==============================================================================
//  EnvView
//==============================================================================
EnvView::EnvView (juce::AudioProcessorValueTreeState& s) : apvts (s)
{
    startTimerHz (20);
}

void EnvView::timerCallback()
{
    const char* ids[8] = { pid::aAtk, pid::aDec, pid::aSus, pid::aRel, pid::eAtk, pid::eDec, pid::eSus, pid::eRel };
    bool changed = false;
    for (int i = 0; i < 8; ++i)
    {
        const float v = apvts.getRawParameterValue (ids[i])->load();
        if (v != cache[i]) { cache[i] = v; changed = true; }
    }
    if (changed)
        repaint();
}

juce::Path EnvView::makeCurve (float a, float d, float sus, float r, juce::Rectangle<float> area, float tMax) const
{
    // time axis is square-root compressed so very short attacks stay visible
    auto xOf = [&] (float t) { return area.getX() + std::sqrt (juce::jlimit (0.0f, 1.0f, t / tMax)) * area.getWidth(); };
    auto yOf = [&] (float v) { return area.getBottom() - v * area.getHeight(); };

    const float hold = 0.25f * tMax;
    juce::Path p;
    p.startNewSubPath (xOf (0.0f), yOf (0.0f));
    p.lineTo (xOf (a), yOf (1.0f));
    for (int i = 1; i <= 24; ++i)
    {
        const float t = d * (float) i / 24.0f;
        const float v = sus + (1.0f - sus) * std::exp (-4.6f * t / juce::jmax (1e-4f, d));
        p.lineTo (xOf (a + t), yOf (v));
    }
    p.lineTo (xOf (a + d + hold), yOf (sus));
    for (int i = 1; i <= 24; ++i)
    {
        const float t = r * (float) i / 24.0f;
        p.lineTo (xOf (a + d + hold + t), yOf (sus * std::exp (-4.6f * t / juce::jmax (1e-4f, r))));
    }
    return p;
}

void EnvView::paint (juce::Graphics& g)
{
    const auto full = getLocalBounds().toFloat();
    g.setColour (ui::bg);
    g.fillRoundedRectangle (full, 10.0f);
    g.setColour (ui::outline);
    g.drawRoundedRectangle (full.reduced (0.5f), 10.0f, 1.0f);

    const auto area = full.reduced (12.0f, 10.0f);
    const float tAmp = cache[0] + cache[1] + cache[3];
    const float tFlt = cache[4] + cache[5] + cache[7];
    const float tMax = juce::jmax (0.05f, juce::jmax (tAmp, tFlt) / 0.75f);

    auto draw = [&] (int o, juce::Colour c)
    {
        auto p = makeCurve (cache[o], cache[o + 1], cache[o + 2], cache[o + 3], area, tMax);
        g.setColour (c.withAlpha (0.2f));
        g.strokePath (p, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    draw (4, ui::sky);
    draw (0, ui::yellow);

    g.setFont (ui::bold (9.5f));
    g.setColour (ui::yellow);
    g.drawText ("AMP", (int) full.getRight() - 78, 5, 36, 12, juce::Justification::centredRight);
    g.setColour (ui::sky);
    g.drawText ("FLT", (int) full.getRight() - 40, 5, 30, 12, juce::Justification::centredRight);
}

//==============================================================================
//  MorphBar
//==============================================================================
void MorphBar::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (ui::bg);
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);

    const auto inner = r.reduced (3.0f);
    const float wA = std::cos (value * juce::MathConstants<float>::halfPi);
    const float wB = std::sin (value * juce::MathConstants<float>::halfPi);

    g.saveState();
    juce::Path clip;
    clip.addRoundedRectangle (inner, inner.getHeight() * 0.5f);
    g.reduceClipRegion (clip);
    g.setColour (ui::pink.withAlpha (0.25f + 0.75f * wA));
    g.fillRect (inner.withWidth (inner.getWidth() * 0.5f));
    g.setColour (ui::teal.withAlpha (0.25f + 0.75f * wB));
    g.fillRect (inner.withTrimmedLeft (inner.getWidth() * 0.5f));
    g.restoreState();

    const float x = inner.getX() + inner.getWidth() * value;
    g.setColour (ui::text);
    g.fillRoundedRectangle (x - 2.0f, r.getY() - 1.0f, 4.0f, r.getHeight() + 2.0f, 2.0f);

    g.setColour (ui::bg.withAlpha (0.85f));
    g.setFont (ui::bold (10.0f));
    g.drawText ("A", inner.toNearestInt().withTrimmedLeft (8), juce::Justification::centredLeft);
    g.drawText ("B", inner.toNearestInt().withTrimmedRight (8), juce::Justification::centredRight);
}

//==============================================================================
//  FxModule
//==============================================================================
FxModule::FxModule (juce::AudioProcessorValueTreeState& s, juce::String title, const char* onId)
    : Panel (std::move (title), ui::orange)
{
    onParam = s.getRawParameterValue (onId);
    body.setInterceptsMouseClicks (false, true);
    addAndMakeVisible (body);
    power = std::make_unique<Switch> (s, onId, "", ui::orange);
    addAndMakeVisible (*power);
    lastOn = onParam->load() > 0.5f;
    body.setAlpha (lastOn ? 1.0f : 0.45f);
}

void FxModule::updateDim()
{
    const bool on = onParam->load() > 0.5f;
    if (on != lastOn)
    {
        lastOn = on;
        body.setAlpha (on ? 1.0f : 0.45f);
    }
}

//==============================================================================
//  Editor
//==============================================================================
void WhaehEditor::Content::paint (juce::Graphics& g)
{
    // logo: coloured letters
    const juce::String word = "whaeh";
    const juce::Colour cols[] = { ui::pink, ui::yellow, ui::teal, ui::violet, ui::orange };
    const auto big = ui::bold (36.0f);
    float x = 20.0f;
    g.setFont (big);
    for (int i = 0; i < word.length(); ++i)
    {
        const auto ch = word.substring (i, i + 1);
        const float w = juce::GlyphArrangement::getStringWidth (big, ch);
        g.setColour (cols[i % 5]);
        g.drawText (ch, juce::Rectangle<float> (x, 10.0f, w + 4.0f, 44.0f), juce::Justification::centredLeft, false);
        x += w;
    }
    g.setColour (ui::dim);
    g.setFont (ui::bold (15.0f));
    g.drawText ("resynth", (int) x + 8, 28, 100, 22, juce::Justification::centredLeft);

    g.setColour (ui::dim);
    g.setFont (ui::bold (10.0f));
    g.drawText ("RESYNTH MODE", 388, 12, 180, 14, juce::Justification::centredLeft);
}

WhaehEditor::WhaehEditor (WhaehProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&laf);
    morphParam = proc.apvts.getRawParameterValue (pid::morph);

    content.setBounds (0, 0, W, H);
    addAndMakeVisible (content);

    // ------------------------------------------------------------ header
    sliceCombo.addItem ("Pitch-sync (clean)", 2);
    sliceCombo.addItem ("Slice (creative)", 1);
    sliceCombo.setSelectedId (proc.getSliceMode() == 1 ? 2 : 1, juce::dontSendNotification);
    sliceCombo.setBounds (388, 28, 190, 28);
    sliceCombo.onChange = [this] { proc.setSliceMode (sliceCombo.getSelectedId() == 2 ? 1 : 0); };
    content.addAndMakeVisible (sliceCombo);

    knob (content, 1090, 2, pid::master, "Master", ui::yellow, true);

    // ------------------------------------------------------------ oscillators
    const juce::Colour oscCol[2] = { ui::pink, ui::teal };
    const int oscX[2] = { 12, 720 };
    for (int s = 0; s < 2; ++s)
    {
        auto* panel = make<Panel> (content, { oscX[s], 76, 428, 250 }, s == 0 ? "OSC A" : "OSC B", oscCol[s]);
        oscPanel[s] = panel;
        make<WaveView> (*panel, { 14, 36, 290, 176 }, proc, s, oscCol[s]);
        knob (*panel, 332, 36, s == 0 ? pid::posA : pid::posB, "Position", oscCol[s]);

        auto& btn = loadButton[s];
        btn.setButtonText ("Load sample");
        btn.setBounds (320, 136, 90, 30);
        btn.onClick = [this, s] { chooseFile (s); };
        panel->addAndMakeVisible (btn);

        auto& hint = nameLabel[s];
        hint.setBounds (14, 218, 290, 22);
        hint.setFont (ui::bold (11.0f));
        hint.setColour (juce::Label::textColourId, ui::text);
        panel->addAndMakeVisible (hint);

        auto* tip = make<juce::Label> (*panel, { 316, 172, 98, 30 });
        tip->setText ("wav / mp3\ndrop it here", juce::dontSendNotification);
        tip->setFont (ui::plain (10.0f));
        tip->setColour (juce::Label::textColourId, ui::dim);
        tip->setJustificationType (juce::Justification::centred);
    }

    auto* blend = make<Panel> (content, { 448, 76, 264, 250 }, "BLEND", ui::yellow);
    morphBar = make<MorphBar> (*blend, { 16, 38, 232, 22 });
    knob (*blend, 99, 66, pid::morph, "Morph", ui::yellow);
    knob (*blend, 46, 156, pid::octave, "Octave", ui::violet);
    knob (*blend, 152, 156, pid::fine, "Fine", ui::violet);

    // ------------------------------------------------------------ voice row
    const int rowY = 334, rowH = 214;

    auto* uni = make<Panel> (content, { 12, rowY, 220, rowH }, "UNISON + MIX", ui::pink);
    knob (*uni, 11, 34, pid::uniVoices, "Voices", ui::pink);
    knob (*uni, 77, 34, pid::uniDetune, "Detune", ui::pink);
    knob (*uni, 143, 34, pid::uniSpread, "Spread", ui::pink);
    knob (*uni, 11, 124, pid::sub, "Sub", ui::pink);
    knob (*uni, 77, 124, pid::noise, "Noise", ui::pink);

    auto* flt = make<Panel> (content, { 240, rowY, 286, rowH }, "FILTER", ui::sky);
    make<Choice> (*flt, { 150, 6, 126, 26 }, proc.apvts, pid::fType, "", ui::sky);
    knob (*flt, 11, 34, pid::fCut, "Cutoff", ui::sky);
    knob (*flt, 77, 34, pid::fRes, "Reso", ui::sky);
    knob (*flt, 143, 34, pid::fEnv, "Env Amt", ui::sky);
    knob (*flt, 209, 34, pid::fKey, "Key Trk", ui::sky);
    knob (*flt, 11, 124, pid::eAtk, "F.Attack", ui::sky);
    knob (*flt, 77, 124, pid::eDec, "F.Decay", ui::sky);
    knob (*flt, 143, 124, pid::eSus, "F.Sustain", ui::sky);
    knob (*flt, 209, 124, pid::eRel, "F.Release", ui::sky);

    auto* amp = make<Panel> (content, { 534, rowY, 286, rowH }, "AMP ENVELOPE", ui::yellow);
    knob (*amp, 11, 34, pid::aAtk, "Attack", ui::yellow);
    knob (*amp, 77, 34, pid::aDec, "Decay", ui::yellow);
    knob (*amp, 143, 34, pid::aSus, "Sustain", ui::yellow);
    knob (*amp, 209, 34, pid::aRel, "Release", ui::yellow);
    make<EnvView> (*amp, { 14, 128, 258, 74 }, proc.apvts);

    const char* lShape[2] = { pid::l1Shape, pid::l2Shape };
    const char* lRate[2] = { pid::l1Rate, pid::l2Rate };
    const char* lAmt[2] = { pid::l1Amt, pid::l2Amt };
    const char* lDest[2] = { pid::l1Dest, pid::l2Dest };
    for (int i = 0; i < 2; ++i)
    {
        auto* lfo = make<Panel> (content, { 828 + i * 164, rowY, 156, rowH }, i == 0 ? "LFO 1" : "LFO 2", ui::violet);
        make<Choice> (*lfo, { 12, 30, 132, 41 }, proc.apvts, lShape[i], "SHAPE", ui::violet);
        make<Choice> (*lfo, { 12, 74, 132, 41 }, proc.apvts, lDest[i], "TARGET", ui::violet);
        knob (*lfo, 12, 120, lRate[i], "Rate", ui::violet);
        knob (*lfo, 78, 120, lAmt[i], "Amount", ui::violet);
    }

    // ------------------------------------------------------------ FX rack
    const int fxY = 556, fxH = 232, fxW = 135;
    auto addFx = [&] (int index, const char* title, const char* onId) -> FxModule*
    {
        auto* m = make<FxModule> (content, { 12 + index * 143, fxY, fxW, fxH }, proc.apvts, title, onId);
        m->body.setBounds (0, 0, fxW, fxH);
        m->power->setBounds (fxW - 46, 7, 38, 22);
        fxModules.push_back (m);
        return m;
    };
    auto fk = [&] (FxModule* m, int col, int row, int y0, const char* id, const char* label)
    {
        knob (m->body, 9 + col * 59, y0 + row * 66, id, label, ui::orange, true);
    };

    auto* dist = addFx (0, "DIST", pid::dist_on);
    make<Choice> (dist->body, { 10, 32, 115, 26 }, proc.apvts, pid::dist_type, "", ui::orange);
    fk (dist, 0, 0, 64, pid::dist_drive, "Drive");
    fk (dist, 1, 0, 64, pid::dist_tone, "Tone");
    fk (dist, 0, 1, 64, pid::dist_mix, "Mix");

    auto* phs = addFx (1, "PHASER", pid::phs_on);
    fk (phs, 0, 0, 34, pid::phs_rate, "Rate");
    fk (phs, 1, 0, 34, pid::phs_depth, "Depth");
    fk (phs, 0, 1, 34, pid::phs_fb, "Feedback");
    fk (phs, 1, 1, 34, pid::phs_mix, "Mix");

    auto* fln = addFx (2, "FLANGER", pid::fln_on);
    fk (fln, 0, 0, 34, pid::fln_rate, "Rate");
    fk (fln, 1, 0, 34, pid::fln_depth, "Depth");
    fk (fln, 0, 1, 34, pid::fln_fb, "Feedback");
    fk (fln, 1, 1, 34, pid::fln_mix, "Mix");

    auto* cho = addFx (3, "CHORUS", pid::cho_on);
    fk (cho, 0, 0, 34, pid::cho_rate, "Rate");
    fk (cho, 1, 0, 34, pid::cho_depth, "Depth");
    fk (cho, 0, 1, 34, pid::cho_mix, "Mix");

    auto* eq = addFx (4, "EQ", pid::eq_on);
    fk (eq, 0, 0, 34, pid::eq_low, "Low");
    fk (eq, 1, 0, 34, pid::eq_mid, "Mid");
    fk (eq, 0, 1, 34, pid::eq_midf, "Mid Hz");
    fk (eq, 1, 1, 34, pid::eq_high, "High");

    auto* cmp = addFx (5, "COMP", pid::cmp_on);
    fk (cmp, 0, 0, 32, pid::cmp_thr, "Thresh");
    fk (cmp, 1, 0, 32, pid::cmp_ratio, "Ratio");
    fk (cmp, 0, 1, 32, pid::cmp_atk, "Attack");
    fk (cmp, 1, 1, 32, pid::cmp_rel, "Release");
    fk (cmp, 0, 2, 32, pid::cmp_gain, "Makeup");
    fk (cmp, 1, 2, 32, pid::cmp_mix, "Mix");

    auto* dly = addFx (6, "DELAY", pid::dly_on);
    make<Choice> (dly->body, { 10, 32, 115, 26 }, proc.apvts, pid::dly_sync, "", ui::orange);
    make<Switch> (dly->body, { 10, 62, 115, 20 }, proc.apvts, pid::dly_pp, "Ping-Pong", ui::orange);
    fk (dly, 0, 0, 86, pid::dly_time, "Time");
    fk (dly, 1, 0, 86, pid::dly_fb, "Feedback");
    fk (dly, 0, 1, 86, pid::dly_tone, "Tone");
    fk (dly, 1, 1, 86, pid::dly_mix, "Mix");

    auto* rev = addFx (7, "REVERB", pid::rev_on);
    fk (rev, 0, 0, 34, pid::rev_size, "Size");
    fk (rev, 1, 0, 34, pid::rev_damp, "Damping");
    fk (rev, 0, 1, 34, pid::rev_width, "Width");
    fk (rev, 1, 1, 34, pid::rev_mix, "Mix");

    // ------------------------------------------------------------ window
    setResizable (true, true);
    setResizeLimits (580, 400, 1740, 1200);
    getConstrainer()->setFixedAspectRatio ((double) W / (double) H);
    setSize (W, H);

    timerCallback();
    startTimerHz (30);
}

WhaehEditor::~WhaehEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void WhaehEditor::resized()
{
    content.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) W));
}

void WhaehEditor::timerCallback()
{
    if (morphBar != nullptr)
        morphBar->setValue (morphParam->load());

    for (auto* m : fxModules)
        m->updateDim();

    const int v = proc.getTableVersion();
    if (v != lastVersion)
    {
        lastVersion = v;
        for (int s = 0; s < 2; ++s)
            nameLabel[s].setText (proc.getSampleName (s), juce::dontSendNotification);
    }
}

//==============================================================================
void WhaehEditor::chooseFile (int slot)
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a sample for OSC " + juce::String (slot == 0 ? "A" : "B"),
                                                   juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                   "*.wav;*.mp3;*.flac;*.aif;*.aiff;*.ogg");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, slot] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f.existsAsFile())
                                  loadInto (slot, f);
                          });
}

void WhaehEditor::loadInto (int slot, const juce::File& f)
{
    if (! proc.loadSample (slot, f))
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Whaeh Resynth",
                                                "Could not load \"" + f.getFileName() + "\".\nUse a WAV, MP3, FLAC, AIFF or OGG file that is not silent.");
}

bool WhaehEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
    {
        const auto ext = juce::File (f).getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".mp3" || ext == ".flac" || ext == ".aif" || ext == ".aiff" || ext == ".ogg")
            return true;
    }
    return false;
}

void WhaehEditor::filesDropped (const juce::StringArray& files, int x, int)
{
    const int first = slotAt (x);
    dragSlot = -1;
    repaint();

    int slot = first;
    for (auto& f : files)
    {
        if (! isInterestedInFileDrag ({ f }))
            continue;
        loadInto (slot, juce::File (f));
        slot = 1 - slot; // two files dropped at once: first -> hovered slot, second -> the other
        if (slot == first)
            break;
    }
}

void WhaehEditor::paintOverChildren (juce::Graphics& g)
{
    if (dragSlot < 0)
        return;
    const auto r = juce::Rectangle<float> (dragSlot == 0 ? 12.0f : 720.0f, 76.0f, 428.0f, 250.0f) * ((float) getWidth() / (float) W);
    const auto c = dragSlot == 0 ? ui::pink : ui::teal;
    g.setColour (c.withAlpha (0.18f));
    g.fillRoundedRectangle (r, 14.0f);
    g.setColour (c);
    g.drawRoundedRectangle (r.reduced (1.5f), 14.0f, 3.0f);
}
