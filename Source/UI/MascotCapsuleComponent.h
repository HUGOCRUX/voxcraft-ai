#pragma once

#include "VoxCraftLookAndFeel.h"
#include "../Settings/Localization.h"
#include <BinaryData.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace voxcraft::ui
{

// Vocalings-2-Inspired Cylindrical Glass Bio-Tank featuring 6 Multi-Pose 3D VoxBot Sprites
class MascotCapsuleComponent : public juce::Component,
                               private juce::Timer
{
public:
    enum class Pose
    {
        IdleFront = 0,
        LookLeft,
        CastMagic,
        SingingHappy,
        Scanning,
        Sleep
    };

    MascotCapsuleComponent()
    {
        imgIdleFront    = loadSprite(BinaryData::voxbot_idle_front_png,    BinaryData::voxbot_idle_front_pngSize);
        imgLookLeft     = loadSprite(BinaryData::voxbot_look_left_png,     BinaryData::voxbot_look_left_pngSize);
        imgCastMagic    = loadSprite(BinaryData::voxbot_cast_magic_png,    BinaryData::voxbot_cast_magic_pngSize);
        imgSingingHappy = loadSprite(BinaryData::voxbot_singing_happy_png, BinaryData::voxbot_singing_happy_pngSize);
        imgScanning     = loadSprite(BinaryData::voxbot_scanning_png,      BinaryData::voxbot_scanning_pngSize);
        imgSleep        = loadSprite(BinaryData::voxbot_sleep_png,         BinaryData::voxbot_sleep_pngSize);

        for (size_t i = 0; i < bubbles.size(); ++i)
        {
            const float fi = static_cast<float>(i);
            bubbles[i] = {
                0.18f + std::fmod(fi * 0.23f, 0.64f),
                0.15f + std::fmod(fi * 0.17f, 0.75f),
                2.0f + std::fmod(fi * 1.1f, 3.2f),
                0.12f + std::fmod(fi * 0.05f, 0.16f)
            };
        }

        startTimerHz(30);
    }

    ~MascotCapsuleComponent() override
    {
        stopTimer();
    }

    void updateTelemetry(float rmsLevel01, bool voiced, bool bypassed, bool scanningVoice, bool aiBusy, int activeTab)
    {
        const float targetRms = std::clamp(rmsLevel01 * 2.8f, 0.0f, 1.0f);
        audioEnergy += (targetRms - audioEnergy) * 0.35f;
        isVoiced    = voiced;
        isBypassed  = bypassed;
        isScanning  = scanningVoice;
        isAiBusy    = aiBusy;
        currentTab  = activeTab;
    }

    void triggerMagicCast(float sec = 0.85f)
    {
        magicTimer = std::max(magicTimer, sec);
        bounceVel = std::max(bounceVel, 0.32f);
        repaint();
    }

    void triggerCelebrationBurst()
    {
        celebrateTimer = 1.45f;
        bounceVel = 0.48f;
        repaint();
    }

    void setAnimationQuality(int q) noexcept { animQuality = std::clamp(q, 0, 2); }

    void syncThemeColours() { repaint(); }

    // Coordinates of VoxBot's outstretched hand/antenna magic source relative to ParentComponent (PluginEditor)
    juce::Point<float> getMagicOriginInParent() const
    {
        auto b = getBoundsInParent().toFloat();
        return { b.getX() + b.getWidth() * 0.28f, b.getY() + b.getHeight() * 0.42f };
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto full = getLocalBounds().toFloat().reduced(4.0f, 4.0f);
        if (full.getWidth() < 40.0f || full.getHeight() < 80.0f)
            return;

        // Top & Bottom Brushed Steel / Polymer Bio-Tank Caps
        const float capH = std::clamp(full.getHeight() * 0.105f, 18.0f, 26.0f);
        auto topCap   = full.removeFromTop(capH);
        auto botCap   = full.removeFromBottom(capH + 4.0f);
        auto tankBody = full.reduced(6.0f, -2.0f);

        // Soft ambient glow behind capsule glass
        const juce::Colour glowCol = isBypassed ? th.textDim
                                                : (magicTimer > 0.0f ? th.accentAI
                                                                     : (isScanning ? th.amberWarn : th.accentTune));
        g.setColour(glowCol.withAlpha(isBypassed ? 0.08f : 0.18f));
        g.fillRoundedRectangle(tankBody.expanded(6.0f, 3.0f), tankBody.getWidth() * 0.42f);

        // Decorative braided side conduit cables (Vocalings-2 capsule vibe)
        for (float side : { -1.0f, 1.0f })
        {
            const float cx = (side < 0.0f) ? (tankBody.getX() - 3.0f) : (tankBody.getRight() + 3.0f);
            g.setColour(th.chromeDark.withAlpha(0.75f));
            g.drawLine(cx, topCap.getBottom() + 8.0f, cx, botCap.getY() - 8.0f, 2.5f);
            g.setColour(glowCol.withAlpha(0.45f));
            g.drawEllipse(cx - 2.5f, tankBody.getCentreY() - 2.5f, 5.0f, 5.0f, 1.2f);
        }

        // Cylindrical Turquoise / Dark Cyan Glass Chamber
        const float glassR = std::min(tankBody.getWidth() * 0.34f, 38.0f);
        {
            g.saveState();
            juce::Path glassPath;
            glassPath.addRoundedRectangle(tankBody, glassR);
            g.reduceClipRegion(glassPath);

            // Deep bioluminescent chamber gradient
            const juce::Colour topBg = isBypassed ? juce::Colour(0xFF101824) : th.bgDeep.interpolatedWith(th.accentTune, 0.14f);
            const juce::Colour midBg = isBypassed ? juce::Colour(0xFF0A111A) : th.bgPanel.interpolatedWith(th.accentTune, 0.24f);
            juce::ColourGradient chamberGrad(topBg, tankBody.getCentreX(), tankBody.getY(),
                                             midBg, tankBody.getCentreX(), tankBody.getBottom(), false);
            g.setGradientFill(chamberGrad);
            g.fillRect(tankBody);

            // Illuminated pedestal floor glow inside bottom of tank
            juce::ColourGradient floorGlow(glowCol.withAlpha(isBypassed ? 0.10f : 0.42f),
                                           tankBody.getCentreX(), tankBody.getBottom(),
                                           glowCol.withAlpha(0.0f),
                                           tankBody.getCentreX(), tankBody.getBottom() - tankBody.getHeight() * 0.45f, false);
            g.setGradientFill(floorGlow);
            g.fillEllipse(tankBody.getX() - 10.0f, tankBody.getBottom() - 48.0f, tankBody.getWidth() + 20.0f, 64.0f);

            // Subtle telemetry radar rings behind VoxBot
            const float ringR = tankBody.getWidth() * 0.36f * (1.0f + audioEnergy * 0.14f);
            g.setColour(glowCol.withAlpha(isBypassed ? 0.08f : 0.22f));
            g.drawEllipse(tankBody.getCentreX() - ringR, tankBody.getCentreY() - ringR, ringR * 2.0f, ringR * 2.0f, 1.4f);

            // Rising energy bubbles
            if (! isBypassed)
            {
                for (const auto& b : bubbles)
                {
                    const float bx = tankBody.getX() + b.xNorm * tankBody.getWidth();
                    const float by = tankBody.getY() + b.yNorm * tankBody.getHeight();
                    g.setColour(th.accentTune.brighter(0.4f).withAlpha(0.26f));
                    g.fillEllipse(bx - b.radius, by - b.radius, b.radius * 2.0f, b.radius * 2.0f);
                }
            }

            // 3D VoxBot Sprite with Hover, Tilt & Pose Crossfade
            const Pose targetPose = chooseTargetPose();
            const juce::Image& curImg  = imageForPose(targetPose);
            const juce::Image& prevImg = imageForPose(prevPose);

            const float hoverY = (animQuality < 2) ? std::sin(animPhase) * (isBypassed ? 1.5f : 5.5f) : 0.0f;
            const float squash = 1.0f + bouncePos * 0.08f + audioEnergy * 0.04f;
            const float spriteBoxW = tankBody.getWidth() * 0.94f * squash;
            const float spriteBoxH = spriteBoxW; // 320x320 square sprites
            auto spriteDest = juce::Rectangle<float>(
                tankBody.getCentreX() - spriteBoxW * 0.5f,
                tankBody.getCentreY() - spriteBoxH * 0.46f + hoverY,
                spriteBoxW,
                spriteBoxH);

            if (poseBlend < 0.99f && prevImg.isValid())
            {
                g.setOpacity(1.0f - poseBlend);
                g.drawImage(prevImg, spriteDest, juce::RectanglePlacement::centred);
            }
            if (curImg.isValid())
            {
                g.setOpacity(poseBlend);
                g.drawImage(curImg, spriteDest, juce::RectanglePlacement::centred);
            }
            g.setOpacity(1.0f);

            // Magic cast sparkle aura around VoxBot hands/head
            if (magicTimer > 0.0f && ! isBypassed)
            {
                const float pulse = std::clamp(magicTimer / 0.85f, 0.0f, 1.0f);
                const float hx = tankBody.getX() + tankBody.getWidth() * 0.25f;
                const float hy = tankBody.getY() + tankBody.getHeight() * 0.42f + hoverY;
                g.setColour(th.accentAI.withAlpha(0.38f * pulse));
                g.fillEllipse(hx - 18.0f, hy - 18.0f, 36.0f, 36.0f);
                g.setColour(th.accentTune.brighter(0.5f).withAlpha(0.85f * pulse));
                g.fillEllipse(hx - 6.0f, hy - 6.0f, 12.0f, 12.0f);
            }

            // Curved glass specular edge reflections (front layer)
            juce::ColourGradient leftGlass(juce::Colours::white.withAlpha(0.24f), tankBody.getX(), tankBody.getY(),
                                           juce::Colours::white.withAlpha(0.0f),  tankBody.getX() + 18.0f, tankBody.getY(), false);
            g.setGradientFill(leftGlass);
            g.fillRect(tankBody.getX(), tankBody.getY(), 18.0f, tankBody.getHeight());

            juce::ColourGradient rightGlass(juce::Colours::white.withAlpha(0.0f),  tankBody.getRight() - 12.0f, tankBody.getY(),
                                            juce::Colours::white.withAlpha(0.14f), tankBody.getRight(), tankBody.getY(), false);
            g.setGradientFill(rightGlass);
            g.fillRect(tankBody.getRight() - 12.0f, tankBody.getY(), 12.0f, tankBody.getHeight());

            g.restoreState();
        }

        // Glass cylinder outline rim
        g.setColour(glowCol.withAlpha(0.65f));
        g.drawRoundedRectangle(tankBody, glassR, 1.35f);

        // Machined 3D End Caps with glowing amber/cyan rim LEDs
        auto drawEndCap = [&](juce::Rectangle<float> capR, bool isBottom)
        {
            g.setColour(juce::Colours::black.withAlpha(0.35f));
            g.fillRoundedRectangle(capR.translated(0.0f, 2.0f), 9.0f);

            juce::ColourGradient metal(th.chromeLight, capR.getX(), capR.getY(),
                                       th.chromeDark,  capR.getRight(), capR.getBottom(), false);
            g.setGradientFill(metal);
            g.fillRoundedRectangle(capR, 9.0f);

            g.setColour(th.chassisBevelDark.withAlpha(0.8f));
            g.drawRoundedRectangle(capR, 9.0f, 1.15f);

            // Glowing status slit / amber LED collar
            auto ledSlit = juce::Rectangle<float>(capR.getX() + 14.0f,
                                                  isBottom ? capR.getY() + 3.0f : capR.getBottom() - 6.0f,
                                                  capR.getWidth() - 28.0f,
                                                  3.0f);
            g.setColour(isBypassed ? th.textDim.withAlpha(0.4f)
                                   : (magicTimer > 0.0f ? th.accentAI : th.amberWarn));
            g.fillRoundedRectangle(ledSlit, 1.5f);

            if (isBottom)
            {
                const juce::String moodTxt = isBypassed
                    ? voxcraft::i18n::tr(voxcraft::i18n::StrId::mascotMoodSleep)
                    : (magicTimer > 0.0f
                        ? voxcraft::i18n::tr(voxcraft::i18n::StrId::mascotMoodMagic)
                        : (isScanning ? "DNA SCAN..." : "VOXBOT AI"));
                g.setColour(th.hwTextMain);
                g.setFont(makeFont(8.8f, true));
                g.drawText(moodTxt, capR.withTrimmedTop(6.0f).toNearestInt(), juce::Justification::centred, true);
            }
        };

        drawEndCap(topCap, false);
        drawEndCap(botCap, true);
    }

private:
    static juce::Image loadSprite(const void* data, int size)
    {
        return juce::ImageCache::getFromMemory(data, size);
    }

    Pose chooseTargetPose() const noexcept
    {
        if (isBypassed)
            return Pose::Sleep;
        if (magicTimer > 0.0f)
            return Pose::CastMagic;
        if (isScanning || isAiBusy)
            return Pose::Scanning;
        if (celebrateTimer > 0.0f || (isVoiced && audioEnergy > 0.14f))
            return Pose::SingingHappy;
        if (currentTab != 0)
            return Pose::LookLeft;
        return Pose::IdleFront;
    }

    const juce::Image& imageForPose(Pose p) const noexcept
    {
        switch (p)
        {
            case Pose::LookLeft:     return imgLookLeft;
            case Pose::CastMagic:    return imgCastMagic;
            case Pose::SingingHappy: return imgSingingHappy;
            case Pose::Scanning:     return imgScanning;
            case Pose::Sleep:        return imgSleep;
            case Pose::IdleFront:
            default:                 return imgIdleFront;
        }
    }

    void timerCallback() override
    {
        constexpr float dt = 1.0f / 30.0f;
        if (animQuality < 2)
        {
            animPhase += dt * (isBypassed ? 1.0f : (magicTimer > 0.0f ? 4.4f : 2.3f));
            if (animPhase > 628.3185f) animPhase -= 628.3185f;

            for (auto& b : bubbles)
            {
                b.yNorm -= b.speed * dt * (magicTimer > 0.0f ? 1.8f : 1.0f);
                if (b.yNorm < 0.06f)
                    b.yNorm = 0.94f;
            }
        }

        if (magicTimer > 0.0f)
            magicTimer = std::max(0.0f, magicTimer - dt);
        if (celebrateTimer > 0.0f)
            celebrateTimer = std::max(0.0f, celebrateTimer - dt);

        // Simple spring bounce decay
        bounceVel += (-18.0f * bouncePos - 6.0f * bounceVel) * dt;
        bouncePos = std::clamp(bouncePos + bounceVel * dt, -0.4f, 0.6f);

        const Pose target = chooseTargetPose();
        if (target != activePose)
        {
            prevPose = activePose;
            activePose = target;
            poseBlend = 0.0f;
        }
        if (poseBlend < 1.0f)
            poseBlend = std::min(1.0f, poseBlend + dt * 5.8f);

        repaint();
    }

    struct Bubble
    {
        float xNorm = 0.5f;
        float yNorm = 0.5f;
        float radius = 3.0f;
        float speed = 0.16f;
    };

    juce::Image imgIdleFront, imgLookLeft, imgCastMagic, imgSingingHappy, imgScanning, imgSleep;
    std::array<Bubble, 8> bubbles {};

    Pose activePose = Pose::IdleFront;
    Pose prevPose   = Pose::IdleFront;
    float poseBlend = 1.0f;

    float animPhase = 0.0f;
    float audioEnergy = 0.0f;
    float magicTimer = 0.0f;
    float celebrateTimer = 0.0f;
    float bouncePos = 0.0f;
    float bounceVel = 0.0f;

    int animQuality = 0;
    int currentTab = 0;
    bool isVoiced = false;
    bool isBypassed = false;
    bool isScanning = false;
    bool isAiBusy = false;
};

} // namespace voxcraft::ui
