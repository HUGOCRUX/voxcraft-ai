#pragma once

#include "../Parameters.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <atomic>
#include <cmath>
#include <functional>

namespace voxcraft::ui
{

struct ThemePalette
{
    // Hardware Chassis (Boutique / Console Palette)
    juce::Colour chassisTop;
    juce::Colour chassisBot;
    juce::Colour chassisBevelDark;
    juce::Colour bezelLight;
    juce::Colour bezelDark;
    juce::Colour bezelRim;
    juce::Colour chromeLight;
    juce::Colour chromeDark;
    juce::Colour knobCapTop;
    juce::Colour knobCapBot;
    juce::Colour knobCapRim;
    juce::Colour knobPointer;
    juce::Colour hwBtnBg;
    juce::Colour hwTextMain;
    juce::Colour hwTextMuted;
    juce::Colour talkBg;

    // Centered OLED / CRT Screen Surfaces
    juce::Colour bgDeep;
    juce::Colour bgPanel;
    juce::Colour bgCard;
    juce::Colour bgElevated;
    juce::Colour bgInput;
    juce::Colour border;
    juce::Colour borderLight;

    // Typography Inside OLED
    juce::Colour textMain;
    juce::Colour textMuted;
    juce::Colour textDim;

    // Neon / Signature Accents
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

struct ThemeSwatch
{
    juce::Colour chassis;
    juce::Colour screen;
    juce::Colour primary;
    juce::Colour secondary;
};

inline ThemePalette makeThemePalette(int idx)
{
    const int c = std::clamp(idx, 0, 7);
    switch (c)
    {
        case 1: // Midnight Cyber Studio
            return {
                juce::Colour(0xFF202736), juce::Colour(0xFF131823), juce::Colour(0xFF0A0D14),
                juce::Colour(0xFF333E54), juce::Colour(0xFF0F131C), juce::Colour(0xFF45536E),
                juce::Colour(0xFF6B7B99), juce::Colour(0xFF2E384D),
                juce::Colour(0xFF3D475E), juce::Colour(0xFF1D2330), juce::Colour(0xFF566380), juce::Colour(0xFF00E5FF),
                juce::Colour(0xFF252D3D), juce::Colour(0xFFF1F5FF), juce::Colour(0xFF9FB0CC), juce::Colour(0xFFFF4D6D),
                juce::Colour(0xFF070A12), juce::Colour(0xFF0C1220), juce::Colour(0xFF131B2E), juce::Colour(0xFF1B263F), juce::Colour(0xFF101728),
                juce::Colour(0xFF22304D), juce::Colour(0xFF3B517D),
                juce::Colour(0xFFF5F8FF), juce::Colour(0xFFB3C3DF), juce::Colour(0xFF7D90B2),
                juce::Colour(0xFFFF3CAC), juce::Colour(0xFF00E5FF), juce::Colour(0xFF34D399),
                juce::Colour(0xFFFB923C), juce::Colour(0xFFF43F5E), juce::Colour(0xFF38BDF8),
                juce::Colour(0xFFC084FC), juce::Colour(0xFFFBBF24), juce::Colour(0xFFFF5252)
            };

        case 2: // Rose Gold Velvet
            return {
                juce::Colour(0xFFF0E1DB), juce::Colour(0xFFDEC5BC), juce::Colour(0xFFA88378),
                juce::Colour(0xFFFFF5F1), juce::Colour(0xFFBA978C), juce::Colour(0xFFEBD2C8),
                juce::Colour(0xFFF7E5DE), juce::Colour(0xFFB58E82),
                juce::Colour(0xFFFAF0EC), juce::Colour(0xFFE0C8BF), juce::Colour(0xFFFFFFFF), juce::Colour(0xFFE11D48),
                juce::Colour(0xFFF8EBE6), juce::Colour(0xFF382229), juce::Colour(0xFF7D5862), juce::Colour(0xFFFF5C8A),
                juce::Colour(0xFF130B12), juce::Colour(0xFF1E111B), juce::Colour(0xFF2B1826), juce::Colour(0xFF382031), juce::Colour(0xFF241320),
                juce::Colour(0xFF4F2B42), juce::Colour(0xFF7C4468),
                juce::Colour(0xFFFFF5F8), juce::Colour(0xFFE3BFD0), juce::Colour(0xFFB08499),
                juce::Colour(0xFFF472B6), juce::Colour(0xFFFBBF24), juce::Colour(0xFF34D399),
                juce::Colour(0xFFFB7185), juce::Colour(0xFFF59E0B), juce::Colour(0xFF38BDF8),
                juce::Colour(0xFFE879F9), juce::Colour(0xFFFCD34D), juce::Colour(0xFFFB7185)
            };

        case 3: // Sakura Pastel Kawaii
            return {
                juce::Colour(0xFFFCEEF4), juce::Colour(0xFFEBD2DF), juce::Colour(0xFFB38FA4),
                juce::Colour(0xFFFFF8FB), juce::Colour(0xFFC7A4B8), juce::Colour(0xFFF4DCE8),
                juce::Colour(0xFFFFF2F7), juce::Colour(0xFFC49FB4),
                juce::Colour(0xFFFFF7FA), juce::Colour(0xFFEFDAE4), juce::Colour(0xFFFFFFFF), juce::Colour(0xFFFF5E99),
                juce::Colour(0xFFFFF2F7), juce::Colour(0xFF3A1E33), juce::Colour(0xFF815C76), juce::Colour(0xFFFF6699),
                juce::Colour(0xFF160D1A), juce::Colour(0xFF211328), juce::Colour(0xFF2E1A37), juce::Colour(0xFF3C2248), juce::Colour(0xFF261630),
                juce::Colour(0xFF532F63), juce::Colour(0xFF7E4994),
                juce::Colour(0xFFFFF7FC), juce::Colour(0xFFE7C2DB), juce::Colour(0xFFB384A7),
                juce::Colour(0xFFFF70A6), juce::Colour(0xFF38BDF8), juce::Colour(0xFF5EEAD4),
                juce::Colour(0xFFFBBF24), juce::Colour(0xFFFB7185), juce::Colour(0xFF7DD3FC),
                juce::Colour(0xFFE879F9), juce::Colour(0xFFFDE047), juce::Colour(0xFFFF5D8F)
            };

        case 4: // Emerald Mint Lab
            return {
                juce::Colour(0xFFE6EFEA), juce::Colour(0xFFCDDDD4), juce::Colour(0xFF8AA396),
                juce::Colour(0xFFF6FBF8), juce::Colour(0xFF9CB5A8), juce::Colour(0xFFD9E7DF),
                juce::Colour(0xFFEDF6F1), juce::Colour(0xFF8EA89B),
                juce::Colour(0xFFF3F9F6), juce::Colour(0xFFD2E1D9), juce::Colour(0xFFFFFFFF), juce::Colour(0xFF059669),
                juce::Colour(0xFFF0F7F3), juce::Colour(0xFF152920), juce::Colour(0xFF4D7261), juce::Colour(0xFFFF6B6B),
                juce::Colour(0xFF081410), juce::Colour(0xFF0F211B), juce::Colour(0xFF162E26), juce::Colour(0xFF1F3D33), juce::Colour(0xFF122620),
                juce::Colour(0xFF275243), juce::Colour(0xFF3E7D67),
                juce::Colour(0xFFF0FFF8), juce::Colour(0xFFB2DFCE), juce::Colour(0xFF76AC98),
                juce::Colour(0xFF34D399), juce::Colour(0xFF2DD4BF), juce::Colour(0xFFA7F3D0),
                juce::Colour(0xFFFBBF24), juce::Colour(0xFFFB7185), juce::Colour(0xFF38BDF8),
                juce::Colour(0xFF818CF8), juce::Colour(0xFFF59E0B), juce::Colour(0xFFEF4444)
            };

        case 5: // Sunset Vaporwave
            return {
                juce::Colour(0xFF2A213E), juce::Colour(0xFF1B142B), juce::Colour(0xFF0E0919),
                juce::Colour(0xFF423561), juce::Colour(0xFF140E21), juce::Colour(0xFF5D4B85),
                juce::Colour(0xFF7E6AA8), juce::Colour(0xFF35284F),
                juce::Colour(0xFF4B3D6B), juce::Colour(0xFF271E3B), juce::Colour(0xFF715C9E), juce::Colour(0xFFFF8A5B),
                juce::Colour(0xFF312747), juce::Colour(0xFFFBF4FF), juce::Colour(0xFFC5B3E6), juce::Colour(0xFFFF5E7E),
                juce::Colour(0xFF0A0614), juce::Colour(0xFF120B22), juce::Colour(0xFF1B1233), juce::Colour(0xFF271A47), juce::Colour(0xFF170F2B),
                juce::Colour(0xFF3A2766), juce::Colour(0xFF6041A6),
                juce::Colour(0xFFFFF5FD), juce::Colour(0xFFDABAF2), juce::Colour(0xFFA07BC2),
                juce::Colour(0xFFFF8A5B), juce::Colour(0xFF22D3EE), juce::Colour(0xFF4ADE80),
                juce::Colour(0xFFFBBF24), juce::Colour(0xFFFF4D8D), juce::Colour(0xFF38BDF8),
                juce::Colour(0xFFE879F9), juce::Colour(0xFFFDE047), juce::Colour(0xFFFF5252)
            };

        case 6: // Obsidian Titanium Pro
            return {
                juce::Colour(0xFF30353E), juce::Colour(0xFF1E2229), juce::Colour(0xFF0E1014),
                juce::Colour(0xFF4B525E), juce::Colour(0xFF14171D), juce::Colour(0xFF656E7D),
                juce::Colour(0xFF949EAD), juce::Colour(0xFF424854),
                juce::Colour(0xFF4F5663), juce::Colour(0xFF282C34), juce::Colour(0xFF7A8394), juce::Colour(0xFFF59E0B),
                juce::Colour(0xFF2A2F38), juce::Colour(0xFFF8FAFC), juce::Colour(0xFFAAB4C4), juce::Colour(0xFFEF4444),
                juce::Colour(0xFF080A0E), juce::Colour(0xFF0F131A), juce::Colour(0xFF161C26), juce::Colour(0xFF202836), juce::Colour(0xFF131821),
                juce::Colour(0xFF2B3547), juce::Colour(0xFF465670),
                juce::Colour(0xFFF8FAFC), juce::Colour(0xFFB8C4D6), juce::Colour(0xFF7E8C9F),
                juce::Colour(0xFFF59E0B), juce::Colour(0xFF38BDF8), juce::Colour(0xFF22C55E),
                juce::Colour(0xFFFB923C), juce::Colour(0xFFF43F5E), juce::Colour(0xFF60A5FA),
                juce::Colour(0xFFC084FC), juce::Colour(0xFFFBBF24), juce::Colour(0xFFEF4444)
            };

        case 7: // Arctic Frost Glass
            return {
                juce::Colour(0xFFE7EFF8), juce::Colour(0xFFCFDFEE), juce::Colour(0xFF8CA4BD),
                juce::Colour(0xFFF8FBFF), juce::Colour(0xFF9CB4CC), juce::Colour(0xFFD6E4F2),
                juce::Colour(0xFFF1F7FD), juce::Colour(0xFF8FA7BF),
                juce::Colour(0xFFF6FAFF), juce::Colour(0xFFD8E5F2), juce::Colour(0xFFFFFFFF), juce::Colour(0xFF0284C7),
                juce::Colour(0xFFEFF5FC), juce::Colour(0xFF142334), juce::Colour(0xFF4D6A87), juce::Colour(0xFFFF5C77),
                juce::Colour(0xFF07101C), juce::Colour(0xFF0D1B2E), juce::Colour(0xFF132640), juce::Colour(0xFF1B3354), juce::Colour(0xFF102036),
                juce::Colour(0xFF26456E), juce::Colour(0xFF3E6CA6),
                juce::Colour(0xFFF2F9FF), juce::Colour(0xFFB5D2ED), juce::Colour(0xFF789FC4),
                juce::Colour(0xFF818CF8), juce::Colour(0xFF38BDF8), juce::Colour(0xFF2DD4BF),
                juce::Colour(0xFFF59E0B), juce::Colour(0xFFF472B6), juce::Colour(0xFF60A5FA),
                juce::Colour(0xFFA78BFA), juce::Colour(0xFFFBBF24), juce::Colour(0xFFEF4444)
            };

        default: // 0: Boutique Cream & Plum (Vocalings-2 Inspired Warm Hardware)
            return {
                juce::Colour(0xFFF3EEE7), juce::Colour(0xFFE0D7CB), juce::Colour(0xFFA19483),
                juce::Colour(0xFFFCF9F5), juce::Colour(0xFFB0A393), juce::Colour(0xFFE8DFD4),
                juce::Colour(0xFFF5F1EB), juce::Colour(0xFFB0A597),
                juce::Colour(0xFFFAF6F0), juce::Colour(0xFFDFD5C7), juce::Colour(0xFFFFFFFF), juce::Colour(0xFF22D3EE),
                juce::Colour(0xFFF6F1EA), juce::Colour(0xFF241D2E), juce::Colour(0xFF6D627A), juce::Colour(0xFFFF5B77),
                juce::Colour(0xFF0E0B16), juce::Colour(0xFF161124), juce::Colour(0xFF1E1832), juce::Colour(0xFF282042), juce::Colour(0xFF19132A),
                juce::Colour(0xFF352B57), juce::Colour(0xFF56478A),
                juce::Colour(0xFFFDFBFF), juce::Colour(0xFFCCC2E3), juce::Colour(0xFF9385B3),
                juce::Colour(0xFFC084FC), juce::Colour(0xFF22D3EE), juce::Colour(0xFF34D399),
                juce::Colour(0xFFFF9F43), juce::Colour(0xFFFF6B8B), juce::Colour(0xFF38BDF8),
                juce::Colour(0xFFE879F9), juce::Colour(0xFFFBBF24), juce::Colour(0xFFFF5252)
            };
    }
}

inline ThemeSwatch getThemeSwatchColours(int idx)
{
    const auto p = makeThemePalette(idx);
    return { p.chassisTop, p.bgPanel, p.accentTune, p.accentAI };
}

inline std::atomic<int>& activeThemeStorage()
{
    static std::atomic<int> themeIdx { 0 };
    return themeIdx;
}

inline void setActiveTheme(int idx) noexcept
{
    activeThemeStorage().store(std::clamp(idx, 0, 7), std::memory_order_relaxed);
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
                          float radius = 14.0f,
                          juce::Colour accent = currentTheme().accentTune,
                          bool highlighted = false)
{
    const auto th = currentTheme();
    g.setColour(juce::Colours::black.withAlpha(0.28f));
    g.fillRoundedRectangle(bounds.translated(0.0f, 2.0f), radius);

    juce::ColourGradient fill(th.bgCard.brighter(highlighted ? 0.09f : 0.04f), bounds.getX(), bounds.getY(),
                              th.bgDeep.brighter(0.02f), bounds.getX(), bounds.getBottom(), false);
    g.setGradientFill(fill);
    g.fillRoundedRectangle(bounds, radius);

    // Subtle glass top highlight
    g.setColour(juce::Colours::white.withAlpha(0.08f));
    g.drawHorizontalLine(static_cast<int>(bounds.getY()) + 1, bounds.getX() + radius * 0.6f, bounds.getRight() - radius * 0.6f);

    g.setColour(highlighted ? accent.withAlpha(0.85f) : th.borderLight.withAlpha(0.65f));
    g.drawRoundedRectangle(bounds.reduced(0.5f), radius, highlighted ? 1.5f : 1.0f);
}

inline void drawScrewHead(juce::Graphics& g, float cx, float cy, float r)
{
    const auto th = currentTheme();
    g.setColour(juce::Colours::black.withAlpha(0.32f));
    g.fillEllipse(cx - r, cy - r + 0.8f, r * 2.0f, r * 2.0f);

    juce::ColourGradient metal(th.chromeLight, cx - r * 0.6f, cy - r * 0.6f,
                               th.chromeDark,  cx + r * 0.6f, cy + r * 0.6f, false);
    g.setGradientFill(metal);
    g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);
    g.setColour(th.chassisBevelDark.withAlpha(0.55f));
    g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, 0.85f);

