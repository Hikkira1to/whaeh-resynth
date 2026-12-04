#pragma once
#include <memory>
#include <juce_audio_utils/juce_audio_utils.h>

// =============================================================================
//  Look & feel: dark "toy hardware" style, chunky knobs, pastel accents
// =============================================================================
namespace ui
{
inline const juce::Colour bg      { 0xff101114 };
inline const juce::Colour panel   { 0xff1a1c23 };
inline const juce::Colour panelHi { 0xff262a35 };
inline const juce::Colour outline { 0xff343948 };
inline const juce::Colour track   { 0xff2b2f3b };
inline const juce::Colour text    { 0xffeeeadf };
inline const juce::Colour dim     { 0xff8b91a1 };
inline const juce::Colour knobHi  { 0xff3a3f4e };
inline const juce::Colour knobLo  { 0xff181a21 };

inline const juce::Colour pink    { 0xffff5d8f };   // oscillator A
inline const juce::Colour teal    { 0xff3ee0c5 };   // oscillator B
inline const juce::Colour yellow  { 0xffffd23f };   // morph / master
inline const juce::Colour violet  { 0xffa78bfa };   // modulation
inline const juce::Colour orange  { 0xffff9a3c };   // fx
inline const juce::Colour sky     { 0xff58b8ff };   // filter / env

inline juce::Font bold (float h)  { return juce::Font (juce::FontOptions (h, juce::Font::bold)); }
inline juce::Font plain (float h) { return juce::Font (juce::FontOptions (h, juce::Font::plain)); }
inline juce::Font mono (float h)  { return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h, juce::Font::plain)); }
} // namespace ui

class WhaehLookAndFeel : public juce::LookAndFeel_V4
{
public:
    WhaehLookAndFeel()
    {
        setColour (juce::ComboBox::textColourId, ui::text);
        setColour (juce::ComboBox::arrowColourId, ui::dim);
        setColour (juce::PopupMenu::backgroundColourId, ui::panel);
        setColour (juce::PopupMenu::textColourId, ui::text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, ui::pink);
        setColour (juce::PopupMenu::highlightedTextColourId, ui::bg);
        setColour (juce::TextButton::buttonColourId, ui::panelHi);
        setColour (juce::TextButton::buttonOnColourId, ui::yellow);
        setColour (juce::TextButton::textColourOffId, ui::text);
        setColour (juce::TextButton::textColourOnId, ui::bg);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startA, float endA, juce::Slider& s) override
    {
        auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
        const float d = juce::jmin (b.getWidth(), b.getHeight());
        const auto c = b.getCentre();
        const float r = d * 0.5f;
        const auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);
        const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0
                             && std::abs (s.getMinimum() + s.getMaximum()) < 1e-6 * (s.getMaximum() - s.getMinimum());

        const float k = d / 54.0f; // 1.0 for the big knob, smaller for mini knobs
        const float arcR = r - 2.5f * k;
        const float thick = 4.5f * k;
        juce::PathStrokeType stroke (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

        juce::Path track;
        track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startA, endA, true);
        g.setColour (ui::track);
        g.strokePath (track, stroke);

        const float ang = startA + pos * (endA - startA);
        const float from = bipolar ? startA + 0.5f * (endA - startA) : startA;
        if (std::abs (ang - from) > 0.01f)
        {
            juce::Path val;
            val.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, juce::jmin (from, ang), juce::jmax (from, ang), true);
            g.setColour (accent.withAlpha (s.isEnabled() ? 1.0f : 0.35f));
            g.strokePath (val, stroke);
        }

        const float bodyR = r - 9.0f * k;
        juce::ColourGradient grad (ui::knobHi, c.x - bodyR * 0.4f, c.y - bodyR * 0.7f,
                                   ui::knobLo, c.x + bodyR * 0.5f, c.y + bodyR * 0.9f, false);
        g.setGradientFill (grad);
        g.fillEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);
        g.setColour (ui::outline);
        g.drawEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.0f);

        juce::Path p;
        p.addRoundedRectangle (-1.8f * k, -bodyR + 3.0f * k, 3.6f * k, bodyR * 0.5f, 1.6f * k);
        g.setColour (ui::text);
        g.fillPath (p, juce::AffineTransform::rotation (ang).translated (c.x, c.y));
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool) override
    {
        const auto r = b.getLocalBounds().toFloat();
        const bool on = b.getToggleState();
        const auto accent = b.findColour (juce::ToggleButton::tickColourId);

        const float pw = 34.0f, ph = 18.0f;
        const juce::Rectangle<float> pill (r.getX() + 1.0f, r.getCentreY() - ph * 0.5f, pw, ph);

        g.setColour (on ? accent.withAlpha (0.22f) : ui::track);
        g.fillRoundedRectangle (pill, ph * 0.5f);
        g.setColour (on ? accent : (highlighted ? ui::dim : ui::outline));
        g.drawRoundedRectangle (pill, ph * 0.5f, 1.5f);

        const float kd = ph - 6.0f;
        const float kx = on ? pill.getRight() - 3.0f - kd : pill.getX() + 3.0f;
        if (on)
        {
            g.setColour (accent.withAlpha (0.25f));
            g.fillEllipse (kx - 3.0f, pill.getCentreY() - kd * 0.5f - 3.0f, kd + 6.0f, kd + 6.0f);
        }
        g.setColour (on ? accent : ui::dim);
        g.fillEllipse (kx, pill.getCentreY() - kd * 0.5f, kd, kd);

        if (b.getButtonText().isNotEmpty())
        {
            g.setColour (on ? ui::text : ui::dim);
            g.setFont (ui::bold (11.0f));
            const int tx = (int) pill.getRight() + 8;
            g.drawText (b.getButtonText(), tx, 0, b.getWidth() - tx, b.getHeight(), juce::Justification::centredLeft);
        }
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
        g.setColour (ui::panelHi);
        g.fillRoundedRectangle (r, 7.0f);
        g.setColour (box.hasKeyboardFocus (true) ? box.findColour (juce::ComboBox::focusedOutlineColourId) : ui::outline);
        g.drawRoundedRectangle (r, 7.0f, 1.0f);

        juce::Path arrow;
        const float cy = (float) h * 0.5f;
        arrow.addTriangle ((float) w - 19.0f, cy - 2.0f, (float) w - 11.0f, cy - 2.0f, (float) w - 15.0f, cy + 3.0f);
        g.setColour (ui::dim);
        g.fillPath (arrow);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return ui::bold (12.0f); }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (9, 1, box.getWidth() - 30, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
    }

    juce::Font getPopupMenuFont() override { return ui::bold (12.5f); }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        auto fill = on ? b.findColour (juce::TextButton::buttonOnColourId) : b.findColour (juce::TextButton::buttonColourId);
        if (highlighted && ! on) fill = fill.brighter (0.12f);
        if (down) fill = fill.darker (0.15f);
        g.setColour (fill);
        g.fillRoundedRectangle (r, 9.0f);
        g.setColour (on ? fill : ui::outline);
        g.drawRoundedRectangle (r, 9.0f, 1.0f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int) override { return ui::bold (12.5f); }
};

