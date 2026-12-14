#pragma once

#include "../Parameters.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <functional>

namespace voxcraft::ui
{

struct ThemePalette
{
    // Hardware Chassis (Outer frame, bottom macro console, top header)
    juce::Colour chassisTop;
    juce::Colour chassisBot;
    juce::Colour chassisRim;
    juce::Colour chassisBevelDark;
    juce::Colour bezelLight;
    juce::Colour bezelDark;
    juce::Colour bezelRim;
    juce::Colour chromeLight;
    juce::Colour chromeDark;

    juce::Colour hwBtnBg;
    juce::Colour hwBtnOn;
    juce::Colour hwBtnBorder;
    juce::Colour hwTextMain;
    juce::Colour hwTextMuted;

    juce::Colour knobCapTop;
    juce::Colour knobCapBot;
    juce::Colour knobCapRim;
    juce::Colour knobPointer;
    juce::Colour talkBg;

    // OLED Monitor Interior
    juce::Colour bgDeep;
    juce::Colour bgDark;
    juce::Colour bgPanel;
    juce::Colour bgCard;
    juce::Colour bgElevated;
    juce::Colour bgInput;
    juce::Colour border;
    juce::Colour borderLight;

    juce::Colour textMain;
    juce::Colour textMuted;
    juce::Colour textDim;