    // Phillips cross slot
    g.setColour(th.chassisBevelDark.withAlpha(0.70f));
    const float sl = r * 0.52f;
    g.drawLine(cx - sl, cy - sl, cx + sl, cy + sl, 1.15f);
    g.drawLine(cx - sl, cy + sl, cx + sl, cy - sl, 1.15f);
}

// Vocalings-2-style deep recessed CRT screen bezel with corner screws, inner wall depth & glass sheen
inline void drawScreenBezel(juce::Graphics& g, juce::Rectangle<float> outerBounds, juce::Rectangle<float> innerBounds)
{
    const auto th = currentTheme();

    // Outer molded plastic frame shadow + chamfered housing
    g.setColour(juce::Colours::black.withAlpha(0.24f));
    g.fillRoundedRectangle(outerBounds.translated(0.0f, 3.0f), 20.0f);

    juce::ColourGradient outerGrad(th.bezelLight, outerBounds.getX(), outerBounds.getY(),
                                    th.bezelDark.brighter(0.18f), outerBounds.getX(), outerBounds.getBottom(), false);
    g.setGradientFill(outerGrad);
    g.fillRoundedRectangle(outerBounds, 19.0f);

    g.setColour(th.bezelRim);
    g.drawRoundedRectangle(outerBounds.reduced(0.6f), 19.0f, 1.4f);

    // Chamfered inner recess lip around CRT glass
    auto cavityOuter = innerBounds.expanded(5.0f, 5.0f);
    juce::ColourGradient cavityWall(th.chassisBevelDark.darker(0.35f), cavityOuter.getX(), cavityOuter.getY(),
                                    th.bezelLight.withAlpha(0.35f), cavityOuter.getX(), cavityOuter.getBottom(), false);
    g.setGradientFill(cavityWall);
    g.fillRoundedRectangle(cavityOuter, 15.0f);

    // Inner deep OLED/CRT glass bed
    juce::ColourGradient screenBg(th.bgPanel.brighter(0.03f), innerBounds.getX(), innerBounds.getY(),
                                  th.bgDeep, innerBounds.getX(), innerBounds.getBottom(), false);
    g.setGradientFill(screenBg);
    g.fillRoundedRectangle(innerBounds, 12.0f);

    // Subtle glass curvature reflection sweep across top corner
    {
        g.saveState();
        juce::Path clip;
        clip.addRoundedRectangle(innerBounds, 12.0f);
        g.reduceClipRegion(clip);

        juce::Path sheen;
        sheen.startNewSubPath(innerBounds.getX(), innerBounds.getY());
        sheen.lineTo(innerBounds.getX() + innerBounds.getWidth() * 0.58f, innerBounds.getY());
        sheen.quadraticTo(innerBounds.getX() + innerBounds.getWidth() * 0.25f, innerBounds.getY() + innerBounds.getHeight() * 0.14f,
                          innerBounds.getX(), innerBounds.getY() + innerBounds.getHeight() * 0.42f);
        sheen.closeSubPath();

        juce::ColourGradient sg(juce::Colours::white.withAlpha(0.055f), innerBounds.getX(), innerBounds.getY(),
                                juce::Colours::white.withAlpha(0.0f), innerBounds.getCentreX(), innerBounds.getCentreY(), false);
        g.setGradientFill(sg);
        g.fillPath(sheen);

        // Inner CRT top shadow for recessed physical glass depth
        juce::ColourGradient topShad(juce::Colours::black.withAlpha(0.38f), innerBounds.getX(), innerBounds.getY(),
                                     juce::Colours::transparentBlack, innerBounds.getX(), innerBounds.getY() + 14.0f, false);
        g.setGradientFill(topShad);
        g.fillRect(innerBounds.getX(), innerBounds.getY(), innerBounds.getWidth(), 14.0f);
        g.restoreState();
    }

    g.setColour(th.borderLight.withAlpha(0.75f));
    g.drawRoundedRectangle(innerBounds, 12.0f, 1.15f);

    // 4 machined corner bezel screws
    const float insetX = (innerBounds.getX() - outerBounds.getX()) * 0.48f;
    const float insetY = (innerBounds.getY() - outerBounds.getY()) * 0.50f;
    drawScrewHead(g, outerBounds.getX() + insetX,     outerBounds.getY() + insetY,     4.2f);
    drawScrewHead(g, outerBounds.getRight() - insetX, outerBounds.getY() + insetY,     4.2f);
    drawScrewHead(g, outerBounds.getX() + insetX,     outerBounds.getBottom() - insetY, 4.2f);
    drawScrewHead(g, outerBounds.getRight() - insetX, outerBounds.getBottom() - insetY, 4.2f);
}

