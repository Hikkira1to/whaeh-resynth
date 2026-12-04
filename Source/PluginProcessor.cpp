#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
namespace
{
enum class Unit { Plain, Hz, Rate, Sec, Ms, Db, Pct, Cents, Ratio, Int };

juce::String formatValue (Unit u, float v)
{
    switch (u)
    {
        case Unit::Hz:    return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
        case Unit::Rate:  return juce::String (v, 2) + " Hz";
        case Unit::Sec:   return v < 1.0f ? juce::String (juce::roundToInt (v * 1000.0f)) + " ms" : juce::String (v, 2) + " s";
        case Unit::Ms:    return juce::String (juce::roundToInt (v)) + " ms";
        case Unit::Db:    return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB";
        case Unit::Pct:   return juce::String (juce::roundToInt (v * 100.0f)) + " %";
        case Unit::Cents: return juce::String (juce::roundToInt (v)) + " ct";
        case Unit::Ratio: return juce::String (v, 1) + " : 1";
        case Unit::Int:   return juce::String (juce::roundToInt (v));
        default:          return juce::String (v, 2);
    }
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout WhaehProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto addF = [&] (const char* id, const char* name, float lo, float hi, float def, Unit u = Unit::Plain, float skew = 1.0f)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name,
            juce::NormalisableRange<float> (lo, hi, 0.0f, skew), def,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([u] (float v, int) { return formatValue (u, v); })));
    };
    auto addI = [&] (const char* id, const char* name, int lo, int hi, int def)
    {
        layout.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { id, 1 }, name, lo, hi, def));
    };
    auto addC = [&] (const char* id, const char* name, juce::StringArray items, int def)
    {
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def));
    };
    auto addB = [&] (const char* id, const char* name, bool def)
    {
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
    };

    // ---- oscillators
    addF (pid::posA, "Position A", 0.0f, 1.0f, 0.0f, Unit::Pct);
    addF (pid::posB, "Position B", 0.0f, 1.0f, 0.0f, Unit::Pct);
    addF (pid::morph, "Morph A/B", 0.0f, 1.0f, 0.0f, Unit::Pct);
    addI (pid::octave, "Octave", -3, 3, 0);
    addF (pid::fine, "Fine", -100.0f, 100.0f, 0.0f, Unit::Cents);
    addI (pid::uniVoices, "Unison", 1, 8, 3);
    addF (pid::uniDetune, "Detune", 0.0f, 1.0f, 0.25f, Unit::Pct);
    addF (pid::uniSpread, "Spread", 0.0f, 1.0f, 0.7f, Unit::Pct);
    addF (pid::sub, "Sub", 0.0f, 1.0f, 0.0f, Unit::Pct);
    addF (pid::noise, "Noise", 0.0f, 1.0f, 0.0f, Unit::Pct);

    // ---- amp envelope
    addF (pid::aAtk, "Amp Attack", 0.0005f, 5.0f, 0.003f, Unit::Sec, 0.3f);
    addF (pid::aDec, "Amp Decay", 0.001f, 5.0f, 0.4f, Unit::Sec, 0.3f);
    addF (pid::aSus, "Amp Sustain", 0.0f, 1.0f, 0.8f, Unit::Pct);
    addF (pid::aRel, "Amp Release", 0.001f, 8.0f, 0.25f, Unit::Sec, 0.3f);

    // ---- filter
    addC (pid::fType, "Filter Type", { "Low 12", "High 12", "Band", "Notch", "Low 24" }, 0);
    addF (pid::fCut, "Cutoff", 20.0f, 20000.0f, 20000.0f, Unit::Hz, 0.3f);
    addF (pid::fRes, "Resonance", 0.0f, 1.0f, 0.15f, Unit::Pct);
    addF (pid::fEnv, "Filter Env Amount", -1.0f, 1.0f, 0.0f, Unit::Pct);
    addF (pid::fKey, "Key Track", 0.0f, 1.0f, 0.0f, Unit::Pct);

    // ---- filter envelope
    addF (pid::eAtk, "Flt Attack", 0.0005f, 5.0f, 0.003f, Unit::Sec, 0.3f);
    addF (pid::eDec, "Flt Decay", 0.001f, 5.0f, 0.4f, Unit::Sec, 0.3f);
    addF (pid::eSus, "Flt Sustain", 0.0f, 1.0f, 0.0f, Unit::Pct);
    addF (pid::eRel, "Flt Release", 0.001f, 8.0f, 0.3f, Unit::Sec, 0.3f);

    // ---- LFOs
    const juce::StringArray shapes { "Sine", "Triangle", "Saw", "Square", "S&H" };
    const juce::StringArray dests { "Off", "Pos A", "Pos B", "Morph", "Cutoff", "Pitch", "Level" };
    addC (pid::l1Shape, "LFO1 Shape", shapes, 0);
    addF (pid::l1Rate, "LFO1 Rate", 0.05f, 20.0f, 1.0f, Unit::Rate, 0.4f);
    addF (pid::l1Amt, "LFO1 Amount", 0.0f, 1.0f, 0.0f, Unit::Pct);
    addC (pid::l1Dest, "LFO1 Dest", dests, 0);
    addC (pid::l2Shape, "LFO2 Shape", shapes, 1);
    addF (pid::l2Rate, "LFO2 Rate", 0.05f, 20.0f, 0.5f, Unit::Rate, 0.4f);
    addF (pid::l2Amt, "LFO2 Amount", 0.0f, 1.0f, 0.0f, Unit::Pct);
    addC (pid::l2Dest, "LFO2 Dest", dests, 0);

    addF (pid::master, "Master", -36.0f, 12.0f, 0.0f, Unit::Db);

    // ---- FX
    addB (pid::dist_on, "Distortion On", false);
    addC (pid::dist_type, "Distortion Type", { "Soft", "Hard", "Fold", "Crush", "Tube" }, 0);
    addF (pid::dist_drive, "Distortion Drive", 0.0f, 1.0f, 0.3f, Unit::Pct);
    addF (pid::dist_tone, "Distortion Tone", 0.0f, 1.0f, 0.8f, Unit::Pct);
    addF (pid::dist_mix, "Distortion Mix", 0.0f, 1.0f, 1.0f, Unit::Pct);

    addB (pid::phs_on, "Phaser On", false);
    addF (pid::phs_rate, "Phaser Rate", 0.05f, 8.0f, 0.4f, Unit::Rate, 0.4f);
    addF (pid::phs_depth, "Phaser Depth", 0.0f, 1.0f, 0.7f, Unit::Pct);
    addF (pid::phs_fb, "Phaser Feedback", 0.0f, 0.95f, 0.3f, Unit::Pct);
    addF (pid::phs_mix, "Phaser Mix", 0.0f, 1.0f, 0.5f, Unit::Pct);

    addB (pid::fln_on, "Flanger On", false);
    addF (pid::fln_rate, "Flanger Rate", 0.05f, 8.0f, 0.25f, Unit::Rate, 0.4f);
    addF (pid::fln_depth, "Flanger Depth", 0.0f, 1.0f, 0.6f, Unit::Pct);
    addF (pid::fln_fb, "Flanger Feedback", -0.95f, 0.95f, 0.5f, Unit::Pct);
    addF (pid::fln_mix, "Flanger Mix", 0.0f, 1.0f, 0.5f, Unit::Pct);

    addB (pid::cho_on, "Chorus On", false);
    addF (pid::cho_rate, "Chorus Rate", 0.05f, 5.0f, 0.6f, Unit::Rate, 0.4f);
    addF (pid::cho_depth, "Chorus Depth", 0.0f, 1.0f, 0.5f, Unit::Pct);
    addF (pid::cho_mix, "Chorus Mix", 0.0f, 1.0f, 0.5f, Unit::Pct);

    addB (pid::eq_on, "EQ On", false);
    addF (pid::eq_low, "EQ Low", -12.0f, 12.0f, 0.0f, Unit::Db);
    addF (pid::eq_mid, "EQ Mid", -12.0f, 12.0f, 0.0f, Unit::Db);
    addF (pid::eq_midf, "EQ Mid Freq", 200.0f, 8000.0f, 1000.0f, Unit::Hz, 0.4f);
    addF (pid::eq_high, "EQ High", -12.0f, 12.0f, 0.0f, Unit::Db);

    addB (pid::cmp_on, "Comp On", false);
    addF (pid::cmp_thr, "Comp Threshold", -60.0f, 0.0f, -18.0f, Unit::Db);
    addF (pid::cmp_ratio, "Comp Ratio", 1.0f, 20.0f, 4.0f, Unit::Ratio, 0.5f);
    addF (pid::cmp_atk, "Comp Attack", 0.1f, 100.0f, 10.0f, Unit::Ms, 0.4f);
    addF (pid::cmp_rel, "Comp Release", 10.0f, 1000.0f, 120.0f, Unit::Ms, 0.4f);
    addF (pid::cmp_gain, "Comp Makeup", 0.0f, 24.0f, 0.0f, Unit::Db);
    addF (pid::cmp_mix, "Comp Mix", 0.0f, 1.0f, 1.0f, Unit::Pct);

    addB (pid::dly_on, "Delay On", false);
    addF (pid::dly_time, "Delay Time", 20.0f, 2000.0f, 350.0f, Unit::Ms, 0.5f);
    addC (pid::dly_sync, "Delay Sync", { "Free", "1/16", "1/8", "1/8.", "1/4", "1/4.", "1/2" }, 0);
    addF (pid::dly_fb, "Delay Feedback", 0.0f, 0.95f, 0.4f, Unit::Pct);
    addF (pid::dly_tone, "Delay Tone", 0.0f, 1.0f, 0.6f, Unit::Pct);
    addB (pid::dly_pp, "Delay Ping-Pong", true);
    addF (pid::dly_mix, "Delay Mix", 0.0f, 1.0f, 0.3f, Unit::Pct);

    addB (pid::rev_on, "Reverb On", false);
    addF (pid::rev_size, "Reverb Size", 0.0f, 1.0f, 0.6f, Unit::Pct);
    addF (pid::rev_damp, "Reverb Damping", 0.0f, 1.0f, 0.4f, Unit::Pct);
    addF (pid::rev_width, "Reverb Width", 0.0f, 1.0f, 1.0f, Unit::Pct);
    addF (pid::rev_mix, "Reverb Mix", 0.0f, 1.0f, 0.25f, Unit::Pct);

    return layout;
}