    // Vivid Neon Accents
    juce::Colour accentAI;
    juce::Colour accentTune;
    juce::Colour accentClean;
    juce::Colour accentTone;
    juce::Colour accentDyn;
    juce::Colour accentSpace;
    juce::Colour accentFx;
    juce::Colour amberWarn;
    juce::Colour danger;
};

inline ThemePalette makeThemePalette(int idx)
{
    if (idx == 1) // 1. Midnight Neon Studio
    {
        return {
            juce::Colour(0xFF1A2232), juce::Colour(0xFF0D111A), juce::Colour(0xFF313E58), juce::Colour(0xFF06080D),
            juce::Colour(0xFF3E4B68), juce::Colour(0xFF1D2434), juce::Colour(0xFF5D6F96),
            juce::Colour(0xFFE6ECF7), juce::Colour(0xFF6B7B99),
            juce::Colour(0xFF232D42), juce::Colour(0xFF00D6A8), juce::Colour(0xFF425274),
            juce::Colour(0xFFF3F6FC), juce::Colour(0xFFA0B0CC),
            juce::Colour(0xFF32415E), juce::Colour(0xFF141B29), juce::Colour(0xFF5D739C), juce::Colour(0xFFFFFFFF),
            juce::Colour(0xFFFF365D),

            juce::Colour(0xFF060912), juce::Colour(0xFF0B101D), juce::Colour(0xFF121A2C),
            juce::Colour(0xFF182339), juce::Colour(0xFF202E4A), juce::Colour(0xFF0B111E),
            juce::Colour(0xFF283652), juce::Colour(0xFF3F547D),
            juce::Colour(0xFFF4F8FF), juce::Colour(0xFFA8B9D6), juce::Colour(0xFF677B9B),

            juce::Colour(0xFF00F0B5), juce::Colour(0xFF38E2FF), juce::Colour(0xFF2EE6B8),
            juce::Colour(0xFFFFCA3A), juce::Colour(0xFFFF8C42), juce::Colour(0xFFB58BFF),
            juce::Colour(0xFFFF4D94), juce::Colour(0xFFFFB800), juce::Colour(0xFFFF4764)
        };
    }

    if (idx == 2) // 2. Sunset Analog Gold
    {
        return {
            juce::Colour(0xFF2C1B1E), juce::Colour(0xFF160C0E), juce::Colour(0xFF613E3A), juce::Colour(0xFF0C0506),
            juce::Colour(0xFF9C725A), juce::Colour(0xFF4D3128), juce::Colour(0xFFD6A989),
            juce::Colour(0xFFFBE6D0), juce::Colour(0xFF9C725E),
            juce::Colour(0xFF3A2424), juce::Colour(0xFFFF9E44), juce::Colour(0xFF7D534B),
            juce::Colour(0xFFFFEFE0), juce::Colour(0xFFD1B3A4),
            juce::Colour(0xFF704C42), juce::Colour(0xFF2D1B18), juce::Colour(0xFFB5826F), juce::Colour(0xFFFFF2DB),
            juce::Colour(0xFFFF385C),

            juce::Colour(0xFF12070E), juce::Colour(0xFF190B14), juce::Colour(0xFF24111D),
            juce::Colour(0xFF2F1726), juce::Colour(0xFF3D2032), juce::Colour(0xFF160911),
            juce::Colour(0xFF4B283C), juce::Colour(0xFF73405E),
            juce::Colour(0xFFFFF4EC), juce::Colour(0xFFD6B5C6), juce::Colour(0xFF916E82),

            juce::Colour(0xFF1CE8B5), juce::Colour(0xFF56E3FF), juce::Colour(0xFF3CE3BA),
            juce::Colour(0xFFFFCE4B), juce::Colour(0xFFFF8642), juce::Colour(0xFFC596FF),
            juce::Colour(0xFFFF5595), juce::Colour(0xFFFFBA2B), juce::Colour(0xFFFF4567)
        };
    }

    // 0. Default: Boutique Neon Cream (Warm Cream-Gold Hardware + Brushed Brass Bezel + Velvet-Plum OLED + Vivid Neon Cyan/Mint)
    return {
        juce::Colour(0xFFF3E2C1), juce::Colour(0xFFD8BC90), juce::Colour(0xFFB59668), juce::Colour(0xFF8C6E45),
        juce::Colour(0xFFDEC59A), juce::Colour(0xFF856A48), juce::Colour(0xFFFDF0D5),
        juce::Colour(0xFFF4EFE6), juce::Colour(0xFF7C7062),
        juce::Colour(0xFFFAF0DC), juce::Colour(0xFF00D6B2), juce::Colour(0xFFB59668),
        juce::Colour(0xFF2B1910), juce::Colour(0xFF6D5441),
        juce::Colour(0xFFFFF4DA), juce::Colour(0xFFD4B27D), juce::Colour(0xFF9F7E4E), juce::Colour(0xFF24120A),
        juce::Colour(0xFFFF365D),

        juce::Colour(0xFF130512), juce::Colour(0xFF1B0819), juce::Colour(0xFF250B22),
        juce::Colour(0xFF30102C), juce::Colour(0xFF3D1638), juce::Colour(0xFF160615),
        juce::Colour(0xFF491D42), juce::Colour(0xFF733269),
        juce::Colour(0xFFFDF9FF), juce::Colour(0xFFD3BAD7), juce::Colour(0xFF937398),

        juce::Colour(0xFF00F0C8), juce::Colour(0xFF42EBFF), juce::Colour(0xFF2AE8B8),
        juce::Colour(0xFFFFCB47), juce::Colour(0xFFFF8F3F), juce::Colour(0xFFC096FF),
        juce::Colour(0xFFFF5498), juce::Colour(0xFFFFBE19), juce::Colour(0xFFFF3F62)
    };
}

inline std::atomic<int>& activeThemeStorage()
{
    static std::atomic<int> idx { 0 };
    return idx;
}

inline void setActiveTheme(int idx) noexcept
{
    activeThemeStorage().store(std::clamp(idx, 0, 2), std::memory_order_relaxed);
}

inline int getActiveThemeIndex() noexcept
{
    return activeThemeStorage().load(std::memory_order_relaxed);
}

inline ThemePalette currentTheme()
{
    return makeThemePalette(getActiveThemeIndex());
}

inline juce::Font makeFont(float height, bool bold = false, bool italic = false)
{
    int flags = bold ? juce::Font::bold : juce::Font::plain;
    if (italic) flags |= juce::Font::italic;
    return juce::Font(juce::FontOptions(height, flags));
}

inline void drawGlassCard(juce::Graphics& g,
                          juce::Rectangle<float> bounds,
                          float cornerRadius,
                          juce::Colour accentTint,
                          bool highlighted = false)
{
    const auto th = currentTheme();

    // Soft cast shadow behind OLED card
    g.setColour(juce::Colours::black.withAlpha(0.26f));
    g.fillRoundedRectangle(bounds.translated(0.0f, 2.2f), cornerRadius + 1.0f);

    juce::ColourGradient grad(
        highlighted ? th.bgElevated.interpolatedWith(accentTint, 0.12f) : th.bgPanel.brighter(0.06f),
        bounds.getX(), bounds.getY(),
        th.bgDeep.brighter(0.04f),
        bounds.getX(), bounds.getBottom(),
        false);
    g.setGradientFill(grad);
    g.fillRoundedRectangle(bounds, cornerRadius);

    if (! accentTint.isTransparent())
    {
        juce::ColourGradient glow(
            accentTint.withAlpha(highlighted ? 0.19f : 0.08f), bounds.getCentreX(), bounds.getY(),
            juce::Colours::transparentBlack, bounds.getCentreX(), bounds.getY() + bounds.getHeight() * 0.62f,
            false);
        g.setGradientFill(glow);
        g.fillRoundedRectangle(bounds, cornerRadius);
    }

    g.setColour(highlighted ? accentTint.withAlpha(0.86f) : th.borderLight.withAlpha(0.75f));
    g.drawRoundedRectangle(bounds.reduced(0.5f), cornerRadius, highlighted ? 1.6f : 1.05f);

    g.setColour(juce::Colours::white.withAlpha(highlighted ? 0.18f : 0.08f));
    g.drawHorizontalLine(static_cast<int>(bounds.getY()) + 1,
                         bounds.getX() + cornerRadius * 0.6f,
                         bounds.getRight() - cornerRadius * 0.6f);
}

inline void drawScrewHead(juce::Graphics& g, float cx, float cy, float r)
{
    const auto th = currentTheme();
    g.setColour(th.bezelDark.darker(0.38f));
    g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);
    juce::ColourGradient sGrad(th.bezelRim, cx - r * 0.5f, cy - r * 0.5f,
                               th.bezelDark, cx + r * 0.5f, cy + r * 0.5f, false);
    g.setGradientFill(sGrad);
    g.fillEllipse(cx - r * 0.85f, cy - r * 0.85f, r * 1.7f, r * 1.7f);
    g.setColour(th.bezelDark.darker(0.58f));
    g.drawLine(cx - r * 0.45f, cy - r * 0.25f, cx + r * 0.45f, cy + r * 0.25f, 1.3f);
}

