#pragma once

#include "../Parameters.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <cmath>
#include <functional>

namespace voxcraft::ui
{

namespace palette
{
    inline const juce::Colour bgDeep      = juce::Colour(0xFF070A10);
    inline const juce::Colour bgDark      = juce::Colour(0xFF0B0F18);
    inline const juce::Colour bgPanel     = juce::Colour(0xFF111724);
    inline const juce::Colour bgCard      = juce::Colour(0xFF172031);
    inline const juce::Colour bgElevated  = juce::Colour(0xFF1E293E);
    inline const juce::Colour bgInput     = juce::Colour(0xFF0D121C);
    inline const juce::Colour border      = juce::Colour(0xFF263248);
    inline const juce::Colour borderLight = juce::Colour(0xFF3A4D6E);

    inline const juce::Colour textMain    = juce::Colour(0xFFF3F6FC);
    inline const juce::Colour textMuted   = juce::Colour(0xFF9FB0C8);
    inline const juce::Colour textDim     = juce::Colour(0xFF647692);

    inline const juce::Colour accentAI    = juce::Colour(0xFF10D996);
    inline const juce::Colour accentTune  = juce::Colour(0xFF38BDF8);
    inline const juce::Colour accentClean = juce::Colour(0xFF2DD4BF);
    inline const juce::Colour accentTone  = juce::Colour(0xFFFBBF24);
    inline const juce::Colour accentDyn   = juce::Colour(0xFFFB923C);
    inline const juce::Colour accentSpace = juce::Colour(0xFFA78BFA);
    inline const juce::Colour accentFx    = juce::Colour(0xFFF472B6);
    inline const juce::Colour amberWarn   = juce::Colour(0xFFF59E0B);
    inline const juce::Colour danger      = juce::Colour(0xFFF87171);
}

inline juce::Font makeFont(float height, bool bold = false)
{
    return juce::Font(juce::FontOptions(height, bold ? juce::Font::bold : juce::Font::plain));
}

inline void drawGlassCard(juce::Graphics& g,
                          juce::Rectangle<float> bounds,
                          float cornerRadius,
                          juce::Colour accentTint,
                          bool highlighted = false)
{
    juce::ColourGradient grad(
        highlighted ? palette::bgElevated.interpolatedWith(accentTint, 0.08f) : palette::bgPanel.brighter(0.04f),
        bounds.getX(), bounds.getY(),
        palette::bgDark.brighter(0.04f),
        bounds.getX(), bounds.getBottom(),
        false);
    g.setGradientFill(grad);
    g.fillRoundedRectangle(bounds, cornerRadius);

    // Subtle top ambient wash
    if (! accentTint.isTransparent())
    {
        juce::ColourGradient glow(
            accentTint.withAlpha(highlighted ? 0.14f : 0.05f), bounds.getCentreX(), bounds.getY(),
            juce::Colours::transparentBlack, bounds.getCentreX(), bounds.getY() + bounds.getHeight() * 0.55f,
            false);
        g.setGradientFill(glow);
        g.fillRoundedRectangle(bounds, cornerRadius);
    }

    // Bevel border
    g.setColour(highlighted ? accentTint.withAlpha(0.75f) : palette::border);
    g.drawRoundedRectangle(bounds.reduced(0.5f), cornerRadius, highlighted ? 1.5f : 1.0f);

    // Top specular glint
    g.setColour(juce::Colours::white.withAlpha(highlighted ? 0.14f : 0.06f));
    g.drawHorizontalLine(static_cast<int>(bounds.getY()) + 1,
                         bounds.getX() + cornerRadius * 0.7f,
                         bounds.getRight() - cornerRadius * 0.7f);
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
        setColour(juce::PopupMenu::highlightedBackgroundColourId, palette::accentTune.withAlpha(0.30f));
        setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour(juce::TextButton::buttonColourId, palette::bgCard);
        setColour(juce::TextButton::buttonOnColourId, palette::accentTune.withAlpha(0.28f));
        setColour(juce::TextButton::textColourOffId, palette::textMain);
        setColour(juce::TextButton::textColourOnId, palette::textMain);
        setColour(juce::Slider::textBoxTextColourId, palette::textMain);
        setColour(juce::Slider::textBoxBackgroundColourId, palette::bgInput);
        setColour(juce::Slider::textBoxOutlineColourId, palette::border.withAlpha(0.6f));
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPosProportional, float rotaryStartAngle,
                          float rotaryEndAngle, juce::Slider& slider) override
    {
        const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                                   static_cast<float>(width), static_cast<float>(height)).reduced(3.0f);
        const float radius = std::max(10.0f, std::min(bounds.getWidth(), bounds.getHeight()) * 0.5f);
        const float cx = bounds.getCentreX();
        const float cy = bounds.getCentreY();
        const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