//==============================================================================
WhaehProcessor::WhaehProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "WHAEH", createLayout())
{
#define X(n) raw.n = apvts.getRawParameterValue (pid::n);
    WR_PARAMS (X)
#undef X

    formatManager.registerBasicFormats(); // WAV, AIFF, FLAC, OGG and (JUCE_USE_MP3AUDIOFORMAT) MP3

    slots[0].name = "Built-in: sine > saw";
    slots[1].name = "Built-in: square > pulse";
    installTable (0, wr::Wavetable::makeDefault (0));
    installTable (1, wr::Wavetable::makeDefault (1));
}

WhaehProcessor::~WhaehProcessor() = default;

void WhaehProcessor::prepareToPlay (double sampleRate, int)
{
    currentRate = sampleRate;
    engine.prepare (sampleRate);
    fx.prepare (sampleRate);
    masterGain.reset (sampleRate, 0.02);
    masterGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (raw.master->load()));
}

bool WhaehProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

//==============================================================================
void WhaehProcessor::updateEngineParams()
{
    wr::SynthParams p;
    p.posA = raw.posA->load();
    p.posB = raw.posB->load();
    p.morph = raw.morph->load();
    p.octave = raw.octave->load();
    p.fine = raw.fine->load();
    p.uniVoices = juce::roundToInt (raw.uniVoices->load());
    p.uniDetune = raw.uniDetune->load();
    p.uniSpread = raw.uniSpread->load();
    p.sub = raw.sub->load();
    p.noise = raw.noise->load();

    p.aAtk = raw.aAtk->load(); p.aDec = raw.aDec->load(); p.aSus = raw.aSus->load(); p.aRel = raw.aRel->load();
    p.fType = juce::roundToInt (raw.fType->load());
    p.fCut = raw.fCut->load(); p.fRes = raw.fRes->load(); p.fEnv = raw.fEnv->load(); p.fKey = raw.fKey->load();
    p.eAtk = raw.eAtk->load(); p.eDec = raw.eDec->load(); p.eSus = raw.eSus->load(); p.eRel = raw.eRel->load();

    p.lfo[0] = { juce::roundToInt (raw.l1Shape->load()), raw.l1Rate->load(), raw.l1Amt->load(), juce::roundToInt (raw.l1Dest->load()) };
    p.lfo[1] = { juce::roundToInt (raw.l2Shape->load()), raw.l2Rate->load(), raw.l2Amt->load(), juce::roundToInt (raw.l2Dest->load()) };
    engine.setParams (p);

    auto on = [] (std::atomic<float>* a) { return a->load() > 0.5f; };

    fx.dist.p = { on (raw.dist_on), juce::roundToInt (raw.dist_type->load()), raw.dist_drive->load(), raw.dist_tone->load(), raw.dist_mix->load() };
    fx.phaser.p = { on (raw.phs_on), raw.phs_rate->load(), raw.phs_depth->load(), raw.phs_fb->load(), raw.phs_mix->load() };
    fx.flanger.p = { on (raw.fln_on), raw.fln_rate->load(), raw.fln_depth->load(), raw.fln_fb->load(), raw.fln_mix->load() };
    fx.chorus.p = { on (raw.cho_on), raw.cho_rate->load(), raw.cho_depth->load(), raw.cho_mix->load() };
    fx.eq.p = { on (raw.eq_on), raw.eq_low->load(), raw.eq_mid->load(), raw.eq_midf->load(), raw.eq_high->load() };
    fx.comp.p = { on (raw.cmp_on), raw.cmp_thr->load(), raw.cmp_ratio->load(), raw.cmp_atk->load(), raw.cmp_rel->load(), raw.cmp_gain->load(), raw.cmp_mix->load() };
    fx.delay.p = { on (raw.dly_on), raw.dly_time->load(), juce::roundToInt (raw.dly_sync->load()), raw.dly_fb->load(), raw.dly_tone->load(), on (raw.dly_pp), raw.dly_mix->load() };
    fx.reverb.p = { on (raw.rev_on), raw.rev_size->load(), raw.rev_damp->load(), raw.rev_width->load(), raw.rev_mix->load() };

    masterGain.setTargetValue (juce::Decibels::decibelsToGain (raw.master->load(), -60.0f));
}

void WhaehProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
        engine.noteOn (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())
        engine.noteOff (m.getNoteNumber());
    else if (m.isAllNotesOff() || m.isAllSoundOff())
        engine.allNotesOff();
    else if (m.isPitchWheel())
        engine.pitchBend ((float) (m.getPitchWheelValue() - 8192) / 8192.0f);
    else if (m.isControllerOfType (64))
        engine.setSustain (m.getControllerValue() >= 64);
}

void WhaehProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    buffer.clear();
    if (buffer.getNumChannels() < 2 || numSamples == 0)
        return;

    engine.setTables (live[0].load (std::memory_order_acquire), live[1].load (std::memory_order_acquire));
    updateEngineParams();

    double bpm = 120.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm())
                bpm = *b;

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);

    int cursor = 0;
    for (const auto meta : midi)
    {
        const int t = juce::jlimit (cursor, numSamples, meta.samplePosition);
        if (t > cursor)
        {
            engine.render (L + cursor, R + cursor, t - cursor);
            cursor = t;
        }
        handleMidi (meta.getMessage());
    }
    if (cursor < numSamples)
        engine.render (L + cursor, R + cursor, numSamples - cursor);

    fx.process (L, R, numSamples, bpm);

    for (int i = 0; i < numSamples; ++i)
    {
        const float g = masterGain.getNextValue();
        L[i] = wr::softClip (L[i] * g);
        R[i] = wr::softClip (R[i] * g);
    }
}

