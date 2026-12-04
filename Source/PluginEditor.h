#pragma once
#include <memory>
#include <vector>
#include "PluginProcessor.h"
#include "UiKit.h"

// =============================================================================
//  3D wavetable view: all frames stacked, current position highlighted
// =============================================================================
class WaveView : public juce::Component, private juce::Timer
{
public:
    WaveView (WhaehProcessor& p, int slotIndex, juce::Colour accentColour);
    ~WaveView() override { stopTimer(); }
    void paint (juce::Graphics& g) override;

private:
    void timerCallback() override;
    void rebuild();

    WhaehProcessor& proc;
    int slot;
    juce::Colour accent;
    std::atomic<float>* posParam = nullptr;

    static constexpr int kPts = 160;
    std::vector<float> lines; // kNumFrames * kPts
    int lastVersion = -1;
    float lastPos = -1.0f;
};

// =============================================================================
//  Envelope curves (amp + filter), shape preview only
// =============================================================================
class EnvView : public juce::Component, private juce::Timer
{
public:
    explicit EnvView (juce::AudioProcessorValueTreeState& s);
    ~EnvView() override { stopTimer(); }
    void paint (juce::Graphics& g) override;

private:
    void timerCallback() override;
    juce::Path makeCurve (float a, float d, float sus, float r, juce::Rectangle<float> area, float tMax) const;

    juce::AudioProcessorValueTreeState& apvts;
    float cache[8] = {};
};

// =============================================================================
//  Morph bar: shows the A <-> B balance
// =============================================================================
class MorphBar : public juce::Component
{
public:
    void setValue (float v) { if (std::abs (v - value) > 1e-4f) { value = v; repaint(); } }
    void paint (juce::Graphics& g) override;

private:
    float value = 0.0f;
};

// =============================================================================
//  One FX module: title, on/off switch and a body that dims when bypassed
// =============================================================================
class FxModule : public Panel
{
public:
    FxModule (juce::AudioProcessorValueTreeState& s, juce::String title, const char* onId);

    void updateDim();

    Component body;
    std::unique_ptr<Switch> power;

private:
    std::atomic<float>* onParam = nullptr;
    bool lastOn = true;
};

// =============================================================================
class WhaehEditor : public juce::AudioProcessorEditor,
                    public juce::FileDragAndDropTarget,
                    private juce::Timer
{
public:
    explicit WhaehEditor (WhaehProcessor&);
    ~WhaehEditor() override;

    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (ui::bg); }

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;
    void fileDragEnter (const juce::StringArray&, int x, int) override { dragSlot = slotAt (x); repaint(); }
    void fileDragMove (const juce::StringArray&, int x, int) override { const int s = slotAt (x); if (s != dragSlot) { dragSlot = s; repaint(); } }
    void fileDragExit (const juce::StringArray&) override { dragSlot = -1; repaint(); }
    void paintOverChildren (juce::Graphics& g) override;

private:
    static constexpr int W = 1160, H = 800;

    struct Content : public juce::Component { void paint (juce::Graphics& g) override; };

    void timerCallback() override;
    void chooseFile (int slot);
    void loadInto (int slot, const juce::File& f);
    int slotAt (int x) const { return x < getWidth() / 2 ? 0 : 1; }

    template <class C, class... Args>
    C* make (Component& parent, juce::Rectangle<int> bounds, Args&&... args)
    {
        auto c = std::make_unique<C> (std::forward<Args> (args)...);
        c->setBounds (bounds);
        parent.addAndMakeVisible (*c);
        auto* raw = c.get();
        owned.push_back (std::move (c));
        return raw;
    }

    Knob* knob (Component& parent, int x, int y, const char* id, const char* label, juce::Colour c, bool mini = false)
    {
        return make<Knob> (parent, { x, y, Knob::widthFor (mini), Knob::heightFor (mini) }, proc.apvts, id, label, c, mini);
    }

    WhaehProcessor& proc;
    WhaehLookAndFeel laf;
    Content content;
    std::vector<std::unique_ptr<juce::Component>> owned;

    Panel* oscPanel[2] = { nullptr, nullptr };
    juce::Label nameLabel[2];
    juce::TextButton loadButton[2];
    MorphBar* morphBar = nullptr;
    std::vector<FxModule*> fxModules;
    juce::ComboBox sliceCombo;
    std::unique_ptr<juce::FileChooser> chooser;

    std::atomic<float>* morphParam = nullptr;
    int lastVersion = -1;
    int dragSlot = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WhaehEditor)
};