        auto accent = slider.findColour(juce::Slider::rotarySliderFillColourId);
        if (accent.isTransparent())
            accent = palette::accentTune;
        if (! slider.isEnabled())
            accent = palette::textDim;

        const bool hovering = slider.isMouseOverOrDragging();
        const bool bipolar  = static_cast<bool>(slider.getProperties().getWithDefault("bipolar", false));
        const float startA  = bipolar ? (rotaryStartAngle + 0.5f * (rotaryEndAngle - rotaryStartAngle)) : rotaryStartAngle;

        // 1. Crisp radial hardware tick marks around outer arc
        const float tickOuterR = radius - 0.5f;
        const float tickInnerR = radius - 3.8f;
        constexpr int kNumTicks = 21;
        for (int t = 0; t < kNumTicks; ++t)
        {
            const float prop = static_cast<float>(t) / static_cast<float>(kNumTicks - 1);
            const float a = rotaryStartAngle + prop * (rotaryEndAngle - rotaryStartAngle);
            const bool lit = bipolar
                ? (a >= std::min(startA, angle) - 0.03f && a <= std::max(startA, angle) + 0.03f)
                : (a <= angle + 0.03f);

            const float sA = std::sin(a);
            const float cA = -std::cos(a);
            g.setColour(lit ? accent.withAlpha(0.9f) : palette::borderLight.withAlpha(0.45f));
            g.drawLine(cx + sA * tickInnerR, cy + cA * tickInnerR,
                       cx + sA * tickOuterR, cy + cA * tickOuterR,
                       (t % 5 == 0) ? 1.5f : 1.0f);
        }