//==============================================================================
void WhaehProcessor::installTable (int slot, std::shared_ptr<wr::Wavetable> table)
{
    const juce::ScopedLock sl (tableLock);

    // The audio thread may still be reading the previous table: keep it alive for a while.
    if (slots[slot].table != nullptr)
        retired.push_back ({ slots[slot].table, juce::Time::getMillisecondCounter() });

    slots[slot].table = std::move (table);
    live[slot].store (slots[slot].table.get(), std::memory_order_release);

    const auto now = juce::Time::getMillisecondCounter();
    retired.erase (std::remove_if (retired.begin(), retired.end(),
                                   [now] (const Retired& r) { return now - r.when > 3000u; }),
                   retired.end());

    ++tableVersion;
}

bool WhaehProcessor::loadSample (int slot, const juce::File& file)
{
    if (slot < 0 || slot > 1)
        return false;

    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
    if (reader == nullptr || reader->numChannels == 0)
        return false;

    const juce::int64 maxSamples = (juce::int64) (reader->sampleRate * 60.0); // 60 s is plenty
    const int n = (int) juce::jmin (reader->lengthInSamples, maxSamples);
    if (n < 64)
        return false;

    juce::AudioBuffer<float> buf ((int) reader->numChannels, n);
    if (! reader->read (&buf, 0, n, 0, true, true))
        return false;

    std::vector<float> mono ((size_t) n, 0.0f);
    const float inv = 1.0f / (float) buf.getNumChannels();
    for (int ch = 0; ch < buf.getNumChannels(); ++ch)
    {
        const float* src = buf.getReadPointer (ch);
        for (int i = 0; i < n; ++i)
            mono[(size_t) i] += src[i] * inv;
    }

    auto table = wr::Wavetable::fromAudio (mono, reader->sampleRate, (wr::SliceMode) sliceMode.load());
    if (table == nullptr)
        return false; // silence

    {
        const juce::ScopedLock sl (tableLock);
        slots[slot].mono = std::move (mono);
        slots[slot].rate = reader->sampleRate;
        slots[slot].path = file.getFullPathName();
        slots[slot].name = file.getFileName();
    }
    installTable (slot, std::move (table));
    return true;
}