inline void drawGrabHandle(juce::Graphics& g, juce::Rectangle<float> r)
{
    const auto th = currentTheme();
    g.setColour(juce::Colours::black.withAlpha(0.28f));
    g.fillRoundedRectangle(r.translated(1.5f, 2.5f), r.getWidth() * 0.42f);

    // Mounting studs top and bottom
    const float capH = 12.0f;
    for (float cy : { r.getY() + 6.0f, r.getBottom() - 6.0f })
    {
        auto stud = juce::Rectangle<float>(r.getX() - 1.0f, cy - capH * 0.5f, r.getWidth() + 2.0f, capH);
        g.setColour(th.chassisBevelDark);
        g.fillRoundedRectangle(stud, 4.0f);
    }

    juce::ColourGradient grad(th.chromeLight, r.getX(), r.getY(),
                              th.chromeDark,  r.getRight(), r.getY(), false);
    g.setGradientFill(grad);
    g.fillRoundedRectangle(r, r.getWidth() * 0.42f);

    g.setColour(juce::Colours::white.withAlpha(0.32f));
    g.drawVerticalLine(static_cast<int>(r.getX() + 3.0f), r.getY() + 6.0f, r.getBottom() - 6.0f);

    g.setColour(th.chassisBevelDark.withAlpha(0.7f));
    g.drawRoundedRectangle(r, r.getWidth() * 0.42f, 1.0f);
}