inline void drawScreenBezel(juce::Graphics& g, juce::Rectangle<float> outerBounds, juce::Rectangle<float> innerBounds)
{
    const auto th = currentTheme();
    g.setColour(juce::Colours::black.withAlpha(0.32f));
    g.fillRoundedRectangle(outerBounds.translated(0.0f, 3.6f), 19.0f);

    juce::ColourGradient rimGrad(th.bezelLight, outerBounds.getX(), outerBounds.getY(),
                                 th.bezelDark, outerBounds.getRight(), outerBounds.getBottom(), true);
    g.setGradientFill(rimGrad);
    g.fillRoundedRectangle(outerBounds, 18.0f);

    g.setColour(th.bezelRim.withAlpha(0.78f));
    g.drawRoundedRectangle(outerBounds.reduced(0.8f), 18.0f, 1.5f);

    g.setColour(th.bezelDark.darker(0.50f));
    g.drawRoundedRectangle(innerBounds.expanded(1.8f), 14.0f, 2.4f);

    const float inset = 10.0f;
    drawScrewHead(g, outerBounds.getX() + inset, outerBounds.getY() + inset, 4.3f);
    drawScrewHead(g, outerBounds.getRight() - inset, outerBounds.getY() + inset, 4.3f);
    drawScrewHead(g, outerBounds.getX() + inset, outerBounds.getBottom() - inset, 4.3f);
    drawScrewHead(g, outerBounds.getRight() - inset, outerBounds.getBottom() - inset, 4.3f);
}