void WhaehProcessor::rebuildSlot (int slot)
{
    std::vector<float> mono;
    double rate;
    {
        const juce::ScopedLock sl (tableLock);
        mono = slots[slot].mono;
        rate = slots[slot].rate;
    }
    if (mono.empty())
        return; // built-in table, nothing to re-slice

    if (auto t = wr::Wavetable::fromAudio (mono, rate, (wr::SliceMode) sliceMode.load()))
        installTable (slot, std::move (t));
}

void WhaehProcessor::setSliceMode (int mode)
{
    mode = juce::jlimit (0, 1, mode);
    if (sliceMode.exchange (mode) != mode)
    {
        rebuildSlot (0);
        rebuildSlot (1);
    }
}

juce::String WhaehProcessor::getSampleName (int slot) const
{
    const juce::ScopedLock sl (tableLock);
    return slots[slot].name;
}

std::shared_ptr<const wr::Wavetable> WhaehProcessor::getTable (int slot) const
{
    const juce::ScopedLock sl (tableLock);
    return slots[slot].table;
}

//==============================================================================
void WhaehProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    {
        const juce::ScopedLock sl (tableLock);
        state.setProperty ("samplePathA", slots[0].path, nullptr);
        state.setProperty ("samplePathB", slots[1].path, nullptr);
    }
    state.setProperty ("sliceMode", sliceMode.load(), nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void WhaehProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto vt = juce::ValueTree::fromXml (*xml);
    sliceMode.store (juce::jlimit (0, 1, (int) vt.getProperty ("sliceMode", 1)));
    apvts.replaceState (vt);

    const char* keys[2] = { "samplePathA", "samplePathB" };
    for (int slot = 0; slot < 2; ++slot)
    {
        const juce::String path = vt.getProperty (keys[slot]).toString();
        if (path.isEmpty())
            continue;

        const juce::File f (path);
        if (! (f.existsAsFile() && loadSample (slot, f)))
        {
            const juce::ScopedLock sl (tableLock);
            slots[slot].name = "(missing) " + f.getFileName();
            slots[slot].path = path; // keep the path, so it is not lost on the next save
            ++tableVersion;
        }
    }
}

juce::AudioProcessorEditor* WhaehProcessor::createEditor()
{
    return new WhaehEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new WhaehProcessor();
}