        // 2. Recessed track arc
        const float arcR = std::max(7.0f, radius - 7.5f);
        juce::Path bgArc;
        bgArc.addCentredArc(cx, cy, arcR, arcR, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour(palette::bgInput);
        g.strokePath(bgArc, juce::PathStrokeType(4.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(palette::border);
        g.strokePath(bgArc, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // 3. Dual-layer glowing active arc
        if (std::abs(angle - startA) > 0.01f)
        {
            juce::Path valArc;
            valArc.addCentredArc(cx, cy, arcR, arcR, 0.0f, std::min(startA, angle), std::max(startA, angle), true);
            g.setColour(accent.withAlpha(hovering ? 0.34f : 0.22f));
            g.strokePath(valArc, juce::PathStrokeType(7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(hovering ? accent.brighter(0.2f) : accent);
            g.strokePath(valArc, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // 4. 3D Brushed Metallic Knob Cap with soft shadow
        const float capR = std::max(6.5f, arcR - 5.2f);
        g.setColour(juce::Colours::black.withAlpha(0.45f));
        g.fillEllipse(cx - capR + 1.0f, cy - capR + 2.5f, capR * 2.0f, capR * 2.0f);

        juce::ColourGradient capGrad(
            palette::bgElevated.brighter(hovering ? 0.28f : 0.16f), cx - capR * 0.4f, cy - capR,
            palette::bgDeep.brighter(0.08f), cx + capR * 0.4f, cy + capR,
            false);
        g.setGradientFill(capGrad);
        g.fillEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);

        g.setColour(hovering ? accent.withAlpha(0.75f) : palette::borderLight.withAlpha(0.85f));
        g.drawEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 1.1f);

        if (capR > 11.0f)
        {
            const float innerR = capR - 2.6f;
            g.setColour(juce::Colours::white.withAlpha(0.07f));
            g.drawEllipse(cx - innerR, cy - innerR, innerR * 2.0f, innerR * 2.0f, 0.8f);
        }

        // 5. Crisp Glowing Pointer Needle
        const float pLen = capR * 0.78f;
        const float pStart = capR * 0.22f;
        const float sinA = std::sin(angle);
        const float cosA = -std::cos(angle);
        if (slider.isEnabled())
        {
            g.setColour(accent.withAlpha(0.45f));
            g.drawLine(cx + sinA * pStart, cy + cosA * pStart, cx + sinA * pLen, cy + cosA * pLen, 4.2f);
        }
        g.setColour(slider.isEnabled() ? juce::Colours::white : palette::textDim);
        g.drawLine(cx + sinA * pStart, cy + cosA * pStart, cx + sinA * pLen, cy + cosA * pLen, 2.0f);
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
            base = onCol.isTransparent() ? palette::accentTune.withAlpha(0.32f) : onCol;
        }
        if (shouldDrawButtonAsDown)
            base = base.brighter(0.22f);
        else if (shouldDrawButtonAsHighlighted)
            base = base.brighter(0.11f);

        juce::ColourGradient grad(base.brighter(0.14f), bounds.getX(), bounds.getY(),
                                  base.darker(0.25f), bounds.getX(), bounds.getBottom(), false);
        g.setGradientFill(grad);
        g.fillRoundedRectangle(bounds, 7.0f);

        g.setColour(button.getToggleState()
                        ? base.brighter(0.6f).withAlpha(0.85f)
                        : (shouldDrawButtonAsHighlighted ? palette::borderLight : palette::border));
        g.drawRoundedRectangle(bounds, 7.0f, 1.0f);

        g.setColour(juce::Colours::white.withAlpha(0.08f));
        g.drawHorizontalLine(static_cast<int>(bounds.getY()) + 1, bounds.getX() + 6.0f, bounds.getRight() - 6.0f);
    }

    void drawComboBox(juce::Graphics& g, int width, int height, bool isButtonDown,
                      int, int, int, int, juce::ComboBox& box) override
    {
        auto bounds = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)).reduced(0.5f);
        auto base = box.findColour(juce::ComboBox::backgroundColourId);
        if (isButtonDown) base = base.brighter(0.15f);

        juce::ColourGradient grad(base.brighter(0.12f), 0.0f, bounds.getY(),
                                  base.darker(0.22f), 0.0f, bounds.getBottom(), false);
        g.setGradientFill(grad);
        g.fillRoundedRectangle(bounds, 7.0f);

        g.setColour(box.hasKeyboardFocus(false) ? palette::accentTune : palette::borderLight.withAlpha(0.75f));
        g.drawRoundedRectangle(bounds, 7.0f, 1.0f);

        const float ax = static_cast<float>(width) - 13.5f;
        const float ay = static_cast<float>(height) * 0.5f - 2.0f;
        juce::Path arrow;
        arrow.addTriangle(ax - 4.0f, ay, ax + 4.0f, ay, ax, ay + 4.5f);
        g.setColour(palette::textMuted);
        g.fillPath(arrow);
    }

    void drawPopupMenuBackground(juce::Graphics& g, int width, int height) override
    {
        auto r = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height));
        g.setColour(palette::bgPanel);
        g.fillRoundedRectangle(r, 6.0f);
        g.setColour(palette::borderLight);
        g.drawRoundedRectangle(r.reduced(0.5f), 6.0f, 1.0f);
    }
};

// Reusable labeled rotary knob wired to APVTS with custom formatting & pill value readout
class LabeledKnob : public juce::Component
{
public:
    LabeledKnob(juce::AudioProcessorValueTreeState& apvts,
                const char* paramId,
                const juce::String& labelText,
                juce::Colour accentColour,
                const juce::String& suffix = {},
                bool bipolar = false,
                std::function<juce::String(double)> customFormatter = {})
        : title(labelText)
    {
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 68, 17);
        slider.setColour(juce::Slider::rotarySliderFillColourId, accentColour);
        slider.setTextValueSuffix(suffix);
        slider.getProperties().set("bipolar", bipolar);
        if (customFormatter)
            slider.textFromValueFunction = std::move(customFormatter);
        addAndMakeVisible(slider);

        label.setText(title, juce::dontSendNotification);
        label.setFont(makeFont(10.8f, true));
        label.setColour(juce::Label::textColourId, palette::textMuted);
        label.setJustificationType(juce::Justification::centred);
        label.setMinimumHorizontalScale(0.75f);
        addAndMakeVisible(label);

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, paramId, slider);
        if (slider.textFromValueFunction)
            slider.updateText();
    }

    void resized() override
    {
        auto b = getLocalBounds();
        label.setBounds(b.removeFromTop(15));
        slider.setBounds(b);
    }

    juce::Slider slider;

private:
    juce::String title;
    juce::Label label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

} // namespace voxcraft::ui
