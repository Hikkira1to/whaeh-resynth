#pragma once
#include <atomic>
#include <memory>
#include <vector>
#include <juce_audio_utils/juce_audio_utils.h>
#include "Dsp/Effects.h"
#include "Dsp/Engine.h"
#include "Params.h"

class WhaehProcessor : public juce::AudioProcessor
{
public:
    WhaehProcessor();
    ~WhaehProcessor() override;

    // --- AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Whaeh Resynth"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // --- sample / wavetable handling (message thread)
    // slot 0 = oscillator A, slot 1 = oscillator B
    bool loadSample (int slot, const juce::File& file);
    juce::String getSampleName (int slot) const;
    std::shared_ptr<const wr::Wavetable> getTable (int slot) const;
    int getTableVersion() const { return tableVersion.load(); }
    int getSliceMode() const { return sliceMode.load(); }
    void setSliceMode (int mode);

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    struct RawParams
    {
#define X(n) std::atomic<float>* n = nullptr;
        WR_PARAMS (X)
#undef X
    } raw;

    void updateEngineParams();
    void handleMidi (const juce::MidiMessage& m);
    void rebuildSlot (int slot);
    void installTable (int slot, std::shared_ptr<wr::Wavetable> table);

    struct Slot
    {
        std::shared_ptr<wr::Wavetable> table;
        std::vector<float> mono;   // decoded source, kept so slice mode can be changed later
        double rate = 44100.0;
        juce::String path, name;
    };
    struct Retired
    {
        std::shared_ptr<wr::Wavetable> table;
        juce::uint32 when = 0;
    };

    mutable juce::CriticalSection tableLock; // only ever taken on non-realtime threads
    Slot slots[2];
    std::vector<Retired> retired;
    std::atomic<const wr::Wavetable*> live[2] { nullptr, nullptr };
    std::atomic<int> tableVersion { 0 };
    std::atomic<int> sliceMode { 1 };

    juce::AudioFormatManager formatManager;

    wr::SynthEngine engine;
    wr::FxChain fx;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> masterGain;
    double currentRate = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WhaehProcessor)
};
