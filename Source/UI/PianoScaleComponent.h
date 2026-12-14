#pragma once

#include "VoxCraftLookAndFeel.h"
#include "../DSP/PitchDetector.h"
#include "../Parameters.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <cstdint>

namespace voxcraft::ui
{

// Interactive 1-Octave (C..B) Piano Keyboard synced to Tune Key, Scale, and Custom Note Mask
class PianoScaleComponent : public juce::Component,
                            public juce::SettableTooltipClient
{
public:
    explicit PianoScaleComponent(juce::AudioProcessorValueTreeState& state)
        : apvts(state)
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void updateLiveNotes(float detectedMidi, float targetMidi, bool isVoiced)
    {
        detNote = isVoiced ? ((static_cast<int>(std::round(detectedMidi)) % 12 + 12) % 12) : -1;
        tgtNote = isVoiced ? ((static_cast<int>(std::round(targetMidi)) % 12 + 12) % 12) : -1;
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto b = getLocalBounds().toFloat();
        g.setColour(th.bgDeep);
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(th.borderLight.withAlpha(0.75f));
        g.drawRoundedRectangle(b.reduced(0.5f), 8.0f, 1.0f);

        auto area = b.reduced(6.0f, 6.0f);
        const int keyIdx   = static_cast<int>(std::round(apvts.getRawParameterValue(voxcraft::params::ids::tuneKey)->load()));
        const int scaleIdx = static_cast<int>(std::round(apvts.getRawParameterValue(voxcraft::params::ids::tuneScale)->load()));
        const uint16_t mask = static_cast<uint16_t>(std::clamp(static_cast<int>(
            std::round(apvts.getRawParameterValue(voxcraft::params::ids::tuneNoteMask)->load())), 0, 4095));

        static constexpr std::array<int, 7> whiteNotes { 0, 2, 4, 5, 7, 9, 11 };
        static constexpr std::array<int, 5> blackNotes { 1, 3, 6, 8, 10 };
        static constexpr std::array<float, 5> blackOffsets { 0.65f, 1.65f, 3.65f, 4.65f, 5.65f };
        static constexpr std::array<const char*, 12> noteNames { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

        const float wKeyW = area.getWidth() / 7.0f;

        // Draw 7 white keys first
        for (int i = 0; i < 7; ++i)
        {
            const int pc = whiteNotes[static_cast<size_t>(i)];
            const bool active = voxcraft::dsp::PitchDetector::isMidiInScale(pc, keyIdx, scaleIdx, mask);
            const bool isTgt  = (tgtNote == pc);
            const bool isDet  = (detNote == pc);
            auto kr = juce::Rectangle<float>(area.getX() + static_cast<float>(i) * wKeyW + 1.0f,
                                             area.getY(), wKeyW - 2.0f, area.getHeight());

            juce::Colour fill = active ? th.accentTune.withAlpha(0.24f) : th.bgInput;
            if (isTgt) fill = th.accentTune.withAlpha(0.75f);
            g.setColour(fill);
            g.fillRoundedRectangle(kr, 4.0f);

            g.setColour(isTgt ? juce::Colours::white
                              : (isDet ? th.amberWarn : (active ? th.accentTune.withAlpha(0.85f) : th.border)));
            g.drawRoundedRectangle(kr, 4.0f, isDet ? 2.0f : 1.0f);

            g.setColour(active ? (isTgt ? th.bgDeep : th.textMain) : th.textDim);
            g.setFont(makeFont(9.5f, true));
            g.drawText(noteNames[static_cast<size_t>(pc)], kr.removeFromBottom(16.0f), juce::Justification::centred);
        }

        // Draw 5 black keys on top
        const float bKeyW = wKeyW * 0.62f;
        const float bKeyH = area.getHeight() * 0.56f;
        for (int i = 0; i < 5; ++i)
        {
            const int pc = blackNotes[static_cast<size_t>(i)];
            const bool active = voxcraft::dsp::PitchDetector::isMidiInScale(pc, keyIdx, scaleIdx, mask);
            const bool isTgt  = (tgtNote == pc);
            const bool isDet  = (detNote == pc);
            const float bx = area.getX() + blackOffsets[static_cast<size_t>(i)] * wKeyW + (wKeyW - bKeyW) * 0.12f;
            auto kr = juce::Rectangle<float>(bx, area.getY(), bKeyW, bKeyH);

            juce::Colour fill = active ? th.accentTune.darker(0.25f) : th.bgDeep;
            if (isTgt) fill = th.accentTune;
            g.setColour(fill);
            g.fillRoundedRectangle(kr, 3.5f);

            g.setColour(isTgt ? juce::Colours::white
                              : (isDet ? th.amberWarn : (active ? th.accentTune : th.borderLight.withAlpha(0.5f))));
            g.drawRoundedRectangle(kr, 3.5f, isDet ? 2.0f : 1.0f);

            g.setColour(active ? th.textMain : th.textDim.withAlpha(0.6f));
            g.setFont(makeFont(7.8f, true));
            g.drawText(noteNames[static_cast<size_t>(pc)], kr.removeFromBottom(13.0f), juce::Justification::centred);
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        auto area = getLocalBounds().toFloat().reduced(6.0f, 6.0f);
        const float wKeyW = area.getWidth() / 7.0f;
        const float bKeyW = wKeyW * 0.62f;
        const float bKeyH = area.getHeight() * 0.56f;

        static constexpr std::array<int, 7> whiteNotes { 0, 2, 4, 5, 7, 9, 11 };
        static constexpr std::array<int, 5> blackNotes { 1, 3, 6, 8, 10 };
        static constexpr std::array<float, 5> blackOffsets { 0.65f, 1.65f, 3.65f, 4.65f, 5.65f };

        int clickedPc = -1;
        for (int i = 0; i < 5; ++i)
        {
            const float bx = area.getX() + blackOffsets[static_cast<size_t>(i)] * wKeyW + (wKeyW - bKeyW) * 0.12f;
            juce::Rectangle<float> kr(bx, area.getY(), bKeyW, bKeyH);
            if (kr.contains(e.position))
            {
                clickedPc = blackNotes[static_cast<size_t>(i)];
                break;
            }
        }
        if (clickedPc < 0)
        {
            const int wi = std::clamp(static_cast<int>((e.position.x - area.getX()) / wKeyW), 0, 6);
            clickedPc = whiteNotes[static_cast<size_t>(wi)];
        }

        const int keyIdx   = static_cast<int>(std::round(apvts.getRawParameterValue(voxcraft::params::ids::tuneKey)->load()));
        const int scaleIdx = static_cast<int>(std::round(apvts.getRawParameterValue(voxcraft::params::ids::tuneScale)->load()));

        uint16_t curMask = static_cast<uint16_t>(std::clamp(static_cast<int>(
            std::round(apvts.getRawParameterValue(voxcraft::params::ids::tuneNoteMask)->load())), 0, 4095));

        // Seed custom mask from active scale if switching from named scale
        if (scaleIdx < 10)
        {
            curMask = 0;
            for (int n = 0; n < 12; ++n)
                if (voxcraft::dsp::PitchDetector::isMidiInScale(n, keyIdx, scaleIdx, 0x0FFFu))
                    curMask |= static_cast<uint16_t>(1u << n);
        }

        curMask ^= static_cast<uint16_t>(1u << clickedPc);
        if (curMask == 0u)
            curMask = static_cast<uint16_t>(1u << clickedPc); // always keep >= 1 note

        if (auto* pMask = apvts.getParameter(voxcraft::params::ids::tuneNoteMask))
        {
            pMask->beginChangeGesture();
            pMask->setValueNotifyingHost(pMask->convertTo0to1(static_cast<float>(curMask)));
            pMask->endChangeGesture();
        }
        if (auto* pScale = apvts.getParameter(voxcraft::params::ids::tuneScale))
        {
            pScale->beginChangeGesture();
            pScale->setValueNotifyingHost(pScale->convertTo0to1(10.0f)); // Custom
            pScale->endChangeGesture();
        }
        repaint();
    }

private:
    juce::AudioProcessorValueTreeState& apvts;
    int detNote = -1;
    int tgtNote = -1;
};

} // namespace voxcraft::ui
