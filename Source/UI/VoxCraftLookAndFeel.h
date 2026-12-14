#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <cmath>

namespace voxcraft::ui
{

namespace palette
{
    inline const juce::Colour bgDark      = juce::Colour(0xFF0C0F16);
    inline const juce::Colour bgPanel     = juce::Colour(0xFF141923);
    inline const juce::Colour bgCard      = juce::Colour(0xFF1B2230);
    inline const juce::Colour bgInput     = juce::Colour(0xFF10141D);
    inline const juce::Colour border      = juce::Colour(0xFF283244);
    inline const juce::Colour borderLight = juce::Colour(0xFF3A475E);

    inline const juce::Colour textMain    = juce::Colour(0xFFF1F5F9);
    inline const juce::Colour textMuted   = juce::Colour(0xFF94A3B8);
    inline const juce::Colour textDim     = juce::Colour(0xFF64748B);

    inline const juce::Colour accentAI    = juce::Colour(0xFF34D399);
    inline const juce::Colour accentTune  = juce::Colour(0xFF38BDF8);
    inline const juce::Colour accentClean = juce::Colour(0xFF2DD4BF);
    inline const juce::Colour accentTone  = juce::Colour(0xFFFBBF24);
    inline const juce::Colour accentDyn   = juce::Colour(0xFFFB923C);
    inline const juce::Colour accentSpace = juce::Colour(0xFFA78BFA);
    inline const juce::Colour accentFx    = juce::Colour(0xFFF472B6);
    inline const juce::Colour danger      = juce::Colour(0xFFF87171);
}

inline juce::Font makeFont(float height, bool bold = false)
{
    return juce::Font(juce::FontOptions(height, bold ? juce::Font::bold : juce::Font::plain));
}

class VoxCraftLookAndFeel : public juce::LookAndFeel_V4
{
public:
    VoxCraftLookAndFeel()
    {
        setColour(juce::ResizableWindow::backgroundColourId, palette::bgDark);
        setColour(juce::Label::textColourId, palette::textMain);
        setColour(juce::TextEditor::backgroundColourId, palette::bgInput);
        setColour(juce::TextEditor::textColourId, palette::textMain);
        setColour(juce::TextEditor::outlineColourId, palette::border);
        setColour(juce::TextEditor::focusedOutlineColourId, palette::accentTune);
        setColour(juce::ComboBox::backgroundColourId, palette::bgCard);
        setColour(juce::ComboBox::textColourId, palette::textMain);
        setColour(juce::ComboBox::outlineColourId, palette::border);
        setColour(juce::ComboBox::arrowColourId, palette::textMuted);
        setColour(juce::PopupMenu::backgroundColourId, palette::bgPanel);
        setColour(juce::PopupMenu::textColourId, palette::textMain);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, palette::accentTune.withAlpha(0.28f));
        setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour(juce::TextButton::buttonColourId, palette::bgCard);
        setColour(juce::TextButton::buttonOnColourId, palette::accentTune.withAlpha(0.25f));
        setColour(juce::TextButton::textColourOffId, palette::textMain);
        setColour(juce::TextButton::textColourOnId, palette::textMain);
        setColour(juce::Slider::textBoxTextColourId, palette::textMain);
        setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPosProportional, float rotaryStartAngle,
                          float rotaryEndAngle, juce::Slider& slider) override
    {
        const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                                   static_cast<float>(width), static_cast<float>(height)).reduced(4.0f);
        const float radius = std::min(bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const float cx = bounds.getCentreX();
        const float cy = bounds.getCentreY();
        const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

        auto accent = slider.findColour(juce::Slider::rotarySliderFillColourId);
        if (accent.isTransparent())
            accent = palette::accentTune;

        if (! slider.isEnabled())
            accent = palette::textDim;

        // Track arc
        const float arcR = radius - 3.0f;
        juce::Path bgArc;
        bgArc.addCentredArc(cx, cy, arcR, arcR, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour(palette::border);
        g.strokePath(bgArc, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Active value arc (bipolar center support if property set)
        const bool bipolar = static_cast<bool>(slider.getProperties().getWithDefault("bipolar", false));
        const float startA = bipolar ? (rotaryStartAngle + 0.5f * (rotaryEndAngle - rotaryStartAngle)) : rotaryStartAngle;
        if (std::abs(angle - startA) > 0.01f)
        {
            juce::Path valArc;
            valArc.addCentredArc(cx, cy, arcR, arcR, 0.0f, std::min(startA, angle), std::max(startA, angle), true);
            g.setColour(accent.withAlpha(0.28f));
            g.strokePath(valArc, juce::PathStrokeType(6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(accent);
            g.strokePath(valArc, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Knob cap
        const float capR = std::max(8.0f, arcR - 6.5f);
        juce::ColourGradient grad(palette::bgCard.brighter(0.14f), cx, cy - capR,
                                  palette::bgDark.brighter(0.05f), cx, cy + capR, false);
        g.setGradientFill(grad);
        g.fillEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);

        g.setColour(palette::borderLight);
        g.drawEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 1.1f);

        // Pointer tick
        const float pLen = capR * 0.72f;
        const float pStart = capR * 0.22f;
        const float sinA = std::sin(angle);
        const float cosA = -std::cos(angle);
        g.setColour(slider.isEnabled() ? juce::Colours::white : palette::textDim);
        g.drawLine(cx + sinA * pStart, cy + cosA * pStart,
                   cx + sinA * pLen, cy + cosA * pLen, 2.2f);
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override
    {
        auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
        auto base = backgroundColour;

        if (button.getToggleState())
        {
            auto onCol = button.findColour(juce::TextButton::buttonOnColourId);
            base = onCol.isTransparent() ? palette::accentTune.withAlpha(0.28f) : onCol;
        }
        if (shouldDrawButtonAsDown)
            base = base.brighter(0.18f);
        else if (shouldDrawButtonAsHighlighted)
            base = base.brighter(0.09f);

        g.setColour(base);
        g.fillRoundedRectangle(bounds, 6.0f);

        g.setColour(button.getToggleState() ? palette::accentTune.withAlpha(0.65f) : palette::border);
        g.drawRoundedRectangle(bounds, 6.0f, 1.0f);
    }

    void drawComboBox(juce::Graphics& g, int width, int height, bool,
                      int, int, int, int, juce::ComboBox& box) override
    {
        auto bounds = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)).reduced(0.5f);
        g.setColour(box.findColour(juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle(bounds, 6.0f);
        g.setColour(box.hasKeyboardFocus(false) ? palette::accentTune : palette::border);
        g.drawRoundedRectangle(bounds, 6.0f, 1.0f);

        // Down arrow
        const float ax = static_cast<float>(width) - 14.0f;
        const float ay = static_cast<float>(height) * 0.5f - 2.0f;
        juce::Path arrow;
        arrow.addTriangle(ax - 4.0f, ay, ax + 4.0f, ay, ax, ay + 4.5f);
        g.setColour(palette::textMuted);
        g.fillPath(arrow);
    }
};

// Reusable labeled rotary knob wired to APVTS
class LabeledKnob : public juce::Component
{
public:
    LabeledKnob(juce::AudioProcessorValueTreeState& apvts,
                const char* paramId,
                const juce::String& labelText,
                juce::Colour accentColour,
                const juce::String& suffix = {},
                bool bipolar = false)
        : title(labelText)
    {
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 64, 16);
        slider.setColour(juce::Slider::rotarySliderFillColourId, accentColour);
        slider.setTextValueSuffix(suffix);
        slider.getProperties().set("bipolar", bipolar);
        addAndMakeVisible(slider);

        label.setText(title, juce::dontSendNotification);
        label.setFont(makeFont(11.5f, true));
        label.setColour(juce::Label::textColourId, palette::textMuted);
        label.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(label);

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, paramId, slider);
    }

    void resized() override
    {
        auto b = getLocalBounds();
        label.setBounds(b.removeFromTop(16));
        slider.setBounds(b);
    }

    juce::Slider slider;

private:
    juce::String title;
    juce::Label label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

} // namespace voxcraft::ui