class VoxCraftLookAndFeel : public juce::LookAndFeel_V4
{
public:
    VoxCraftLookAndFeel()
    {
        setColour(juce::TooltipWindow::backgroundColourId, juce::Colour(0xFF141824));
        setColour(juce::TooltipWindow::textColourId,       juce::Colour(0xFFF2F6FF));
        setColour(juce::TooltipWindow::outlineColourId,    juce::Colour(0xFF475569));
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPosProportional, float rotaryStartAngle, float rotaryEndAngle,
                          juce::Slider& slider) override
    {
        const auto th = currentTheme();
        const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                                   static_cast<float>(width), static_cast<float>(height)).reduced(2.0f);
        const float cx = bounds.getCentreX();
        const float cy = bounds.getCentreY();
        const float radius = std::min(bounds.getWidth(), bounds.getHeight()) * 0.5f - 2.0f;
        if (radius < 6.0f)
            return;

        const bool isHw = static_cast<bool>(slider.getProperties().getWithDefault("hardwareKnob", false));
        const bool isBipolar = static_cast<bool>(slider.getProperties().getWithDefault("bipolar", false));
        const auto accent = slider.findColour(juce::Slider::rotarySliderFillColourId);
        const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

        // Outer neon ring track
        const float arcR = radius;
        juce::Path bgArc;
        bgArc.addCentredArc(cx, cy, arcR, arcR, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour(isHw ? th.chassisBevelDark.withAlpha(0.32f) : th.border.withAlpha(0.55f));
        g.strokePath(bgArc, juce::PathStrokeType(isHw ? 2.8f : 3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Active value arc (center-zero when bipolar)
        const float startA = isBipolar ? (rotaryStartAngle + 0.5f * (rotaryEndAngle - rotaryStartAngle)) : rotaryStartAngle;
        if (std::abs(angle - startA) > 0.01f)
        {
            juce::Path valArc;
            valArc.addCentredArc(cx, cy, arcR, arcR, 0.0f,
                                 std::min(startA, angle), std::max(startA, angle), true);
            g.setColour(accent.withAlpha(0.28f));
            g.strokePath(valArc, juce::PathStrokeType(6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(accent.brighter(0.12f));
            g.strokePath(valArc, juce::PathStrokeType(isHw ? 3.0f : 3.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Physical 3D fluted aluminum cap with real elevation shadow
        const float capR = radius * (isHw ? 0.78f : 0.75f);
        g.setColour(juce::Colours::black.withAlpha(isHw ? 0.42f : 0.48f));
        g.fillEllipse(cx - capR + 0.5f, cy - capR + 3.2f, capR * 2.0f, capR * 2.0f);

        // Metallic skirt ring
        const float skirtR = capR * 1.07f;
        juce::ColourGradient skirtGrad(th.chromeLight.withAlpha(0.65f), cx - skirtR, cy - skirtR,
                                       th.chromeDark.withAlpha(0.85f),  cx + skirtR, cy + skirtR, false);
        g.setGradientFill(skirtGrad);
        g.fillEllipse(cx - skirtR, cy - skirtR, skirtR * 2.0f, skirtR * 2.0f);

        // Main dome gradient
        juce::ColourGradient dome(isHw ? th.knobCapTop : th.bgElevated.brighter(0.18f), cx - capR * 0.4f, cy - capR * 0.7f,
                                  isHw ? th.knobCapBot : th.bgDeep,                      cx + capR * 0.4f, cy + capR * 0.8f, false);
        g.setGradientFill(dome);
        g.fillEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);

        // Subtle tactile fluting ribs around perimeter for hardware realism
        if (isHw && capR >= 16.0f)
        {
            g.setColour(th.chassisBevelDark.withAlpha(0.18f));
            for (int f = 0; f < 16; ++f)
            {
                const float fa = angle + static_cast<float>(f) * (6.2831853f / 16.0f);
                g.drawLine(cx + std::sin(fa) * (capR * 0.82f), cy - std::cos(fa) * (capR * 0.82f),
                           cx + std::sin(fa) * capR,           cy - std::cos(fa) * capR, 1.0f);
            }
        }

        // Top specular rim bevel
        g.setColour(isHw ? th.knobCapRim : th.borderLight.withAlpha(0.85f));
        g.drawEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 1.25f);

        // Pointer LED dot + line
        const float pIn  = capR * 0.30f;
        const float pOut = capR * 0.84f;
        const float px1 = cx + std::sin(angle) * pIn;
        const float py1 = cy - std::cos(angle) * pIn;
        const float px2 = cx + std::sin(angle) * pOut;
        const float py2 = cy - std::cos(angle) * pOut;

        g.setColour(accent.withAlpha(0.35f));
        g.drawLine(px1, py1, px2, py2, 4.6f);
        g.setColour(isHw ? accent.brighter(0.18f) : th.knobPointer);
        g.drawLine(px1, py1, px2, py2, 2.3f);
    }

    void drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float minSliderPos, float maxSliderPos,
                          juce::Slider::SliderStyle style, juce::Slider& slider) override
    {
        juce::ignoreUnused(minSliderPos, maxSliderPos);
        const auto th = currentTheme();
        const auto accent = slider.findColour(juce::Slider::rotarySliderFillColourId);

        if (style == juce::Slider::LinearVertical)
        {
            auto trackR = juce::Rectangle<float>(static_cast<float>(x) + static_cast<float>(width) * 0.5f - 5.0f,
                                                 static_cast<float>(y) + 6.0f,
                                                 10.0f,
                                                 static_cast<float>(height) - 12.0f);
            g.setColour(th.bgDeep);
            g.fillRoundedRectangle(trackR, 5.0f);
            g.setColour(th.chassisBevelDark.withAlpha(0.8f));
            g.drawRoundedRectangle(trackR, 5.0f, 1.0f);

            const bool bipolar = static_cast<bool>(slider.getProperties().getWithDefault("bipolar", false));
            const float fillTop = bipolar ? std::min(sliderPos, trackR.getCentreY()) : sliderPos;
            const float fillBot = bipolar ? std::max(sliderPos, trackR.getCentreY()) : trackR.getBottom();
            auto fillR = juce::Rectangle<float>(trackR.getX() + 1.5f, fillTop, trackR.getWidth() - 3.0f, std::max(2.0f, fillBot - fillTop));
            g.setColour(accent.withAlpha(0.32f));
            g.fillRoundedRectangle(fillR.expanded(1.5f, 0.0f), 4.0f);
            g.setColour(accent);
            g.fillRoundedRectangle(fillR, 3.5f);

            // 3D Hardware fader cap
            auto cap = juce::Rectangle<float>(trackR.getCentreX() - 15.0f, sliderPos - 7.5f, 30.0f, 15.0f);
            g.setColour(juce::Colours::black.withAlpha(0.42f));
            g.fillRoundedRectangle(cap.translated(0.0f, 2.2f), 5.0f);

            juce::ColourGradient capG(th.knobCapTop, cap.getX(), cap.getY(),
                                      th.knobCapBot, cap.getX(), cap.getBottom(), false);
            g.setGradientFill(capG);
            g.fillRoundedRectangle(cap, 5.0f);
            g.setColour(th.knobCapRim);
            g.drawRoundedRectangle(cap, 5.0f, 1.0f);

            g.setColour(accent.brighter(0.25f));
            g.fillRoundedRectangle(cap.getX() + 5.0f, cap.getCentreY() - 1.2f, cap.getWidth() - 10.0f, 2.4f, 1.0f);
            return;
        }

        // Tactile Horizontal Slider
        const float trackH = 12.0f;
        const float ty = static_cast<float>(y) + (static_cast<float>(height) - trackH) * 0.5f;
        auto track = juce::Rectangle<float>(static_cast<float>(x) + 4.0f, ty, static_cast<float>(width) - 8.0f, trackH);

        g.setColour(th.bgDeep);
        g.fillRoundedRectangle(track, 6.0f);
        g.setColour(th.border.withAlpha(0.85f));
        g.drawRoundedRectangle(track, 6.0f, 1.0f);

        const float fillW = std::clamp(sliderPos - track.getX(), 6.0f, track.getWidth());
        auto fillR = juce::Rectangle<float>(track.getX() + 1.5f, track.getY() + 1.5f, fillW - 3.0f, trackH - 3.0f);
        g.setColour(accent.withAlpha(0.30f));
        g.fillRoundedRectangle(fillR.expanded(0.0f, 1.0f), 4.5f);
        g.setColour(accent);
        g.fillRoundedRectangle(fillR, 4.5f);

        // 3D metallic pill thumb
        const float thumbW = 24.0f, thumbH = 16.0f;
        const float tx = std::clamp(sliderPos - thumbW * 0.5f, track.getX(), track.getRight() - thumbW);
        auto thumb = juce::Rectangle<float>(tx, track.getCentreY() - thumbH * 0.5f, thumbW, thumbH);
        g.setColour(juce::Colours::black.withAlpha(0.36f));
        g.fillRoundedRectangle(thumb.translated(0.0f, 1.8f), 5.5f);

        juce::ColourGradient tGrad(th.knobCapTop, thumb.getX(), thumb.getY(),
                                   th.knobCapBot, thumb.getX(), thumb.getBottom(), false);
        g.setGradientFill(tGrad);
        g.fillRoundedRectangle(thumb, 5.5f);
        g.setColour(th.knobCapRim);
        g.drawRoundedRectangle(thumb, 5.5f, 1.0f);

        g.setColour(accent.brighter(0.25f));
        g.fillRoundedRectangle(thumb.getCentreX() - 1.2f, thumb.getY() + 3.0f, 2.4f, thumb.getHeight() - 6.0f, 1.0f);
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override
    {
        const auto th = currentTheme();
        const bool isOn = button.getToggleState();
        const float radius = std::min(10.5f, static_cast<float>(button.getHeight()) * 0.36f);
        auto full = button.getLocalBounds().toFloat().reduced(0.8f);

        const float pressShift = shouldDrawButtonAsDown ? 1.5f : 0.0f;

        // 3D Extruded Bottom Lip / Drop Shadow (Real physical keycap depth!)
        if (! shouldDrawButtonAsDown)
        {
            g.setColour(juce::Colours::black.withAlpha(0.30f));
            g.fillRoundedRectangle(full.translated(0.0f, 2.6f), radius);
            g.setColour(th.chassisBevelDark.withAlpha(0.65f));
            g.fillRoundedRectangle(full.translated(0.0f, 1.4f), radius);
        }

        auto face = full.withTrimmedBottom(2.0f).translated(0.0f, pressShift);
        const juce::Colour baseCol = isOn
            ? button.findColour(juce::TextButton::buttonOnColourId)
            : backgroundColour;

        juce::ColourGradient faceGrad(baseCol.brighter(shouldDrawButtonAsHighlighted ? 0.14f : 0.06f),
                                      face.getX(), face.getY(),
                                      baseCol.darker(0.14f),
                                      face.getX(), face.getBottom(), false);
        g.setGradientFill(faceGrad);
        g.fillRoundedRectangle(face, radius);

        // Specular top bevel sheen
        g.setColour(juce::Colours::white.withAlpha(isOn ? 0.30f : 0.16f));
        g.drawHorizontalLine(static_cast<int>(face.getY()) + 1, face.getX() + radius * 0.55f, face.getRight() - radius * 0.55f);

        // Outer neon or crisp aluminum rim
        const juce::Colour rim = isOn ? th.accentTune.brighter(0.2f)
                                      : (shouldDrawButtonAsHighlighted ? th.borderLight.brighter(0.2f) : th.borderLight.withAlpha(0.72f));
        g.setColour(rim);
        g.drawRoundedRectangle(face, radius, isOn ? 1.55f : 1.0f);
    }

    void drawComboBox(juce::Graphics& g, int width, int height, bool isButtonDown,
                      int, int, int, int, juce::ComboBox& box) override
    {
        const auto th = currentTheme();
        auto r = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)).reduced(0.8f);
        g.setColour(juce::Colours::black.withAlpha(0.24f));
        g.fillRoundedRectangle(r.translated(0.0f, 1.5f), 8.0f);

        juce::ColourGradient bg(th.bgElevated.brighter(isButtonDown ? 0.08f : 0.02f), r.getX(), r.getY(),
                                th.bgInput, r.getX(), r.getBottom(), false);
        g.setGradientFill(bg);
        g.fillRoundedRectangle(r.withTrimmedBottom(1.2f), 8.0f);

        g.setColour(box.hasKeyboardFocus(true) ? th.accentTune : th.borderLight.withAlpha(0.75f));
        g.drawRoundedRectangle(r.withTrimmedBottom(1.2f), 8.0f, 1.05f);

        // Crisp chevron arrow on right
        const float ax = static_cast<float>(width) - 14.0f;
        const float ay = static_cast<float>(height) * 0.5f - 1.5f;
        juce::Path p;
        p.startNewSubPath(ax - 3.8f, ay - 2.0f);
        p.lineTo(ax, ay + 2.4f);
        p.lineTo(ax + 3.8f, ay - 2.0f);
        g.setColour(th.textMuted);
        g.strokePath(p, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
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

// Reusable labeled rotary knob (OLED or 3D Hardware fluted mode with bottom OLED pill + magic bolt interaction hook)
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

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, paramId, slider);
        syncLabelTheme();
    }

    ~LabeledKnob() override
    {
        slider.removeListener(this);
    }

    void setOnInteract(std::function<void(juce::Component&)> cb) { onInteract = std::move(cb); }

    void setLabelText(const juce::String& newText)
    {
        if (title != newText)
        {
            title = newText;
            repaint();
        }
    }

    void setAccentColour(juce::Colour c)
    {
        accent = c;
        slider.setColour(juce::Slider::rotarySliderFillColourId, c);
        repaint();
    }

    void syncLabelTheme()
    {
        const auto th = currentTheme();
        slider.setColour(juce::Slider::textBoxTextColourId,       th.textMain);
        slider.setColour(juce::Slider::textBoxOutlineColourId,    juce::Colours::transparentBlack);
        slider.setColour(juce::Slider::textBoxBackgroundColourId, th.bgInput);
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto r = getLocalBounds();
        auto topR = r.removeFromTop(15);

        g.setFont(makeFont(isHardware ? 9.8f : 9.6f, true));
        g.setColour(isHardware ? th.hwTextMuted : th.textMuted);
        g.drawFittedText(title, topR, juce::Justification::centred, 1);

        if (isHardware)
        {
            auto pill = r.removeFromBottom(17).withSizeKeepingCentre(std::min(72, r.getWidth() - 4), 16).toFloat();
            g.setColour(th.bgDeep);
            g.fillRoundedRectangle(pill, 5.5f);
            g.setColour(th.borderLight.withAlpha(0.65f));
            g.drawRoundedRectangle(pill, 5.5f, 0.85f);
            g.setColour(accent.brighter(0.28f));
            g.setFont(makeFont(9.0f, true));
            g.drawText(slider.getTextFromValue(slider.getValue()), pill.toNearestInt(), juce::Justification::centred, true);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        r.removeFromTop(15);
        if (isHardware)
            r.removeFromBottom(17);
        slider.setBounds(r);
    }

    juce::Slider slider;

private:
    void sliderValueChanged(juce::Slider*) override
    {
        repaint();
        if (onInteract && slider.isMouseOverOrDragging())
            onInteract(*this);
    }

    void sliderDragStarted(juce::Slider*) override
    {
        if (onInteract)
            onInteract(*this);
    }

    juce::String title;
    bool isHardware = false;
    juce::Colour accent;
    std::function<void(juce::Component&)> onInteract;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// Compact Unclipped 3D Mini Hardware Knob for Top Bezel (IN / PAN / MIX / OUT)
class MiniHardwareKnob : public juce::Component,
                         private juce::Slider::Listener
{
public:
    MiniHardwareKnob(juce::AudioProcessorValueTreeState& apvts,
                     const char* paramId,
                     const juce::String& labelText,
                     juce::Colour accentColour,
                     const juce::String& suffix = {},
                     bool bipolar = false,
                     std::function<juce::String(double)> customFormatter = {})
        : title(labelText),
          accent(accentColour)
    {
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        slider.setColour(juce::Slider::rotarySliderFillColourId, accentColour);
        slider.setTextValueSuffix(suffix);
        slider.getProperties().set("bipolar", bipolar);
        slider.getProperties().set("hardwareKnob", true);
        if (customFormatter)
            slider.textFromValueFunction = std::move(customFormatter);
        slider.addListener(this);
        addAndMakeVisible(slider);

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, paramId, slider);
    }

    ~MiniHardwareKnob() override
    {
        slider.removeListener(this);
    }

    void setOnInteract(std::function<void(juce::Component&)> cb) { onInteract = std::move(cb); }
    void setAccentColour(juce::Colour c) { accent = c; slider.setColour(juce::Slider::rotarySliderFillColourId, c); repaint(); }
    void setLabelText(const juce::String& t) { title = t; repaint(); }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto r = getLocalBounds();
        auto topR = r.removeFromTop(11);
        g.setFont(makeFont(8.4f, true));
        g.setColour(th.hwTextMuted);
        g.drawText(title, topR, juce::Justification::centred, false);

        auto botR = r.removeFromBottom(12).toFloat();
        g.setColour(th.bgDeep);
        g.fillRoundedRectangle(botR.reduced(3.0f, 0.5f), 4.0f);
        g.setColour(accent.brighter(0.25f));
        g.setFont(makeFont(8.2f, true));
        g.drawText(slider.getTextFromValue(slider.getValue()), botR.toNearestInt(), juce::Justification::centred, true);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        r.removeFromTop(11);
        r.removeFromBottom(12);
        const int sz = std::max(18, std::min(r.getWidth(), r.getHeight()));
        slider.setBounds(r.withSizeKeepingCentre(sz, sz));
    }

    juce::Slider slider;

private:
    void sliderValueChanged(juce::Slider*) override
    {
        repaint();
        if (onInteract && slider.isMouseOverOrDragging())
            onInteract(*this);
    }

    void sliderDragStarted(juce::Slider*) override
    {
        if (onInteract)
            onInteract(*this);
    }

    juce::String title;
    juce::Colour accent;
    std::function<void(juce::Component&)> onInteract;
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

    void setOnInteract(std::function<void(juce::Component&)> cb) { onInteract = std::move(cb); }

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
    void sliderValueChanged(juce::Slider*) override
    {
        repaint();
        if (onInteract && slider.isMouseOverOrDragging())
            onInteract(*this);
    }

    void sliderDragStarted(juce::Slider*) override
    {
        if (onInteract)
            onInteract(*this);
    }

    juce::String title, leftLabel, rightLabel;
    juce::Colour accent;
    std::function<void(juce::Component&)> onInteract;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// Vertical 3D Hardware Fader for Console Strip (DETUNE / FORMANT / MIX / DUCK)
class VerticalTactileFader : public juce::Component,
                             private juce::Slider::Listener
{
public:
    VerticalTactileFader(juce::AudioProcessorValueTreeState& apvts,
                         const char* paramId,
                         const juce::String& titleText,
                         juce::Colour accentColour,
                         const juce::String& suffix = {},
                         bool bipolar = false)
        : title(titleText),
          accent(accentColour)
    {
        slider.setSliderStyle(juce::Slider::LinearVertical);
        slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        slider.setColour(juce::Slider::rotarySliderFillColourId, accentColour);
        slider.setTextValueSuffix(suffix);
        slider.getProperties().set("bipolar", bipolar);
        slider.addListener(this);
        addAndMakeVisible(slider);

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, paramId, slider);
    }

    ~VerticalTactileFader() override
    {
        slider.removeListener(this);
    }

    void setOnInteract(std::function<void(juce::Component&)> cb) { onInteract = std::move(cb); }
    void setAccentColour(juce::Colour c) { accent = c; slider.setColour(juce::Slider::rotarySliderFillColourId, c); repaint(); }
    void setLabelText(const juce::String& t) { title = t; repaint(); }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto r = getLocalBounds();
        auto topR = r.removeFromTop(14);
        g.setFont(makeFont(9.0f, true));
        g.setColour(th.hwTextMuted);
        g.drawFittedText(title, topR, juce::Justification::centred, 1);

        auto botR = r.removeFromBottom(16).withSizeKeepingCentre(std::min(56, r.getWidth() - 2), 15).toFloat();
        g.setColour(th.bgDeep);
        g.fillRoundedRectangle(botR, 4.5f);
        g.setColour(th.borderLight.withAlpha(0.6f));
        g.drawRoundedRectangle(botR, 4.5f, 0.8f);
        g.setColour(accent.brighter(0.28f));
        g.setFont(makeFont(8.8f, true));
        g.drawText(slider.getTextFromValue(slider.getValue()), botR.toNearestInt(), juce::Justification::centred, true);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        r.removeFromTop(14);
        r.removeFromBottom(16);
        slider.setBounds(r);
    }

    juce::Slider slider;

private:
    void sliderValueChanged(juce::Slider*) override
    {
        repaint();
        if (onInteract && slider.isMouseOverOrDragging())
            onInteract(*this);
    }

    void sliderDragStarted(juce::Slider*) override
    {
        if (onInteract)
            onInteract(*this);
    }

    juce::String title;
    juce::Colour accent;
    std::function<void(juce::Component&)> onInteract;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

} // namespace voxcraft::ui
