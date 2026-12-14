#pragma once

#include "VoxCraftLookAndFeel.h"
#include "../Settings/Localization.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace voxcraft::ui
{

// 3D Procedural Blinn-Phong / SDF Ray-Shaded VoxBot inside a Turquoise Glass Bio-Chamber
class MascotCapsuleComponent : public juce::Component
{
public:
    MascotCapsuleComponent()
    {
        for (size_t i = 0; i < bubbles.size(); ++i)
        {
            const float seed = static_cast<float>(i);
            bubbles[i].xNorm  = std::fmod(0.14f + seed * 0.213f, 0.72f) + 0.14f;
            bubbles[i].yNorm  = std::fmod(seed * 0.137f, 1.0f);
            bubbles[i].zDepth = (i % 3 == 0) ? 0.85f : ((i % 2 == 0) ? 0.50f : 0.20f); // front/mid/back parallax
            bubbles[i].radius = (1.8f + std::fmod(seed * 1.45f, 3.8f)) * (0.65f + 0.55f * bubbles[i].zDepth);
            bubbles[i].speed  = (0.0042f + std::fmod(seed * 0.0029f, 0.0068f)) * (0.75f + 0.45f * bubbles[i].zDepth);
            bubbles[i].wobblePhase = seed * 1.17f;
        }
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void updateAnimationState(float audioPeak,
                              bool voiceActive,
                              bool analyzingVoice,
                              bool listeningTalk,
                              bool thinkingAi,
                              bool presetLoaded,
                              int animQuality)
    {
        const bool wasPresetSplash = presetFlag;
        liveAudio     = liveAudio * 0.68f + std::clamp(audioPeak * 1.85f, 0.0f, 1.0f) * 0.32f;
        talkingFlag   = voiceActive || listeningTalk;
        analyzingFlag = analyzingVoice;
        listeningFlag = listeningTalk;
        thinkingFlag  = thinkingAi;
        presetFlag    = presetLoaded;

        if (presetLoaded && ! wasPresetSplash)
            triggerCelebrationBurst();

        // Smooth cursor tracking lerp
        lookX += (targetLookX - lookX) * 0.18f;
        lookY += (targetLookY - lookY) * 0.18f;

        if (animQuality == 2) // Static low-CPU mode
        {
            repaint();
            return;
        }

        const float stepScale = (animQuality == 1) ? 2.1f : 1.0f;
        phase += (talkingFlag || thinkingFlag || analyzingFlag) ? (0.095f * stepScale) : (0.048f * stepScale);
        if (phase > 628.3185f) phase -= 628.3185f;

        // Spring antennae physics
        const float hoverVel = std::cos(phase * 0.9f) * ((talkingFlag || analyzingFlag) ? 1.4f : 0.65f);
        antennaSpring += (-hoverVel * 0.45f - antennaSpring) * 0.22f;

        // Natural blink cycle every ~3.8 seconds
        blinkTimer += 0.016f * stepScale;
        if (blinkTimer > 3.8f) blinkTimer = 0.0f;

        // Rising 3D bubbles
        const float speedMul = (thinkingFlag || listeningFlag ? 2.2f : (talkingFlag ? 1.55f : 1.0f)) * stepScale;
        for (auto& b : bubbles)
        {
            b.yNorm -= b.speed * speedMul;
            b.wobblePhase += 0.07f * stepScale;
            if (b.yNorm < -0.05f)
            {
                b.yNorm = 1.05f;
                b.xNorm = 0.15f + 0.70f * std::fmod(b.xNorm + 0.31f, 1.0f);
            }
        }

        // Update sparkle burst particles
        for (auto& p : particles)
        {
            if (p.life > 0.0f)
            {
                p.x += p.vx * stepScale;
                p.y += p.vy * stepScale;
                p.vy += 0.05f * stepScale;
                p.life = std::max(0.0f, p.life - 0.025f * stepScale);
            }
        }

        repaint();
    }

    void triggerCelebrationBurst()
    {
        for (size_t i = 0; i < particles.size(); ++i)
        {
            const float ang = (static_cast<float>(i) / static_cast<float>(particles.size())) * 6.2831853f + 0.25f;
            const float spd = 1.1f + 1.8f * std::fmod(static_cast<float>(i) * 0.37f, 1.0f);
            particles[i].x = 0.0f;
            particles[i].y = 0.0f;
            particles[i].vx = std::cos(ang) * spd;
            particles[i].vy = std::sin(ang) * spd - 0.8f;
            particles[i].life = 1.0f;
        }
        repaint();
    }

    void syncThemeColours()
    {
        cachedW = -1; // force sprite regeneration
        cachedH = -1;
        repaint();
    }

    void refreshLocalizedStrings()
    {
        repaint();
    }

    void mouseMove(const juce::MouseEvent& e) override
    {
        const float nx = std::clamp((static_cast<float>(e.x) / std::max(1.0f, static_cast<float>(getWidth()))) * 2.0f - 1.0f, -1.0f, 1.0f);
        const float ny = std::clamp((static_cast<float>(e.y) / std::max(1.0f, static_cast<float>(getHeight()))) * 2.0f - 1.0f, -1.0f, 1.0f);
        targetLookX = nx;
        targetLookY = ny;
    }

    void mouseExit(const juce::MouseEvent&) override
    {
        targetLookX = 0.0f;
        targetLookY = 0.0f;
    }

    void mouseDown(const juce::MouseEvent&) override
    {
        triggerCelebrationBurst();
    }

    void paint(juce::Graphics& g) override
    {
        ensureCachedSprites();

        const auto th = currentTheme();
        auto area = getLocalBounds().toFloat();
        const float cx = area.getCentreX();
        const float botY = area.getBottom();

        // Twin curved 3D braided cables emerging behind the bottom saucer pedestal
        for (float side : { -1.0f, 1.0f })
        {
            juce::Path hose;
            const float hx = cx + side * 48.0f;
            const float hy = botY - 22.0f;
            hose.startNewSubPath(hx, hy);
            hose.cubicTo(hx + side * 26.0f, hy - 8.0f, hx + side * 28.0f, botY + 8.0f, area.getCentreX() + side * (area.getWidth() * 0.48f), botY - 4.0f);

            g.setColour(juce::Colours::black.withAlpha(0.32f));
            g.strokePath(hose, juce::PathStrokeType(9.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                         juce::AffineTransform::translation(0.0f, 2.5f));
            juce::ColourGradient hoseG(th.chromeLight.darker(0.15f), hx, hy - 6.0f, th.chromeDark.darker(0.3f), hx, hy + 12.0f, false);
            g.setGradientFill(hoseG);
            g.strokePath(hose, juce::PathStrokeType(7.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(juce::Colours::white.withAlpha(0.32f));
            g.strokePath(hose, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                         juce::AffineTransform::translation(0.0f, -1.6f));
        }

        // Draw pre-rendered 3D bio-chamber background (glass body, chrome endcaps, floor caustics)
        if (chamberBgImg.isValid())
            g.drawImageWithin(chamberBgImg, 0, 0, getWidth(), getHeight(), juce::RectanglePlacement::stretchToFit, false);

        // Determine active neon bio-mood color & localized label
        juce::Colour stateCol = th.accentTune;
        juce::String stateLabel = voxcraft::i18n::tr(voxcraft::i18n::StrId::moodIdle);
        if (listeningFlag)
        {
            stateCol = th.danger;
            stateLabel = voxcraft::i18n::tr(voxcraft::i18n::StrId::moodTalk);
        }
        else if (analyzingFlag)
        {
            stateCol = th.amberWarn;
            stateLabel = voxcraft::i18n::tr(voxcraft::i18n::StrId::moodAnalyze);
        }
        else if (thinkingFlag)
        {
            stateCol = th.accentSpace;
            stateLabel = voxcraft::i18n::tr(voxcraft::i18n::StrId::moodThink);
        }
        else if (presetFlag)
        {
            stateCol = th.accentAI;
            stateLabel = voxcraft::i18n::tr(voxcraft::i18n::StrId::moodReady);
        }
        else if (talkingFlag)
        {
            stateCol = th.accentClean;
            stateLabel = voxcraft::i18n::tr(voxcraft::i18n::StrId::moodActive);
        }

        const auto glassR = getGlassBounds();

        // Clip fluid dynamics inside turquoise chamber cylinder
        {
            juce::Graphics::ScopedSaveState clipState(g);
            g.reduceClipRegion(glassR.reduced(3.5f, 3.5f).toNearestInt());

            // Volumetric glowing mist wave inside chamber
            const float glowShift = std::sin(phase * 0.7f) * 8.0f;
            juce::ColourGradient chamberGlow(
                stateCol.withAlpha(0.24f + liveAudio * 0.20f), cx + glowShift, glassR.getCentreY() + 18.0f,
                juce::Colours::transparentBlack, cx, glassR.getY(), true);
            g.setGradientFill(chamberGlow);
            g.fillEllipse(glassR.expanded(10.0f, -10.0f));

            // Back-plane bubbles (behind VoxBot)
            drawBubblesLayer(g, glassR, stateCol, false);

            // Calculate 3D VoxBot hover position & gentle levitation tilt
            const float hoverY = std::sin(phase * 0.9f) * (talkingFlag ? 6.8f : 4.2f) - liveAudio * 4.5f;
            const float hoverX = std::sin(phase * 0.43f) * 2.4f + lookX * 3.0f;
            const float tiltRad = std::sin(phase * 0.55f) * 0.045f + lookX * 0.055f;
            const float botScale = std::min(glassR.getWidth() / 138.0f, glassR.getHeight() / 186.0f);
            const float botCx = glassR.getCentreX() + hoverX;
            const float botCy = glassR.getCentreY() + 4.0f + hoverY;

            // Shadow caustic ring cast onto floor pod
            const float shadowW = 54.0f - hoverY * 1.1f;
            g.setColour(juce::Colours::black.withAlpha(0.38f));
            g.fillEllipse(botCx - shadowW * 0.5f, glassR.getBottom() - 16.0f, shadowW, 11.0f);
            g.setColour(stateCol.withAlpha(0.28f + liveAudio * 0.3f));
            g.fillEllipse(botCx - shadowW * 0.42f, glassR.getBottom() - 15.0f, shadowW * 0.84f, 8.0f);

            // Transform canvas to draw tilted 3D VoxBot
            {
                juce::Graphics::ScopedSaveState botTf(g);
                g.addTransform(juce::AffineTransform::rotation(tiltRad, botCx, botCy));

                // Thruster plasma cone beneath hover pod
                const float thLen = (24.0f + 18.0f * liveAudio + 5.0f * std::sin(phase * 4.5f)) * botScale;
                const float podY = botCy + 34.0f * botScale;
                juce::Path cone;
                cone.addTriangle(botCx - 16.0f * botScale, podY,
                                 botCx + 16.0f * botScale, podY,
                                 botCx, podY + thLen);
                juce::ColourGradient thGrad(stateCol.brighter(0.35f).withAlpha(0.75f), botCx, podY,
                                            stateCol.withAlpha(0.0f), botCx, podY + thLen, false);
                g.setGradientFill(thGrad);
                g.fillPath(cone);

                // Dual curved spring antennae above head dome
                for (float side : { -1.0f, 1.0f })
                {
                    const float ax0 = botCx + side * 16.0f * botScale;
                    const float ay0 = botCy - 36.0f * botScale;
                    const float ax1 = ax0 + side * 9.0f * botScale + std::sin(phase * 1.8f + side) * 2.0f;
                    const float ay1 = ay0 - (14.0f + antennaSpring * 3.5f) * botScale;

                    g.setColour(th.chromeLight);
                    juce::Path ant;
                    ant.startNewSubPath(ax0, ay0);
                    ant.quadraticTo(ax0 + side * 2.0f, (ay0 + ay1) * 0.5f, ax1, ay1);
                    g.strokePath(ant, juce::PathStrokeType(2.2f * botScale));

                    const float orbR = (3.4f + (thinkingFlag ? 0.8f * std::sin(phase * 4.0f) : 0.0f)) * botScale;
                    g.setColour(stateCol.withAlpha(0.45f));
                    g.fillEllipse(ax1 - orbR * 2.0f, ay1 - orbR * 2.0f, orbR * 4.0f, orbR * 4.0f);
                    g.setColour(stateCol.brighter(0.45f));
                    g.fillEllipse(ax1 - orbR, ay1 - orbR, orbR * 2.0f, orbR * 2.0f);
                }

                // Draw pre-shaded 3D Blinn-Phong VoxBot body/visor/pod sprite
                if (botBodyImg.isValid())
                {
                    const float drawW = 128.0f * botScale;
                    const float drawH = 148.0f * botScale;
                    g.drawImage(botBodyImg,
                                juce::Rectangle<float>(botCx - drawW * 0.5f, botCy - drawH * 0.52f, drawW, drawH));
                }

                // Dynamic facial expression inside 3D glossy dark visor
                const float eyeOffsetX = lookX * 5.2f * botScale;
                const float eyeOffsetY = lookY * 2.6f * botScale;
                const float visorCy = botCy - 17.5f * botScale + eyeOffsetY;
                const float eyeSep  = 11.5f * botScale;
                const bool blinking = (blinkTimer > 3.66f);

                for (float side : { -1.0f, 1.0f })
                {
                    const float ex = botCx + side * eyeSep + eyeOffsetX;
                    const float ew = 7.8f * botScale;
                    const float eh = blinking ? 1.6f * botScale : (8.4f + liveAudio * 2.0f) * botScale;

                    g.setColour(stateCol.withAlpha(0.38f));
                    g.fillEllipse(ex - ew * 0.9f, visorCy - eh * 0.9f, ew * 1.8f, eh * 1.8f);

                    g.setColour(stateCol.brighter(0.35f));
                    g.fillRoundedRectangle(ex - ew * 0.5f, visorCy - eh * 0.5f, ew, eh, std::min(ew, eh) * 0.45f);

                    if (! blinking)
                    {
                        g.setColour(juce::Colours::white.withAlpha(0.92f));
                        g.fillEllipse(ex - ew * 0.22f, visorCy - eh * 0.30f, 2.2f * botScale, 2.2f * botScale);
                    }
                }

                // Reactive singing / EQ wave mouth inside visor
                const float mouthY = botCy - 6.0f * botScale + eyeOffsetY * 0.5f;
                if (talkingFlag || liveAudio > 0.08f)
                {
                    constexpr int kBars = 7;
                    for (int b = 0; b < kBars; ++b)
                    {
                        const float env = 1.0f - std::abs(b - 3) / 3.8f;
                        const float amp = (2.0f + 7.5f * std::max(liveAudio, talkingFlag ? 0.35f : 0.0f)
                                           * (0.55f + 0.45f * std::sin(phase * 3.5f + b * 1.3f))) * env * botScale;
                        const float bx = botCx + (static_cast<float>(b) - 3.0f) * 3.3f * botScale;
                        g.setColour(stateCol.brighter(0.25f));
                        g.fillRoundedRectangle(bx - 1.1f * botScale, mouthY - amp * 0.5f,
                                               2.2f * botScale, std::max(2.0f * botScale, amp), 1.0f * botScale);
                    }
                }
                else
                {
                    juce::Path smile;
                    smile.startNewSubPath(botCx - 7.5f * botScale, mouthY - 0.8f * botScale);
                    smile.quadraticTo(botCx, mouthY + 3.8f * botScale, botCx + 7.5f * botScale, mouthY - 0.8f * botScale);
                    g.setColour(stateCol.brighter(0.2f));
                    g.strokePath(smile, juce::PathStrokeType(1.7f * botScale, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                }

                // Chest plasma VU core bar
                const float coreW = 16.0f * botScale;
                const float coreH = 5.5f * botScale;
                const float coreY = botCy + 13.5f * botScale;
                g.setColour(stateCol.withAlpha(0.32f));
                g.fillRoundedRectangle(botCx - coreW * 0.65f, coreY - 2.0f, coreW * 1.3f, coreH + 4.0f, 3.0f);
                g.setColour(stateCol.brighter(0.35f));
                g.fillRoundedRectangle(botCx - coreW * 0.5f, coreY, coreW, coreH, 2.5f);
            }

            // Front-plane depth bubbles (in front of VoxBot)
            drawBubblesLayer(g, glassR, stateCol, true);

            // Celebration / click sparkle burst particles
            for (const auto& p : particles)
            {
                if (p.life > 0.01f)
                {
                    const float px = glassR.getCentreX() + p.x * 16.0f;
                    const float py = glassR.getCentreY() - 10.0f + p.y * 16.0f;
                    const float r = 2.6f * p.life;
                    g.setColour(stateCol.brighter(0.45f).withAlpha(p.life));
                    g.fillEllipse(px - r, py - r, r * 2.0f, r * 2.0f);
                }
            }

            // Specular curved glass highlight reflections over cylinder
            juce::Path glareL;
            glareL.addRoundedRectangle(glassR.getX() + 9.0f, glassR.getY() + 10.0f, 9.0f, glassR.getHeight() - 24.0f, 4.5f);
            juce::ColourGradient glG(juce::Colours::white.withAlpha(0.28f), glassR.getX(), glassR.getY(),
                                     juce::Colours::white.withAlpha(0.03f), glassR.getX() + 18.0f, glassR.getBottom(), false);
            g.setGradientFill(glG);
            g.fillPath(glareL);

            g.setColour(juce::Colours::white.withAlpha(0.11f));
            g.fillRoundedRectangle(glassR.getRight() - 14.0f, glassR.getY() + 16.0f, 4.5f, glassR.getHeight() - 36.0f, 2.2f);
        }

        // Top & bottom metallic ring LED pulses around end-caps
        g.setColour(stateCol.withAlpha(0.75f));
        g.fillRoundedRectangle(glassR.getX() + 10.0f, glassR.getY() - 3.0f, glassR.getWidth() - 20.0f, 3.0f, 1.5f);

        // Localized Mood Badge inside bottom pedestal
        auto statusPill = area.removeFromBottom(23.0f).reduced(24.0f, 2.0f);
        g.setColour(th.bgDeep.withAlpha(0.94f));
        g.fillRoundedRectangle(statusPill, 10.0f);
        g.setColour(stateCol.withAlpha(0.82f));
        g.drawRoundedRectangle(statusPill, 10.0f, 1.15f);

        const float dotR = 3.2f;
        g.setColour(stateCol);
        g.fillEllipse(statusPill.getX() + 9.0f, statusPill.getCentreY() - dotR, dotR * 2.0f, dotR * 2.0f);

        g.setColour(th.textMain);
        g.setFont(makeFont(9.5f, true));
        auto txtR = statusPill.withTrimmedLeft(18.0f);
        g.drawText(stateLabel, txtR.toNearestInt(), juce::Justification::centred, true);
    }

private:
    struct Bubble
    {
        float xNorm = 0.5f;
        float yNorm = 0.5f;
        float zDepth = 0.5f;
        float radius = 3.0f;
        float speed  = 0.006f;
        float wobblePhase = 0.0f;
    };

    struct BurstParticle
    {
        float x = 0.0f, y = 0.0f, vx = 0.0f, vy = 0.0f, life = 0.0f;
    };

    juce::Rectangle<float> getGlassBounds() const
    {
        auto b = getLocalBounds().toFloat().reduced(8.0f, 6.0f);
        b.removeFromTop(26.0f);    // top chrome cap
        b.removeFromBottom(36.0f); // bottom pedestal & label
        return b;
    }

    void drawBubblesLayer(juce::Graphics& g, juce::Rectangle<float> glassR, juce::Colour glowCol, bool frontPlane) const
    {
        for (const auto& b : bubbles)
        {
            const bool isFront = (b.zDepth >= 0.5f);
            if (isFront != frontPlane)
                continue;

            const float bx = glassR.getX() + b.xNorm * glassR.getWidth() + std::sin(b.wobblePhase) * (2.5f * b.zDepth);
            const float by = glassR.getY() + b.yNorm * glassR.getHeight();
            const float r  = b.radius;

            juce::ColourGradient bg(juce::Colours::white.withAlpha(0.65f * b.zDepth), bx - r * 0.35f, by - r * 0.35f,
                                    glowCol.withAlpha(0.18f + 0.18f * b.zDepth), bx + r, by + r, true);
            g.setGradientFill(bg);
            g.fillEllipse(bx - r, by - r, r * 2.0f, r * 2.0f);
            g.setColour(glowCol.brighter(0.35f).withAlpha(0.45f * b.zDepth));
            g.drawEllipse(bx - r, by - r, r * 2.0f, r * 2.0f, 0.85f);
        }
    }

    void ensureCachedSprites()
    {
        const int w = std::max(1, getWidth());
        const int h = std::max(1, getHeight());
        const int thIdx = getActiveThemeIndex();
        if (w == cachedW && h == cachedH && thIdx == cachedTheme && chamberBgImg.isValid() && botBodyImg.isValid())
            return;

        cachedW = w;
        cachedH = h;
        cachedTheme = thIdx;
        renderChamberSprite(w, h);
        render3DBotSprite();
    }

    void renderChamberSprite(int w, int h)
    {
        const auto th = currentTheme();
        chamberBgImg = juce::Image(juce::Image::ARGB, w, h, true);
        juce::Graphics g(chamberBgImg);

        const auto glassR = getGlassBounds();
        const float cx = glassR.getCentreX();

        // Outer metallic frame pillars (thin brushed chrome cage rails)
        for (float side : { -1.0f, 1.0f })
        {
            const float rx = (side < 0) ? glassR.getX() - 3.0f : glassR.getRight() - 1.5f;
            juce::ColourGradient railG(th.chromeLight, rx, glassR.getY(), th.chromeDark, rx + 4.5f, glassR.getY(), false);
            g.setGradientFill(railG);
            g.fillRoundedRectangle(rx, glassR.getY() - 2.0f, 4.5f, glassR.getHeight() + 4.0f, 2.2f);
        }

        // Illuminated Turquoise Glass Chamber Fluid Base
        const juce::Colour fluidTop = juce::Colour(0xFF0A3240);
        const juce::Colour fluidMid = juce::Colour(0xFF0E5E6E);
        const juce::Colour fluidBot = juce::Colour(0xFF06232E);
        juce::ColourGradient glassGrad(fluidTop, glassR.getX(), glassR.getY(), fluidBot, glassR.getRight(), glassR.getBottom(), false);
        glassGrad.addColour(0.28, fluidMid);
        glassGrad.addColour(0.72, fluidMid.interpolatedWith(th.accentClean, 0.22f));
        g.setGradientFill(glassGrad);
        g.fillRoundedRectangle(glassR, 14.0f);

        // Vertical glass edge dark Fresnel bezel
        g.setColour(th.bezelDark.withAlpha(0.75f));
        g.drawRoundedRectangle(glassR, 14.0f, 2.0f);
        g.setColour(th.accentClean.withAlpha(0.32f));
        g.drawRoundedRectangle(glassR.reduced(1.5f), 13.0f, 1.0f);

        // Brushed 3D Cylindrical Top End-Cap
        auto topCap = juce::Rectangle<float>(glassR.getX() - 4.0f, glassR.getY() - 24.0f, glassR.getWidth() + 8.0f, 26.0f);
        juce::ColourGradient capH(th.chromeDark, topCap.getX(), topCap.getY(), th.chromeDark, topCap.getRight(), topCap.getY(), false);
        capH.addColour(0.35, th.chromeLight);
        capH.addColour(0.55, th.chromeLight.brighter(0.25f));
        g.setGradientFill(capH);
        g.fillRoundedRectangle(topCap, 9.0f);
        g.setColour(th.bezelDark.withAlpha(0.65f));
        g.drawRoundedRectangle(topCap, 9.0f, 1.2f);

        // Amber cooling ribs on top cap
        for (int i = 0; i < 3; ++i)
        {
            const float ribY = topCap.getY() + 6.0f + static_cast<float>(i) * 5.0f;
            g.setColour(th.bezelDark.withAlpha(0.45f));
            g.fillRoundedRectangle(topCap.getX() + 14.0f, ribY, topCap.getWidth() - 28.0f, 2.4f, 1.2f);
        }

        // Brushed 3D Cylindrical Bottom Saucer Pedestal
        auto botCap = juce::Rectangle<float>(glassR.getX() - 8.0f, glassR.getBottom() - 2.0f, glassR.getWidth() + 16.0f, 34.0f);
        g.setColour(juce::Colours::black.withAlpha(0.32f));
        g.fillRoundedRectangle(botCap.translated(0.0f, 2.5f), 11.0f);
        g.setGradientFill(capH);
        g.fillRoundedRectangle(botCap, 11.0f);
        g.setColour(th.bezelDark.withAlpha(0.75f));
        g.drawRoundedRectangle(botCap, 11.0f, 1.2f);

        // Glowing amber & cyan corner status rivets on endcaps
        for (float rx : { topCap.getX() + 12.0f, topCap.getRight() - 16.0f })
        {
            g.setColour(th.amberWarn);
            g.fillEllipse(rx, topCap.getCentreY() - 2.5f, 5.0f, 5.0f);
        }
        juce::ignoreUnused(cx);
    }

    void render3DBotSprite()
    {
        // High-detail procedural SDF Blinn-Phong 3D VoxBot sprite (transparent ARGB, member-owned)
        constexpr int W = 160;
        constexpr int H = 186;
        botBodyImg = juce::Image(juce::Image::ARGB, W, H, true);
        juce::Image::BitmapData bmp(botBodyImg, juce::Image::BitmapData::writeOnly);

        auto sdRoundBox = [](float px, float py, float pz, float bx, float by, float bz, float r) -> float
        {
            const float qx = std::abs(px) - bx;
            const float qy = std::abs(py) - by;
            const float qz = std::abs(pz) - bz;
            const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f), oz = std::max(qz, 0.0f);
            return std::sqrt(ox * ox + oy * oy + oz * oz) + std::min(std::max({ qx, qy, qz }), 0.0f) - r;
        };

        auto sdHead = [&](float x, float y, float z) -> float
        {
            return sdRoundBox(x, y + 0.25f, z, 0.28f, 0.16f, 0.24f, 0.22f);
        };
        auto sdTorso = [&](float x, float y, float z) -> float
        {
            return sdRoundBox(x, y - 0.18f, z, 0.18f, 0.16f, 0.16f, 0.14f);
        };
        auto sdEar = [&](float x, float y, float z) -> float
        {
            const float ax = std::abs(x) - 0.49f;
            const float dy = y + 0.25f;
            return std::sqrt(ax * ax + dy * dy + z * z) - 0.12f;
        };
        auto sdPod = [&](float x, float y, float z) -> float
        {
            return sdRoundBox(x, y - 0.47f, z, 0.34f, 0.025f, 0.34f, 0.08f);
        };

        auto mapScene = [&](float x, float y, float z, int& outMat) -> float
        {
            const float dH = sdHead(x, y, z);
            const float dT = sdTorso(x, y, z);
            const float dE = sdEar(x, y, z);
            const float dP = sdPod(x, y, z);

            float d = dH;
            outMat = 0; // Amber-coral enamel head/torso

            // Visor inset recess on front of head
            const float dVisor = sdRoundBox(x, y + 0.24f, z - 0.39f, 0.22f, 0.10f, 0.04f, 0.07f);
            if (dVisor < 0.0f && dH < 0.04f)
                outMat = 1; // Glossy black visor

            if (dT < d) { d = dT; outMat = 0; }
            if (dE < d) { d = dE; outMat = 2; } // Brushed metallic ear-cups
            if (dP < d) { d = dP; outMat = 2; } // Chrome hover-pod
            return d;
        };

        // Light vector (top-left studio key) + view vector (0,0,1)
        const float lx = -0.45f, ly = -0.60f, lz = 0.66f;
        const float lNorm = std::sqrt(lx * lx + ly * ly + lz * lz);
        const float Lx = lx / lNorm, Ly = ly / lNorm, Lz = lz / lNorm;

        for (int py = 0; py < H; ++py)
        {
            const float ny = (static_cast<float>(py) / static_cast<float>(H - 1)) * 2.0f - 1.0f;
            for (int px = 0; px < W; ++px)
            {
                const float nx = (static_cast<float>(px) / static_cast<float>(W - 1)) * 2.0f - 1.0f;
                const float rx = nx * 0.85f;
                const float ry = ny * 0.96f;

                // Short raymarch in orthographic-perspective hybrid
                float t = 0.0f;
                int mat = 0;
                bool hit = false;
                for (int step = 0; step < 32; ++step)
                {
                    const float z = 1.15f - t;
                    const float d = mapScene(rx, ry, z, mat);
                    if (d < 0.004f) { hit = true; break; }
                    t += d * 0.9f;
                    if (t > 1.85f) break;
                }

                if (! hit)
                {
                    bmp.setPixelColour(px, py, juce::Colours::transparentBlack);
                    continue;
                }

                const float hz = 1.15f - t;
                int dummy = 0;
                const float eps = 0.008f;
                float gx = mapScene(rx + eps, ry, hz, dummy) - mapScene(rx - eps, ry, hz, dummy);
                float gy = mapScene(rx, ry + eps, hz, dummy) - mapScene(rx, ry - eps, hz, dummy);
                float gz = mapScene(rx, ry, hz + eps, dummy) - mapScene(rx, ry, hz - eps, dummy);
                const float gn = std::max(1e-5f, std::sqrt(gx * gx + gy * gy + gz * gz));
                gx /= gn; gy /= gn; gz /= gn;

                const float diff = std::max(0.0f, gx * Lx + gy * Ly + gz * Lz);
                // Halfway Blinn-Phong (View V = (0, 0, +1))
                const float hx = Lx * 0.5f, hy = Ly * 0.5f, hzVec = (Lz + 1.0f) * 0.5f;
                const float hn = std::max(1e-5f, std::sqrt(hx * hx + hy * hy + hzVec * hzVec));
                const float nDotH = std::max(0.0f, (gx * hx + gy * hy + gz * hzVec) / hn);
                const float spec = std::pow(nDotH, (mat == 1) ? 48.0f : 26.0f);
                const float fresnel = std::pow(1.0f - std::clamp(gz, 0.0f, 1.0f), 2.5f);

                float baseR = 1.0f, baseG = 0.44f, baseB = 0.26f; // Vibrant 3D Coral-Amber enamel
                if (mat == 1) // Dark obsidian glossy visor
                {
                    baseR = 0.05f; baseG = 0.08f; baseB = 0.14f;
                }
                else if (mat == 2) // Brushed chrome
                {
                    baseR = 0.80f; baseG = 0.85f; baseB = 0.90f;
                }

                const float amb = (mat == 1) ? 0.35f : 0.42f;
                const float light = amb + diff * 0.72f;
                const float specMul = (mat == 1) ? 0.70f : 0.52f;

                // Turquoise capsule rim light (0.12, 0.92, 0.88)
                const float rr = std::clamp(baseR * light + spec * specMul + fresnel * 0.14f, 0.0f, 1.0f);
                const float gg = std::clamp(baseG * light + spec * specMul + fresnel * 0.76f, 0.0f, 1.0f);
                const float bb = std::clamp(baseB * light + spec * specMul + fresnel * 0.72f, 0.0f, 1.0f);

                bmp.setPixelColour(px, py, juce::Colour::fromFloatRGBA(rr, gg, bb, 1.0f));
            }
        }
    }

    float phase = 0.0f;
    float liveAudio = 0.0f;
    float blinkTimer = 0.0f;
    float lookX = 0.0f, lookY = 0.0f;
    float targetLookX = 0.0f, targetLookY = 0.0f;
    float antennaSpring = 0.0f;

    bool talkingFlag   = false;
    bool analyzingFlag = false;
    bool listeningFlag = false;
    bool thinkingFlag  = false;
    bool presetFlag    = false;

    int cachedW = -1, cachedH = -1, cachedTheme = -1;
    juce::Image chamberBgImg;
    juce::Image botBodyImg;

    std::array<Bubble, 18> bubbles;
    std::array<BurstParticle, 16> particles;
};

} // namespace voxcraft::ui