// =============================================================================
//  Panel: rounded card with a coloured title
// =============================================================================
class Panel : public juce::Component
{
public:
    Panel (juce::String t, juce::Colour c) : title (std::move (t)), accent (c) { setInterceptsMouseClicks (false, true); }

    void setTitle (const juce::String& t) { title = t; repaint(); }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (ui::panel);
        g.fillRoundedRectangle (r, 14.0f);
        g.setColour (ui::outline);
        g.drawRoundedRectangle (r, 14.0f, 1.0f);

        if (title.isNotEmpty())
        {
            g.setColour (accent);
            g.fillEllipse (14.0f, 14.5f, 8.0f, 8.0f);
            g.setColour (ui::text);
            g.setFont (ui::bold (11.5f));
            g.drawText (title, 28, 8, getWidth() - 40, 20, juce::Justification::centredLeft);
        }
    }

private:
    juce::String title;
    juce::Colour accent;
};

// =============================================================================
//  Knob: rotary slider + name + live value text, bound to a parameter
// =============================================================================
class Knob : public juce::Component
{
public:
    static int widthFor (bool mini)  { return mini ? 58 : 66; }
    static int heightFor (bool mini) { return mini ? 66 : 90; }

    Knob (juce::AudioProcessorValueTreeState& apvts, const char* paramId, juce::String label, juce::Colour accent, bool miniSize = false)
        : name (std::move (label)), mini (miniSize)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
        slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
        slider.setMouseDragSensitivity (170);
        slider.setPopupDisplayEnabled (false, false, nullptr);
        slider.onValueChange = [this] { updateText(); };
        addAndMakeVisible (slider);

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, paramId, slider);
        setSize (widthFor (mini), heightFor (mini));
        updateText();
    }

    void resized() override
    {
        const int d = mini ? 40 : 58;
        slider.setBounds ((getWidth() - d) / 2, 0, d, d);
    }

    void paint (juce::Graphics& g) override
    {
        const int d = mini ? 40 : 58;
        const float fs = mini ? 9.5f : 10.5f;
        const int rowH = mini ? 12 : 14;
        g.setColour (ui::text);
        g.setFont (ui::bold (fs));
        g.drawText (name, 0, d + 1, getWidth(), rowH, juce::Justification::centred);
        g.setColour (ui::dim);
        g.setFont (ui::plain (fs));
        g.drawText (valueText, 0, d + 1 + rowH, getWidth(), rowH, juce::Justification::centred);
    }

    juce::Slider slider;

private:
    void updateText()
    {
        valueText = slider.getTextFromValue (slider.getValue());
        repaint();
    }

    juce::String name, valueText;
    bool mini = false;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// =============================================================================
//  Choice: small caption + combo box bound to a choice parameter
// =============================================================================
class Choice : public juce::Component
{
public:
    Choice (juce::AudioProcessorValueTreeState& apvts, const char* paramId, juce::String caption, juce::Colour accent)
        : title (std::move (caption))
    {
        if (auto* cp = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (paramId)))
            combo.addItemList (cp->choices, 1);
        combo.setColour (juce::ComboBox::focusedOutlineColourId, accent);
        addAndMakeVisible (combo);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, paramId, combo);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        if (title.isNotEmpty())
            r.removeFromTop (15);
        combo.setBounds (r.removeFromTop (26));
    }

    void paint (juce::Graphics& g) override
    {
        if (title.isEmpty())
            return;
        g.setColour (ui::dim);
        g.setFont (ui::bold (10.0f));
        g.drawText (title, 2, 0, getWidth() - 4, 14, juce::Justification::centredLeft);
    }

    juce::ComboBox combo;

private:
    juce::String title;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
};

// =============================================================================
//  Switch: LED-style toggle bound to a bool parameter
// =============================================================================
class Switch : public juce::Component
{
public:
    Switch (juce::AudioProcessorValueTreeState& apvts, const char* paramId, juce::String label, juce::Colour accent)
    {
        button.setButtonText (std::move (label));
        button.setColour (juce::ToggleButton::tickColourId, accent);
        addAndMakeVisible (button);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, paramId, button);
    }

    void resized() override { button.setBounds (getLocalBounds()); }

    juce::ToggleButton button;

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
};