inline void drawGrabHandle(juce::Graphics& g, juce::Rectangle<float> r)
{
    const auto th = currentTheme();
    g.setColour(juce::Colours::black.withAlpha(0.30f));
    g.fillRoundedRectangle(r.translated(1.8f, 3.0f), 8.5f);

    juce::Path p;
    const float thick = 8.5f;
    p.startNewSubPath(r.getX(), r.getY() + 6.0f);
    p.lineTo(r.getCentreX(), r.getY() + 6.0f);
    p.cubicTo(r.getRight(), r.getY() + 6.0f, r.getRight(), r.getBottom() - 6.0f, r.getCentreX(), r.getBottom() - 6.0f);
    p.lineTo(r.getX(), r.getBottom() - 6.0f);

    juce::ColourGradient barG(th.chromeLight, r.getX(), r.getY(), th.chromeDark, r.getRight(), r.getBottom(), false);
    g.setGradientFill(barG);
    g.strokePath(p, juce::PathStrokeType(thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setColour(juce::Colours::white.withAlpha(0.52f));
    g.strokePath(p, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

class VoxCraftLookAndFeel : public juce::LookAndFeel_V4
{
public:
    VoxCraftLookAndFeel()
    {
        syncThemeColours();
    }

    void syncThemeColours()
    {
        const auto th = currentTheme();
        setColour(juce::ResizableWindow::backgroundColourId, th.chassisTop);
        setColour(juce::Label::textColourId, th.textMain);
        setColour(juce::TextEditor::backgroundColourId, th.bgInput);
        setColour(juce::TextEditor::textColourId, th.textMain);
        setColour(juce::TextEditor::outlineColourId, th.border);
        setColour(juce::TextEditor::focusedOutlineColourId, th.accentTune);
        setColour(juce::ComboBox::backgroundColourId, th.bgCard);
        setColour(juce::ComboBox::textColourId, th.textMain);
        setColour(juce::ComboBox::outlineColourId, th.borderLight);
        setColour(juce::ComboBox::arrowColourId, th.textMuted);
        setColour(juce::PopupMenu::backgroundColourId, th.bgPanel);
        setColour(juce::PopupMenu::textColourId, th.textMain);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, th.accentTune.withAlpha(0.34f));
        setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour(juce::TextButton::buttonColourId, th.bgCard);
        setColour(juce::TextButton::buttonOnColourId, th.accentTune.withAlpha(0.36f));
        setColour(juce::TextButton::textColourOffId, th.textMain);
        setColour(juce::TextButton::textColourOnId, th.textMain);
        setColour(juce::Slider::textBoxTextColourId, th.textMain);
        setColour(juce::Slider::textBoxBackgroundColourId, th.bgInput);
        setColour(juce::Slider::textBoxOutlineColourId, th.border.withAlpha(0.6f));
        setColour(juce::ToggleButton::textColourId, th.textMain);
        setColour(juce::ToggleButton::tickColourId, th.accentAI);
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPosProportional, float rotaryStartAngle,
                          float rotaryEndAngle, juce::Slider& slider) override
    {
        const auto th = currentTheme();
        const bool isHardware = slider.getProperties().getWithDefault("hardwareKnob", false);
        const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                                   static_cast<float>(width), static_cast<float>(height)).reduced(2.5f);
        const float radius = std::max(10.0f, std::min(bounds.getWidth(), bounds.getHeight()) * 0.5f);
        const float cx = bounds.getCentreX();
        const float cy = bounds.getCentreY();
        const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

        auto accent = slider.findColour(juce::Slider::rotarySliderFillColourId);
        if (accent.isTransparent())
            accent = th.accentTune;
        if (! slider.isEnabled())
            accent = th.textDim;

        const bool hovering = slider.isMouseOverOrDragging();
        const bool bipolar  = static_cast<bool>(slider.getProperties().getWithDefault("bipolar", false));
        const float startA  = bipolar ? (rotaryStartAngle + 0.5f * (rotaryEndAngle - rotaryStartAngle)) : rotaryStartAngle;

        if (isHardware)
        {
            // Tactile fluted Boutique 3D hardware knob with deep shadow & specular crown
            const float tickOuterR = radius - 0.5f;
            const float tickInnerR = radius - 4.8f;
            constexpr int kNumTicks = 25;
            for (int t = 0; t < kNumTicks; ++t)
            {
                const float prop = static_cast<float>(t) / static_cast<float>(kNumTicks - 1);
                const float a = rotaryStartAngle + prop * (rotaryEndAngle - rotaryStartAngle);
                const bool lit = a <= angle + 0.03f;
                const float sA = std::sin(a);
                const float cA = -std::cos(a);
                g.setColour(lit ? accent.interpolatedWith(th.hwTextMain, 0.35f).withAlpha(0.92f)
                                : th.hwTextMuted.withAlpha(0.42f));
                g.drawLine(cx + sA * tickInnerR, cy + cA * tickInnerR,
                           cx + sA * tickOuterR, cy + cA * tickOuterR,
                           (t % 6 == 0) ? 1.85f : 1.0f);
            }

            const float capR = std::max(8.5f, radius - 6.8f);

            // Multi-layered soft physical shadow underneath
            g.setColour(juce::Colours::black.withAlpha(0.18f));
            g.fillEllipse(cx - capR - 0.5f, cy - capR + 4.8f, capR * 2.0f + 2.5f, capR * 2.0f + 2.5f);
            g.setColour(juce::Colours::black.withAlpha(0.36f));
            g.fillEllipse(cx - capR + 1.2f, cy - capR + 3.0f, capR * 2.0f, capR * 2.0f);

            // 12-lobe fluted scalloped knob skirt silhouette
            juce::Path fluted;
            constexpr int kPts = 72;
            for (int i = 0; i < kPts; ++i)
            {
                const float a = (static_cast<float>(i) / static_cast<float>(kPts)) * 6.2831853f;
                const float flute = 1.0f + 0.052f * std::cos(12.0f * (a - angle));
                const float r = capR * flute;
                const float px = cx + std::sin(a) * r;
                const float py = cy - std::cos(a) * r;
                if (i == 0) fluted.startNewSubPath(px, py);
                else        fluted.lineTo(px, py);
            }
            fluted.closeSubPath();

            juce::ColourGradient skirtG(
                hovering ? th.knobCapTop.brighter(0.10f) : th.knobCapTop, cx - capR * 0.45f, cy - capR,
                th.knobCapBot.darker(0.12f), cx + capR * 0.45f, cy + capR, false);
            skirtG.addColour(0.48, th.knobCapTop.interpolatedWith(th.knobCapBot, 0.32f));
            g.setGradientFill(skirtG);
            g.fillPath(fluted);

            g.setColour(th.knobCapRim.withAlpha(0.88f));
            g.strokePath(fluted, juce::PathStrokeType(1.15f));

            // Glossy machined center cap
            const float innerR = capR * 0.77f;
            juce::ColourGradient faceG(th.knobCapTop.brighter(0.18f), cx - innerR * 0.35f, cy - innerR,
                                       th.knobCapBot.brighter(0.04f), cx + innerR * 0.35f, cy + innerR, false);
            g.setGradientFill(faceG);
            g.fillEllipse(cx - innerR, cy - innerR, innerR * 2.0f, innerR * 2.0f);

            g.setColour(hovering ? accent.withAlpha(0.85f) : juce::Colours::white.withAlpha(0.55f));
            g.drawEllipse(cx - innerR, cy - innerR, innerR * 2.0f, innerR * 2.0f, 1.05f);

            // Engraved glowing pointer indicator
            const float pLen = capR * 0.84f;
            const float pStart = capR * 0.24f;
            const float sA = std::sin(angle);
            const float cA = -std::cos(angle);
            g.setColour(accent.withAlpha(0.45f));
            g.drawLine(cx + sA * pStart, cy + cA * pStart, cx + sA * pLen, cy + cA * pLen, 4.2f);
            g.setColour(th.knobPointer);
            g.drawLine(cx + sA * pStart, cy + cA * pStart, cx + sA * pLen, cy + cA * pLen, 2.3f);
            return;
        }

        // Inside-screen glowing 3D OLED rotary knob
        const float tickOuterR = radius - 0.5f;
        const float tickInnerR = radius - 3.6f;
        constexpr int kNumTicks = 19;
        for (int t = 0; t < kNumTicks; ++t)
        {
            const float prop = static_cast<float>(t) / static_cast<float>(kNumTicks - 1);
            const float a = rotaryStartAngle + prop * (rotaryEndAngle - rotaryStartAngle);
            const bool lit = bipolar
                ? (a >= std::min(startA, angle) - 0.03f && a <= std::max(startA, angle) + 0.03f)
                : (a <= angle + 0.03f);
            const float sA = std::sin(a);
            const float cA = -std::cos(a);
            g.setColour(lit ? accent.withAlpha(0.95f) : th.borderLight.withAlpha(0.45f));
            g.drawLine(cx + sA * tickInnerR, cy + cA * tickInnerR,
                       cx + sA * tickOuterR, cy + cA * tickOuterR,
                       (t % 3 == 0) ? 1.55f : 0.9f);
        }

        const float arcR = std::max(7.0f, radius - 7.0f);
        juce::Path bgArc;
        bgArc.addCentredArc(cx, cy, arcR, arcR, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour(th.bgInput);
        g.strokePath(bgArc, juce::PathStrokeType(4.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(th.border);
        g.strokePath(bgArc, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        if (std::abs(angle - startA) > 0.01f)
        {
            juce::Path valArc;
            valArc.addCentredArc(cx, cy, arcR, arcR, 0.0f, std::min(startA, angle), std::max(startA, angle), true);
            g.setColour(accent.withAlpha(hovering ? 0.38f : 0.25f));
            g.strokePath(valArc, juce::PathStrokeType(7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(hovering ? accent.brighter(0.22f) : accent);
            g.strokePath(valArc, juce::PathStrokeType(2.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        const float capR = std::max(6.5f, arcR - 4.8f);
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.fillEllipse(cx - capR + 0.8f, cy - capR + 2.6f, capR * 2.0f, capR * 2.0f);

        juce::ColourGradient capGrad(
            th.bgElevated.brighter(hovering ? 0.38f : 0.22f), cx - capR * 0.45f, cy - capR,
            th.bgDeep.brighter(0.05f), cx + capR * 0.45f, cy + capR, false);
        g.setGradientFill(capGrad);
        g.fillEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);

        g.setColour(hovering ? accent.withAlpha(0.85f) : th.borderLight.withAlpha(0.9f));
        g.drawEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 1.15f);

        const float pLen = capR * 0.78f;
        const float pStart = capR * 0.20f;
        const float sA = std::sin(angle);
        const float cA = -std::cos(angle);
        if (slider.isEnabled())
        {
            g.setColour(accent.withAlpha(0.45f));
            g.drawLine(cx + sA * pStart, cy + cA * pStart, cx + sA * pLen, cy + cA * pLen, 4.2f);
        }
        g.setColour(slider.isEnabled() ? juce::Colours::white : th.textDim);
        g.drawLine(cx + sA * pStart, cy + cA * pStart, cx + sA * pLen, cy + cA * pLen, 2.0f);
    }

    void drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float, float,
                          const juce::Slider::SliderStyle style, juce::Slider& slider) override
    {
        if (style != juce::Slider::LinearHorizontal)
        {
            LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, sliderPos, 0.0f, 1.0f, style, slider);
            return;
        }

        const auto th = currentTheme();
        auto accent = slider.findColour(juce::Slider::rotarySliderFillColourId);
        if (accent.isTransparent()) accent = th.accentTone;
        auto thumbCol = slider.findColour(juce::Slider::thumbColourId);
        if (thumbCol.isTransparent()) thumbCol = th.talkBg;

        const float cy = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
        const float trackLeft = static_cast<float>(x) + 10.0f;
        const float trackRight = static_cast<float>(x + width) - 10.0f;
        const float trackW = std::max(12.0f, trackRight - trackLeft);
        const float trackH = 7.0f;
        juce::Rectangle<float> trackRect(trackLeft, cy - trackH * 0.5f, trackW, trackH);

        // Recessed dark pill slot
        g.setColour(th.bgDeep.darker(0.25f));
        g.fillRoundedRectangle(trackRect, trackH * 0.5f);
        g.setColour(th.border.withAlpha(0.85f));
        g.drawRoundedRectangle(trackRect, trackH * 0.5f, 1.0f);

        // Neon active glow bar
        const float clampedThumbX = std::clamp(sliderPos, trackLeft, trackRight);
        const float fillW = std::max(0.0f, clampedThumbX - trackLeft);
        if (fillW > 2.0f)
        {
            juce::Rectangle<float> fillR(trackLeft, trackRect.getY() + 1.0f, fillW, trackH - 2.0f);
            g.setColour(accent.withAlpha(0.28f));
            g.fillRoundedRectangle(fillR.expanded(0.0f, 1.5f), trackH * 0.5f);
            juce::ColourGradient fg(accent.darker(0.15f), fillR.getX(), cy, accent.brighter(0.2f), fillR.getRight(), cy, false);
            g.setGradientFill(fg);
            g.fillRoundedRectangle(fillR, (trackH - 2.0f) * 0.5f);
        }

        // Raised 3D rounded pill fader cap with drop shadow & grip lines
        const float capW = 20.0f;
        const float capH = 14.0f;
        juce::Rectangle<float> cap(clampedThumbX - capW * 0.5f, cy - capH * 0.5f - (slider.isMouseOverOrDragging() ? 0.5f : 0.0f), capW, capH);

        g.setColour(juce::Colours::black.withAlpha(0.45f));
        g.fillRoundedRectangle(cap.translated(0.0f, 2.2f), capH * 0.48f);

        juce::ColourGradient capG(thumbCol.brighter(0.28f), cap.getX(), cap.getY(),
                                  thumbCol.darker(0.32f), cap.getX(), cap.getBottom(), false);
        g.setGradientFill(capG);
        g.fillRoundedRectangle(cap, capH * 0.45f);

        g.setColour(juce::Colours::white.withAlpha(0.45f));
        g.drawRoundedRectangle(cap.reduced(0.5f), capH * 0.45f, 1.0f);

        // Tactile center grip lines
        g.setColour(juce::Colours::black.withAlpha(0.35f));
        g.drawVerticalLine(static_cast<int>(cap.getCentreX()) - 2, cap.getY() + 3.5f, cap.getBottom() - 3.5f);
        g.drawVerticalLine(static_cast<int>(cap.getCentreX()) + 2, cap.getY() + 3.5f, cap.getBottom() - 3.5f);
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override
    {
        const auto th = currentTheme();
        const bool isOn = button.getToggleState();
        const bool disabled = ! button.isEnabled();
        auto raw = button.getLocalBounds().toFloat().reduced(1.0f, 1.5f);
        const float corner = std::min(12.0f, std::min(raw.getWidth(), raw.getHeight()) * 0.42f);

        auto base = backgroundColour;
        if (isOn)
        {
            auto onCol = button.findColour(juce::TextButton::buttonOnColourId);
            base = onCol.isTransparent() ? th.accentTune.withAlpha(0.38f) : onCol;
        }
        if (disabled)
            base = base.withMultipliedAlpha(0.55f);
        else if (shouldDrawButtonAsDown)
            base = base.brighter(0.20f);
        else if (shouldDrawButtonAsHighlighted)
            base = base.brighter(0.11f);

        // 3D physical press travel (+1.3px down) & raised shadow
        const float yTravel = shouldDrawButtonAsDown ? 1.3f : -0.7f;
        auto cap = raw.reduced(0.4f, 0.8f).translated(0.0f, yTravel);

        // Soft cast drop shadow beneath raised cap
        if (! disabled)
        {
            const float shY = shouldDrawButtonAsDown ? 0.9f : 2.6f;
            g.setColour(juce::Colours::black.withAlpha(shouldDrawButtonAsDown ? 0.22f : 0.34f));
            g.fillRoundedRectangle(cap.translated(0.0f, shY), corner);
        }

        // Glow aura when toggle ON
        if (isOn && ! disabled)
        {
            g.setColour(base.brighter(0.45f).withAlpha(0.20f));
            g.fillRoundedRectangle(cap.expanded(1.8f, 1.4f), corner + 1.5f);
        }

        // Multi-stop vertical dome gradient for realistic salient button look
        juce::ColourGradient dome(base.brighter(0.24f), cap.getX(), cap.getY(),
                                  base.darker(0.30f), cap.getX(), cap.getBottom(), false);
        dome.addColour(0.48, base);
        g.setGradientFill(dome);
        g.fillRoundedRectangle(cap, corner);

        // Outer beveled border
        g.setColour(isOn ? base.brighter(0.58f).withAlpha(0.95f)
                         : (shouldDrawButtonAsHighlighted ? th.borderLight.brighter(0.25f) : th.borderLight.withAlpha(0.85f)));
        g.drawRoundedRectangle(cap, corner, isOn ? 1.45f : 1.05f);

        // Crisp top specular rim & bottom depth edge
        if (! disabled)
        {
            g.setColour(juce::Colours::white.withAlpha(shouldDrawButtonAsDown ? 0.08f : 0.28f));
            g.drawHorizontalLine(static_cast<int>(cap.getY()) + 1,
                                 cap.getX() + corner * 0.55f, cap.getRight() - corner * 0.55f);
            g.setColour(juce::Colours::black.withAlpha(0.22f));
            g.drawHorizontalLine(static_cast<int>(cap.getBottom()) - 1,
                                 cap.getX() + corner * 0.55f, cap.getRight() - corner * 0.55f);
        }
    }

    void drawComboBox(juce::Graphics& g, int width, int height, bool isButtonDown,
                      int, int, int, int, juce::ComboBox& box) override
    {
        const auto th = currentTheme();
        auto bounds = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height))
                          .reduced(1.0f, 1.2f);
        const float corner = std::min(11.0f, bounds.getHeight() * 0.42f);
        auto base = box.findColour(juce::ComboBox::backgroundColourId);
        if (isButtonDown) base = base.brighter(0.16f);

        g.setColour(juce::Colours::black.withAlpha(0.26f));
        g.fillRoundedRectangle(bounds.translated(0.0f, 1.8f), corner);

        juce::ColourGradient grad(base.brighter(0.18f), 0.0f, bounds.getY(),
                                  base.darker(0.24f), 0.0f, bounds.getBottom(), false);
        g.setGradientFill(grad);
        g.fillRoundedRectangle(bounds, corner);

        g.setColour(box.hasKeyboardFocus(false) ? th.accentTune : th.borderLight.withAlpha(0.85f));
        g.drawRoundedRectangle(bounds, corner, 1.1f);

        g.setColour(juce::Colours::white.withAlpha(0.14f));
        g.drawHorizontalLine(static_cast<int>(bounds.getY()) + 1,
                             bounds.getX() + corner * 0.6f, bounds.getRight() - corner * 0.6f);

        const float ax = static_cast<float>(width) - 13.0f;
        const float ay = static_cast<float>(height) * 0.5f - 2.0f;
        juce::Path arrow;
        arrow.addTriangle(ax - 3.8f, ay, ax + 3.8f, ay, ax, ay + 4.3f);
        g.setColour(th.accentTune.withAlpha(0.85f));
        g.fillPath(arrow);
    }

    void drawPopupMenuBackground(juce::Graphics& g, int width, int height) override
    {
        const auto th = currentTheme();
        auto r = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height));
        g.setColour(th.bgPanel.darker(0.1f));
        g.fillRoundedRectangle(r, 9.0f);
        g.setColour(th.borderLight);
        g.drawRoundedRectangle(r.reduced(0.5f), 9.0f, 1.15f);
    }
};

// Reusable labeled rotary knob (OLED or 3D Hardware fluted mode with bottom OLED pill)
class LabeledKnob : public juce::Component,
                    private juce::Slider::Listener
{
public:
    LabeledKnob(juce::AudioProcessorValueTreeState& apvts,
                const char* paramId,
                const juce::String& labelText,
                juce::Colour accentColour,
                const juce::String& suffix = {},
                bool bipolar = false,
                std::function<juce::String(double)> customFormatter = {},
                bool hardwareStyle = false)
        : title(labelText),
          isHardware(hardwareStyle),
          accent(accentColour)
    {
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle(isHardware ? juce::Slider::NoTextBox : juce::Slider::TextBoxBelow,
                               false, 64, 15);
        slider.setColour(juce::Slider::rotarySliderFillColourId, accentColour);
        slider.setTextValueSuffix(suffix);
        slider.getProperties().set("bipolar", bipolar);
        slider.getProperties().set("hardwareKnob", isHardware);
        slider.setPopupDisplayEnabled(! isHardware, ! isHardware, nullptr);
        if (customFormatter)
            slider.textFromValueFunction = std::move(customFormatter);
        slider.addListener(this);
        addAndMakeVisible(slider);

        label.setText(title, juce::dontSendNotification);
        label.setFont(makeFont(isHardware ? 11.2f : 10.2f, true));
        label.setJustificationType(juce::Justification::centred);
        label.setMinimumHorizontalScale(0.68f);
        syncLabelTheme();
        addAndMakeVisible(label);

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, paramId, slider);
        if (slider.textFromValueFunction)
            slider.updateText();
    }

    ~LabeledKnob() override
    {
        slider.removeListener(this);
    }

    void setLabelText(const juce::String& t)
    {
        title = t;
        label.setText(title, juce::dontSendNotification);
    }

    void syncLabelTheme()
    {
        const auto th = currentTheme();
        label.setColour(juce::Label::textColourId, isHardware ? th.hwTextMain : th.textMuted);
        if (! isHardware)
        {
            slider.setColour(juce::Slider::textBoxTextColourId, th.textMain);
            slider.setColour(juce::Slider::textBoxBackgroundColourId, th.bgInput);
            slider.setColour(juce::Slider::textBoxOutlineColourId, th.border.withAlpha(0.6f));
        }
        repaint();
    }

    void setAccentColour(juce::Colour c)
    {
        accent = c;
        slider.setColour(juce::Slider::rotarySliderFillColourId, c);
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        if (! isHardware || pillBounds.isEmpty())
            return;

        const auto th = currentTheme();
        auto pb = pillBounds.toFloat();
        g.setColour(th.bgDeep);
        g.fillRoundedRectangle(pb, 6.5f);
        g.setColour(th.borderLight.withAlpha(0.75f));
        g.drawRoundedRectangle(pb, 6.5f, 0.9f);

        juce::String txt = slider.getTextFromValue(slider.getValue());
        g.setColour(accent.brighter(0.32f));
        g.setFont(makeFont(9.5f, true));
        g.drawText(txt, pb.toNearestInt(), juce::Justification::centred, true);
    }

    void resized() override
    {
        auto b = getLocalBounds();
        label.setBounds(b.removeFromTop(14));
        if (isHardware)
        {
            auto bot = b.removeFromBottom(16);
            pillBounds = bot.withSizeKeepingCentre(std::min(68, bot.getWidth() - 6), 15);
            b.removeFromBottom(1);
        }
        else
        {
            pillBounds = {};
        }
        slider.setBounds(b);
    }

    juce::Slider slider;

private:
    void sliderValueChanged(juce::Slider*) override
    {
        if (isHardware)
            repaint(pillBounds);
    }

    juce::String title;
    bool isHardware = false;
    juce::Colour accent;
    juce::Label label;
    juce::Rectangle<int> pillBounds;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// Reusable Horizontal 3D Tactile Pill Fader (LOW CUT / HIGH CUT / FOCUS / DARK-BRIGHT)
class TactileFader : public juce::Component,
                     private juce::Slider::Listener
{
public:
    TactileFader(juce::AudioProcessorValueTreeState& apvts,
                 const char* paramId,
                 const juce::String& titleText,
                 juce::Colour accentColour,
                 const juce::String& suffix = {},
                 const juce::String& leftEndLbl = {},
                 const juce::String& rightEndLbl = {})
        : title(titleText),
          leftLabel(leftEndLbl),
          rightLabel(rightEndLbl),
          accent(accentColour)
    {
        slider.setSliderStyle(juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        slider.setColour(juce::Slider::rotarySliderFillColourId, accentColour);
        slider.setColour(juce::Slider::thumbColourId, currentTheme().talkBg);
        slider.setTextValueSuffix(suffix);
        slider.addListener(this);
        addAndMakeVisible(slider);

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, paramId, slider);
        syncLabelTheme();
    }

    ~TactileFader() override
    {
        slider.removeListener(this);
    }

    void setLabels(const juce::String& titleText,
                   const juce::String& leftEndLbl = {},
                   const juce::String& rightEndLbl = {})
    {
        title = titleText;
        leftLabel = leftEndLbl;
        rightLabel = rightEndLbl;
        repaint();
    }

    void setAccentColour(juce::Colour c)
    {
        accent = c;
        slider.setColour(juce::Slider::rotarySliderFillColourId, c);
        repaint();
    }

    void syncLabelTheme()
    {
        slider.setColour(juce::Slider::thumbColourId, currentTheme().talkBg);
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto r = getLocalBounds();
        auto hdr = r.removeFromTop(14);

        if (leftLabel.isNotEmpty() || rightLabel.isNotEmpty())
        {
            g.setFont(makeFont(8.8f, true));
            g.setColour(th.textMuted);
            if (leftLabel.isNotEmpty())
                g.drawText(leftLabel, hdr.removeFromLeft(hdr.getWidth() / 3), juce::Justification::left, false);
            if (rightLabel.isNotEmpty())
                g.drawText(rightLabel, hdr.removeFromRight(hdr.getWidth() / 2), juce::Justification::right, false);
            if (title.isNotEmpty())
            {
                g.setColour(accent);
                g.drawText(title, hdr, juce::Justification::centred, false);
            }
        }
        else
        {
            g.setFont(makeFont(9.2f, true));
            g.setColour(th.textMuted);
            g.drawText(title, hdr.removeFromLeft(hdr.getWidth() - 56), juce::Justification::left, true);

            auto valPill = hdr.toFloat();
            g.setColour(th.bgDeep);
            g.fillRoundedRectangle(valPill, 5.5f);
            g.setColour(th.borderLight.withAlpha(0.65f));
            g.drawRoundedRectangle(valPill, 5.5f, 0.8f);
            g.setColour(accent.brighter(0.3f));
            g.setFont(makeFont(9.0f, true));
            g.drawText(slider.getTextFromValue(slider.getValue()), valPill.toNearestInt(), juce::Justification::centred, true);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        r.removeFromTop(14);
        slider.setBounds(r);
    }

    juce::Slider slider;

private:
    void sliderValueChanged(juce::Slider*) override { repaint(); }

    juce::String title, leftLabel, rightLabel;
    juce::Colour accent;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

} // namespace voxcraft::ui
