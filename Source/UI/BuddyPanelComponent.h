#pragma once

#include "VoxCraftLookAndFeel.h"
#include "../PluginProcessor.h"
#include "../Settings/Localization.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <cmath>
#include <functional>
#include <vector>

namespace voxcraft::ui
{

// Centered Hero Monitor AI Stage: active preset splash banner, live waveform aura, prompt bar, quick chips & Voice DNA summary
class HomeAiStageView : public juce::Component,
                        private juce::Timer
{
public:
    HomeAiStageView(VoxCraftAudioProcessor& proc,
                    std::function<void()> onUndoClicked,
                    std::function<void()> onJumpAnalyzer,
                    std::function<void(const juce::String&)> onAiApplied)
        : processor(proc),
          undoClickedCb(std::move(onUndoClicked)),
          jumpAnalyzerCb(std::move(onJumpAnalyzer)),
          aiAppliedCb(std::move(onAiApplied))
    {
        jumpDnaBtn.onClick = [this]
        {
            if (jumpAnalyzerCb) jumpAnalyzerCb();
        };
        addAndMakeVisible(jumpDnaBtn);

        undoAiBtn.onClick = [this]
        {
            if (undoClickedCb) undoClickedCb();
        };
        addAndMakeVisible(undoAiBtn);

        replyBox.setMultiLine(true);
        replyBox.setReadOnly(true);
        replyBox.setScrollbarsShown(true);
        replyBox.setFont(makeFont(11.4f));
        addAndMakeVisible(replyBox);

        static const std::array<const char*, 6> chipPrompts {{
            "The Neighbourhood sweater weather indie R&B",
            "Michael Jackson 1982 Thriller punch",
            "XXXTENTACION 2017 lo-fi sad vocal",
            "JVKE modern falsetto pop",
            "Background vocals cama larga e suave",
            "melhora a minha voz"
        }};

        for (size_t i = 0; i < chipPrompts.size(); ++i)
        {
            auto btn = std::make_unique<juce::TextButton>();
            btn->onClick = [this, prompt = voxcraft::u8(chipPrompts[i])]
            {
                submitPrompt(prompt);
            };
            addAndMakeVisible(*btn);
            quickButtons.push_back(std::move(btn));
        }

        promptInput.setMultiLine(false);
        promptInput.setReturnKeyStartsNewLine(false);
        promptInput.setFont(makeFont(12.2f));
        promptInput.onReturnKey = [this] { submitPrompt(promptInput.getText()); };
        addAndMakeVisible(promptInput);

        sendBtn.onClick = [this] { submitPrompt(promptInput.getText()); };
        addAndMakeVisible(sendBtn);

        refreshLocalizedStrings();
        syncThemeColours();
        startTimerHz(24);
    }

    ~HomeAiStageView() override { stopTimer(); }

    void refreshLocalizedStrings()
    {
        jumpDnaBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::homeDnaBtn));
        undoAiBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::homeUndoBtn));
        sendBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::homeMixBtn));
        promptInput.setTextToShowWhenEmpty(voxcraft::i18n::tr(voxcraft::i18n::StrId::homePromptHint),
                                           currentTheme().textDim);
        if (! hasCustomReply)
            replyBox.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::homeWelcome), false);

        if (quickButtons.size() >= 6)
        {
            quickButtons[0]->setButtonText("The Neighbourhood");
            quickButtons[1]->setButtonText("Michael Jackson");
            quickButtons[2]->setButtonText("XXXTENTACION 17");
            quickButtons[3]->setButtonText("JVKE");
            quickButtons[4]->setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::chipBgv));
            quickButtons[5]->setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::chipFixVoice));
        }
        repaint();
    }

    void syncThemeColours()
    {
        const auto th = currentTheme();
        replyBox.setColour(juce::TextEditor::backgroundColourId, th.bgInput.withAlpha(0.90f));
        replyBox.setColour(juce::TextEditor::textColourId, th.textMain);
        replyBox.setColour(juce::TextEditor::outlineColourId, th.border);

        promptInput.setColour(juce::TextEditor::backgroundColourId, th.bgDeep);
        promptInput.setColour(juce::TextEditor::textColourId, th.textMain);
        promptInput.setColour(juce::TextEditor::outlineColourId, th.borderLight);
        promptInput.setTextToShowWhenEmpty(voxcraft::i18n::tr(voxcraft::i18n::StrId::homePromptHint), th.textDim);

        sendBtn.setColour(juce::TextButton::buttonColourId, th.accentAI.withAlpha(0.34f));
        sendBtn.setColour(juce::TextButton::textColourOffId, th.accentAI.brighter(0.35f));

        jumpDnaBtn.setColour(juce::TextButton::buttonColourId, th.accentTune.withAlpha(0.26f));
        jumpDnaBtn.setColour(juce::TextButton::textColourOffId, th.accentTune.brighter(0.35f));

        undoAiBtn.setColour(juce::TextButton::buttonColourId, th.bgElevated);
        undoAiBtn.setColour(juce::TextButton::textColourOffId, th.textMain);
        repaint();
    }

    void triggerPresetSplash(const juce::String& name)
    {
        splashTitle = name.isNotEmpty() ? name : processor.getCurrentPresetName();
        splashTimer = 2.2f;
        repaint();
    }

    void setTalkStatusMessage(const juce::String& msg, const juce::String& prefill = {})
    {
        if (prefill.isNotEmpty())
            promptInput.setText(prefill, juce::dontSendNotification);
        if (msg.isNotEmpty())
        {
            hasCustomReply = true;
            replyBox.setText(msg, false);
        }
    }

    void submitPrompt(const juce::String& text)
    {
        const auto trimmed = text.trim();
        if (trimmed.isEmpty() || processor.getAIClient().isBusy())
            return;

        promptInput.clear();
        hasCustomReply = true;
        replyBox.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::homeThinking) + " \"" + trimmed + "\"...", false);
        sendBtn.setEnabled(false);

        const auto profile = processor.getVocalAnalyzer().getProfile();
        juce::Component::SafePointer<HomeAiStageView> safeThis(this);

        processor.getAIClient().requestMixAsync(trimmed, profile, processor.getAPVTS(),
            [safeThis, trimmed](voxcraft::ai::AIMixResult res)
            {
                if (safeThis == nullptr)
                    return;

                safeThis->sendBtn.setEnabled(true);
                if (res.success)
                {
                    const juce::String tempName = res.suggestedPresetName.isNotEmpty()
                        ? res.suggestedPresetName
                        : voxcraft::ai::MixPromptBuilder::buildPromptPresetName(trimmed);

                    safeThis->processor.applyParameterChangesSmoothly(res.parameterChanges, tempName);
                    safeThis->processor.setTemporaryAIPresetName(tempName);

                    juce::String msg;
                    msg << "[" << res.providerLabel << "]\n" << res.replyText;
                    safeThis->hasCustomReply = true;
                    safeThis->replyBox.setText(msg, false);
                    safeThis->triggerPresetSplash(tempName);

                    if (safeThis->aiAppliedCb)
                        safeThis->aiAppliedCb(tempName);
                }
                else
                {
                    safeThis->hasCustomReply = true;
                    safeThis->replyBox.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::homeErrPrefix) + res.errorMessage, false);
                }
                safeThis->undoAiBtn.setEnabled(safeThis->processor.getPresetManager().canUndo());
            });
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto b = getLocalBounds().reduced(10, 6).toFloat();

        // Central Hero Banner Zone (Top half above AI prompt & quick chips)
        auto heroZone = b.removeFromTop(b.getHeight() * 0.44f);
        drawGlassCard(g, heroZone, 13.0f, (splashTimer > 0.0f) ? th.accentAI : th.accentTune, splashTimer > 0.0f);

        // Live stereo oscilloscope glow across the hero backdrop
        {
            juce::Path wPath;
            const float cy = heroZone.getCentreY();
            const float ampH = heroZone.getHeight() * 0.36f;
            for (int i = 0; i < 128; ++i)
            {
                const float t = static_cast<float>(i) / 127.0f;
                const float x = heroZone.getX() + 14.0f + t * (heroZone.getWidth() - 28.0f);
                const float env = std::sin(t * 3.14159265f);
                const float idle = std::sin(t * 14.0f + wavePhase) * 0.032f;
                const float s = std::clamp(waveform[static_cast<size_t>(i)] * 1.9f + idle, -1.0f, 1.0f);
                const float y = cy - s * ampH * env;
                if (i == 0) wPath.startNewSubPath(x, y);
                else        wPath.lineTo(x, y);
            }
            const auto wCol = (splashTimer > 0.0f) ? th.accentAI : th.accentTune;
            g.setColour(wCol.withAlpha(0.14f));
            g.strokePath(wPath, juce::PathStrokeType(9.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(wCol.withAlpha(0.32f));
            g.strokePath(wPath, juce::PathStrokeType(4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(wCol.brighter(0.2f).withAlpha(0.82f));
            g.strokePath(wPath, juce::PathStrokeType(1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        const juce::String rawName = (splashTimer > 0.0f && splashTitle.isNotEmpty())
            ? splashTitle
            : processor.getCurrentPresetName();
        const juce::String cleanHeadline = rawName.startsWithIgnoreCase("AI: ")
            ? rawName.substring(4).trim().toUpperCase()
            : rawName.toUpperCase();

        auto txtBox = heroZone.reduced(18.0f, 10.0f);
        const auto cfg = processor.getAIClient().getConfig();
        const auto eff = cfg.resolveEffectiveProvider();
        const juce::String provTag = processor.getAIClient().isBusy()
            ? voxcraft::i18n::tr(voxcraft::i18n::StrId::homeAiProcessing)
            : (eff == voxcraft::ai::AIProvider::OfflineOnly
                ? voxcraft::i18n::tr(voxcraft::i18n::StrId::homeOfflineReady)
                : voxcraft::i18n::tr(voxcraft::i18n::StrId::homeCloudReady));

        g.setColour(th.accentAI.withAlpha(0.92f));
        g.setFont(makeFont(9.5f, true));
        g.drawText(provTag, txtBox.removeFromTop(14.0f), juce::Justification::centred);

        const float pulseAlpha = (splashTimer > 0.0f) ? 1.0f : 0.92f;
        const auto titleCol = (splashTimer > 0.0f) ? th.accentTune.brighter(0.35f) : th.textMain;
        g.setColour(titleCol.withAlpha(pulseAlpha));
        g.setFont(makeFont(24.0f, true, true));
        g.drawFittedText(cleanHeadline, txtBox.removeFromTop(34.0f).toNearestInt(), juce::Justification::centred, 1);

        const juce::String subLine = (splashTimer > 0.0f)
            ? voxcraft::i18n::tr(voxcraft::i18n::StrId::presetLoaded)
            : (processor.isTemporaryAIPreset()
                ? voxcraft::i18n::tr(voxcraft::i18n::StrId::homeCustomMix)
                : voxcraft::i18n::tr(voxcraft::i18n::StrId::homeStudioActive));
        g.setColour(splashTimer > 0.0f ? th.accentAI : th.textMuted);
        g.setFont(makeFont(12.5f, true, true));
        g.drawText(subLine, txtBox.removeFromTop(18.0f), juce::Justification::centred);

        // Compact Voice DNA telemetry ribbon right beneath subline
        const auto prof = processor.getVocalAnalyzer().getProfile();
        const auto agRep = processor.getVocalChain().getAutoGainReport();
        juce::String dnaSummary;
        if (prof.hasSignal)
        {
            const auto& keys = voxcraft::params::keyChoices();
            dnaSummary << prof.registerLabel << " (" << prof.rangeLabel << ")  |  Sug: "
                       << keys[static_cast<size_t>(std::clamp(prof.detectedKey, 0, 11))]
                       << (prof.detectedScale == 1 ? " Maj" : " Min");
        }
        else
        {
            dnaSummary = voxcraft::i18n::tr(voxcraft::i18n::StrId::homeDnaNoSignal);
        }
        if (agRep.hasValidMeasurement)
            dnaSummary << "  •  Auto-Gain ON";

        g.setColour(th.textDim);
        g.setFont(makeFont(9.5f, false));
        g.drawText(dnaSummary, txtBox.removeFromBottom(14.0f), juce::Justification::centred, true);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(10, 6);
        area.removeFromTop(static_cast<int>(area.getHeight() * 0.44f) + 6);

        auto actRow = area.removeFromTop(25);
        undoAiBtn.setBounds(actRow.removeFromLeft(96));
        jumpDnaBtn.setBounds(actRow.removeFromRight(192));
        area.removeFromTop(6);

        auto inputRow = area.removeFromBottom(31);
        sendBtn.setBounds(inputRow.removeFromRight(72));
        inputRow.removeFromRight(6);
        promptInput.setBounds(inputRow);
        area.removeFromBottom(6);

        if (area.getWidth() >= 680)
        {
            auto chipsRow = area.removeFromBottom(25);
            const int cw = (chipsRow.getWidth() - 25) / 6;
            for (size_t i = 0; i < quickButtons.size(); ++i)
                quickButtons[i]->setBounds(chipsRow.getX() + static_cast<int>(i) * (cw + 5), chipsRow.getY(), cw, 25);
            area.removeFromBottom(6);
        }
        else
        {
            auto quickArea = area.removeFromBottom(52);
            const int cw = (quickArea.getWidth() - 8) / 3;
            for (size_t i = 0; i < quickButtons.size(); ++i)
            {
                const int r = static_cast<int>(i / 3);
                const int c = static_cast<int>(i % 3);
                quickButtons[i]->setBounds(quickArea.getX() + c * (cw + 4), quickArea.getY() + r * 27, cw, 24);
            }
            area.removeFromBottom(6);
        }

        replyBox.setBounds(area);
    }

private:
    void timerCallback() override
    {
        processor.getVocalAnalyzer().readLiveWaveform(waveform.data(), 128);
        const int animQ = processor.getPluginSettings().get().animationQuality;
        if (animQ < 2)
        {
            wavePhase += (animQ == 1) ? 0.16f : 0.08f;
            if (wavePhase > 62.83185f) wavePhase -= 62.83185f;
        }

        if (splashTimer > 0.0f)
            splashTimer = std::max(0.0f, splashTimer - (1.0f / 24.0f));

        undoAiBtn.setEnabled(processor.getPresetManager().canUndo());
        repaint();
    }

    VoxCraftAudioProcessor& processor;
    std::function<void()> undoClickedCb;
    std::function<void()> jumpAnalyzerCb;
    std::function<void(const juce::String&)> aiAppliedCb;

    juce::TextButton jumpDnaBtn, undoAiBtn;
    juce::TextEditor replyBox;
    std::vector<std::unique_ptr<juce::TextButton>> quickButtons;
    juce::TextEditor promptInput;
    juce::TextButton sendBtn;

    std::array<float, 128> waveform {};
    float wavePhase = 0.0f;
    bool hasCustomReply = false;
    juce::String splashTitle;
    float splashTimer = 0.0f;
};

} // namespace voxcraft::ui
