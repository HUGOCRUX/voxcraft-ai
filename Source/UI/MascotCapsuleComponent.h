#pragma once

#include "VoxCraftLookAndFeel.h"
#include <array>
#include <cmath>

namespace voxcraft::ui
{

// Right-side animated 3D Bio-Acoustic Containment Tube with floating VoxBot mascot & 60fps fluid physics
class MascotCapsuleComponent : public juce::Component
{
public:
    enum class Mood
    {
        Idle = 0,
        Singing,
        Analyzing,
        ListeningTalk,
        Thinking,
        PresetLoaded
    };

    MascotCapsuleComponent()
    {
        for (size_t i = 0; i < bubbles.size(); ++i)
        {
            const float f = static_cast<float>(i);
            bubbles[i].xNorm   = std::fmod(0.14f + f * 0.23f, 0.78f) + 0.11f;
            bubbles[i].yNorm   = std::fmod(f * 0.17f, 1.0f);
            bubbles[i].radius  = 2.0f + std::fmod(f * 1.3f, 5.2f);
            bubbles[i].speed   = 0.0045f + std::fmod(f * 0.0019f, 0.0085f);
            bubbles[i].phase   = f * 1.1f;
        }
    }

    void updateAnimationState(float inPeak,
                              bool voiceActive,
                              bool isScanning,
                              bool isListeningTalk,
                              bool isAiThinking,
                              bool justLoadedPreset,
                              int animationQuality)
    {
        peak = peak * 0.62f + std::clamp(inPeak, 0.0f, 1.0f) * 0.38f;
        voiceNow = voiceActive;

        if (isListeningTalk)      mood = Mood::ListeningTalk;
        else if (isScanning)      mood = Mood::Analyzing;
        else if (isAiThinking)    mood = Mood::Thinking;
        else if (justLoadedPreset) mood = Mood::PresetLoaded;
        else if (voiceActive || peak > 0.03f) mood = Mood::Singing;
        else                      mood = Mood::Idle;

        if (animationQuality >= 2) // Static
        {
            phase = 0.0f;
            repaint();
            return;
        }

        const float stepScale = (animationQuality == 1) ? 1.8f : 1.0f;
        const float phaseStep = (mood == Mood::Thinking || mood == Mood::ListeningTalk) ? 0.14f : 0.075f;
        phase += phaseStep * stepScale;
        if (phase > 62.83185f) phase -= 62.83185f;

        const float speedBoost = 1.0f + peak * 2.2f + (mood == Mood::Thinking ? 1.2f : 0.0f);
        for (auto& b : bubbles)
        {
            b.yNorm -= b.speed * speedBoost * stepScale;
            if (b.yNorm < -0.05f)
                b.yNorm += 1.10f;
        }
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto bounds = getLocalBounds().toFloat();

        const auto fluidCol = [&]() -> juce::Colour
        {
            switch (mood)
            {
                case Mood::ListeningTalk: return th.talkBg;
                case Mood::Analyzing:     return th.amberWarn;
                case Mood::Thinking:      return th.accentSpace;
                case Mood::PresetLoaded:  return th.accentTune;
                case Mood::Singing:       return th.accentAI.brighter(0.18f);
                default:                  return th.accentAI;
            }
        }();

        // Top & Bottom coiled bio-energy cables
        const float cx = bounds.getCentreX();
        const float tubeTop = bounds.getY() + 34.0f;
        const float tubeBot = bounds.getBottom() - 28.0f;
        auto drawCables = [&](float yStart, float yEnd, bool topSide)
        {
            const float dir = topSide ? -1.0f : 1.0f;
            juce::Path darkCable;
            darkCable.startNewSubPath(cx + 18.0f, yStart);
            darkCable.cubicTo(cx + 22.0f, yStart + dir * 24.0f, cx + 44.0f, yEnd - dir * 8.0f, cx + 32.0f, yEnd);
            g.setColour(th.bezelDark.darker(0.55f));
            g.strokePath(darkCable, juce::PathStrokeType(7.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(th.chromeLight.withAlpha(0.35f));
            g.strokePath(darkCable, juce::PathStrokeType(1.5f));

            juce::Path neonTube;
            neonTube.startNewSubPath(cx - 16.0f, yStart);
            neonTube.cubicTo(cx - 14.0f, yStart + dir * 24.0f, cx - 38.0f, yEnd - dir * 8.0f, cx - 26.0f, yEnd);
            g.setColour(fluidCol.withAlpha(0.28f));
            g.strokePath(neonTube, juce::PathStrokeType(10.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(th.talkBg.interpolatedWith(fluidCol, 0.45f));
            g.strokePath(neonTube, juce::PathStrokeType(5.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(juce::Colours::white.withAlpha(0.55f));
            g.strokePath(neonTube, juce::PathStrokeType(1.4f));
        };
        drawCables(tubeTop + 12.0f, bounds.getY(), true);
        drawCables(tubeBot - 12.0f, bounds.getBottom(), false);

        // Glass cylinder body rectangle
        auto cyl = bounds.withTop(tubeTop).withBottom(tubeBot).reduced(10.0f, 0.0f);
        auto capTop = cyl.removeFromTop(26.0f);
        auto capBot = cyl.removeFromBottom(26.0f);
        auto glass  = cyl.reduced(4.0f, 0.0f);

        // Soft cast shadow behind cylinder
        g.setColour(juce::Colours::black.withAlpha(0.30f));
        g.fillRoundedRectangle(glass.translated(2.0f, 3.0f), 14.0f);

        // Liquid chamber gradient background
        juce::ColourGradient liq(
            fluidCol.withAlpha(0.38f).darker(0.45f), glass.getX(), glass.getY(),
            fluidCol.withAlpha(0.68f).darker(0.18f), glass.getCentreX(), glass.getCentreY(), false);
        liq.addColour(0.5, fluidCol.withAlpha(0.75f).darker(0.30f));
        liq.addColour(1.0, th.bgDeep.interpolatedWith(fluidCol, 0.48f));
        g.setGradientFill(liq);
        g.fillRoundedRectangle(glass, 12.0f);

        // Clip interior details strictly inside glass tube
        {
            g.saveState();
            juce::Path clipP;
            clipP.addRoundedRectangle(glass.reduced(1.0f), 11.0f);
            g.reduceClipRegion(clipP);

            // Animated audio-reactive sonic rings when active
            if (peak > 0.02f || mood == Mood::ListeningTalk || mood == Mood::Analyzing || mood == Mood::Thinking)
            {
                const float rBase = 24.0f + std::fmod(phase * 14.0f, 44.0f);
                const float cyPod = glass.getCentreY() + std::sin(phase * 1.4f) * 8.0f;
                for (int r = 0; r < 2; ++r)
                {
                    const float rr = rBase + static_cast<float>(r) * 20.0f;
                    const float alpha = std::max(0.0f, 0.45f - rr / 110.0f);
                    g.setColour(fluidCol.brighter(0.5f).withAlpha(alpha));
                    g.drawEllipse(glass.getCentreX() - rr, cyPod - rr, rr * 2.0f, rr * 2.0f, 1.8f);
                }
            }

            // 18 Rising translucent liquid bubbles
            for (const auto& b : bubbles)
            {
                const float bx = glass.getX() + b.xNorm * glass.getWidth()
                               + std::sin(phase * 0.9f + b.phase) * 3.5f;
                const float by = glass.getY() + b.yNorm * glass.getHeight();
                g.setColour(fluidCol.brighter(0.6f).withAlpha(0.28f));
                g.fillEllipse(bx - b.radius, by - b.radius, b.radius * 2.0f, b.radius * 2.0f);
                g.setColour(juce::Colours::white.withAlpha(0.60f));
                g.drawEllipse(bx - b.radius, by - b.radius, b.radius * 2.0f, b.radius * 2.0f, 0.8f);
                g.fillEllipse(bx - b.radius * 0.45f, by - b.radius * 0.55f, b.radius * 0.45f, b.radius * 0.45f);
            }

            // Floating VoxBot Mascot in Chrome Hover-Pod
            const float bobY = std::sin(phase * 1.35f) * (mood == Mood::Thinking ? 9.0f : 6.0f);
            const float tilt = std::sin(phase * 0.85f) * 0.04f;
            const float mCx = glass.getCentreX();
            const float mCy = glass.getCentreY() + bobY;

            // Hover-pod thruster glow
            const float glowR = 24.0f + peak * 18.0f + 4.0f * std::sin(phase * 2.4f);
            juce::ColourGradient thrust(
                fluidCol.brighter(0.75f).withAlpha(0.75f), mCx, mCy + 26.0f,
                juce::Colours::transparentBlack, mCx, mCy + 26.0f + glowR, true);
            g.setGradientFill(thrust);
            g.fillEllipse(mCx - glowR, mCy + 14.0f, glowR * 2.0f, glowR);

            g.addTransform(juce::AffineTransform::rotation(tilt, mCx, mCy));

            // Chrome saucer lower bowl
            juce::Path bowl;
            bowl.addPieSegment(mCx - 30.0f, mCy - 2.0f, 60.0f, 38.0f, 1.5707f, 4.71238f, 0.0f);
            juce::ColourGradient bowlG(th.chromeLight, mCx - 24.0f, mCy + 4.0f, th.chromeDark, mCx + 24.0f, mCy + 28.0f, false);
            g.setGradientFill(bowlG);
            g.fillEllipse(mCx - 29.0f, mCy + 4.0f, 58.0f, 26.0f);
            g.setColour(juce::Colours::white.withAlpha(0.45f));
            g.drawEllipse(mCx - 29.0f, mCy + 4.0f, 58.0f, 26.0f, 1.2f);

            // Pod center magenta/cyan core gem
            const auto gemCol = (mood == Mood::ListeningTalk) ? th.talkBg : th.accentFx;
            g.setColour(gemCol);
            g.fillEllipse(mCx - 5.5f, mCy + 13.5f, 11.0f, 9.0f);
            g.setColour(juce::Colours::white.withAlpha(0.75f));
            g.fillEllipse(mCx - 2.8f, mCy + 14.5f, 3.5f, 3.0f);

            // Dual antennae with glowing bulbs
            const float antBounce = std::sin(phase * 2.6f) * (1.8f + peak * 4.0f);
            for (int side : { -1, 1 })
            {
                const float ax0 = mCx + static_cast<float>(side) * 11.0f;
                const float ay0 = mCy - 22.0f;
                const float ax1 = mCx + static_cast<float>(side) * 19.0f;
                const float ay1 = mCy - 35.0f + antBounce;
                g.setColour(juce::Colour(0xFFFFB703));
                g.drawLine(ax0, ay0, ax1, ay1, 2.8f);
                g.setColour(gemCol.withAlpha(0.45f));
                g.fillEllipse(ax1 - 6.5f, ay1 - 6.5f, 13.0f, 13.0f);
                g.setColour(gemCol.brighter(0.3f));
                g.fillEllipse(ax1 - 4.0f, ay1 - 4.0f, 8.0f, 8.0f);
                g.setColour(juce::Colours::white.withAlpha(0.75f));
                g.fillEllipse(ax1 - 2.0f, ay1 - 2.5f, 2.5f, 2.5f);
            }

            // Round golden-amber mascot body/head
            const float headW = 40.0f;
            const float headH = 34.0f;
            juce::ColourGradient headG(
                juce::Colour(0xFFFFDF59), mCx - 10.0f, mCy - 28.0f,
                juce::Colour(0xFFE09100), mCx + 12.0f, mCy + 8.0f, false);
            g.setGradientFill(headG);
            g.fillEllipse(mCx - headW * 0.5f, mCy - 25.0f, headW, headH);
            g.setColour(juce::Colour(0xFF9C5E00));
            g.drawEllipse(mCx - headW * 0.5f, mCy - 25.0f, headW, headH, 1.3f);

            // Tiny paws gripping saucer rim
            g.setColour(juce::Colour(0xFFFFCF38));
            g.fillEllipse(mCx - 17.0f, mCy + 3.0f, 9.0f, 6.5f);
            g.fillEllipse(mCx + 8.0f, mCy + 3.0f, 9.0f, 6.5f);

            // Expressive Eyes & Smile
            const bool blink = (std::sin(phase * 0.42f) > 0.985f);
            g.setColour(juce::Colour(0xFF2B1206));
            if (mood == Mood::PresetLoaded)
            {
                // Happy ^ ^ celebratory eyes
                for (int side : { -1, 1 })
                {
                    juce::Path arc;
                    const float ex = mCx + static_cast<float>(side) * 8.0f;
                    arc.addCentredArc(ex, mCy - 7.0f, 5.0f, 4.5f, 0.0f, -1.2f, 1.2f, true);
                    g.strokePath(arc, juce::PathStrokeType(2.2f));
                }
            }
            else if (blink)
            {
                g.drawLine(mCx - 12.0f, mCy - 9.0f, mCx - 4.0f, mCy - 9.0f, 2.0f);
                g.drawLine(mCx + 4.0f, mCy - 9.0f, mCx + 12.0f, mCy - 9.0f, 2.0f);
            }
            else
            {
                const float eyeH = (mood == Mood::Thinking) ? 4.2f : (7.8f + peak * 2.5f);
                for (int side : { -1, 1 })
                {
                    const float ex = mCx + static_cast<float>(side) * 8.0f;
                    g.setColour(juce::Colours::white);
                    g.fillEllipse(ex - 4.8f, mCy - 12.5f, 9.6f, eyeH);
                    g.setColour(juce::Colour(0xFF1E0E07));
                    g.fillEllipse(ex - 2.3f, mCy - 11.0f, 4.6f, std::min(eyeH - 1.5f, 5.0f));
                }
            }

            // Cheek grin / mouth
            g.setColour(juce::Colour(0xFF2B1206));
            juce::Path smile;
            if (mood == Mood::Singing || mood == Mood::ListeningTalk)
            {
                const float openH = 3.5f + peak * 6.0f;
                g.fillEllipse(mCx - 4.5f, mCy - 2.5f, 9.0f, openH);
            }
            else
            {
                smile.startNewSubPath(mCx - 6.5f, mCy - 1.0f);
                smile.quadraticTo(mCx, mCy + 3.2f, mCx + 6.5f, mCy - 1.0f);
                g.strokePath(smile, juce::PathStrokeType(1.8f));
            }

            // Reset affine transform for glass glare
            g.restoreState();
        }

        // Glass cylindrical specular shine streaks
        g.setColour(juce::Colours::white.withAlpha(0.28f));
        g.fillRoundedRectangle(glass.getX() + 5.0f, glass.getY() + 8.0f, 5.5f, glass.getHeight() - 16.0f, 3.0f);
        g.setColour(juce::Colours::white.withAlpha(0.14f));
        g.fillRoundedRectangle(glass.getRight() - 9.0f, glass.getY() + 12.0f, 3.0f, glass.getHeight() - 24.0f, 2.0f);
        g.setColour(fluidCol.withAlpha(0.70f));
        g.drawRoundedRectangle(glass, 12.0f, 1.5f);

        // Brushed Metal End Caps with glowing LED slits
        auto drawCap = [&](juce::Rectangle<float> cBounds, bool top)
        {
            juce::ColourGradient cg(th.bezelLight, cBounds.getX(), cBounds.getY(),
                                    th.bezelDark, cBounds.getRight(), cBounds.getY(), false);
            cg.addColour(0.35, th.bezelRim);
            cg.addColour(0.70, th.bezelDark.brighter(0.2f));
            g.setGradientFill(cg);
            g.fillRoundedRectangle(cBounds, 7.0f);
            g.setColour(th.bezelDark.darker(0.4f));
            g.drawRoundedRectangle(cBounds, 7.0f, 1.2f);

            const float ledY = top ? (cBounds.getBottom() - 6.0f) : (cBounds.getY() + 3.5f);
            g.setColour(fluidCol.brighter(0.4f).withAlpha(0.85f));
            g.fillRoundedRectangle(cBounds.getX() + 10.0f, ledY, 14.0f, 3.0f, 1.5f);
            g.fillRoundedRectangle(cBounds.getRight() - 24.0f, ledY, 14.0f, 3.0f, 1.5f);
        };
        drawCap(capTop, true);
        drawCap(capBot, false);

        // Mood status caption pill at bottom inside glass
        const juce::String moodTxt = [&]() -> juce::String
        {
            switch (mood)
            {
                case Mood::ListeningTalk: return "OUVINDO TALK...";
                case Mood::Analyzing:     return "ANALISE VOCAL...";
                case Mood::Thinking:      return "IA A MISTURAR...";
                case Mood::PresetLoaded:  return "PRESET PRONTO";
                case Mood::Singing:       return "VOZ ATIVA";
                default:                  return "VOXBOT AI";
            }
        }();
        auto badgeR = glass.removeFromBottom(20.0f).reduced(10.0f, 2.0f);
        g.setColour(th.bgDeep.withAlpha(0.78f));
        g.fillRoundedRectangle(badgeR, 6.0f);
        g.setColour(fluidCol.brighter(0.35f));
        g.setFont(makeFont(8.8f, true));
        g.drawText(moodTxt, badgeR, juce::Justification::centred);
    }

private:
    struct Bubble
    {
        float xNorm = 0.5f;
        float yNorm = 0.5f;
        float radius = 3.0f;
        float speed = 0.006f;
        float phase = 0.0f;
    };

    std::array<Bubble, 18> bubbles {};
    float phase = 0.0f;
    float peak  = 0.0f;
    bool  voiceNow = false;
    Mood  mood = Mood::Idle;
};

} // namespace voxcraft::ui
