#pragma once

#include "VoxCraftLookAndFeel.h"
#include "../PluginProcessor.h"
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
        jumpDnaBtn.setButtonText("DNA Vocal & Auto-Gain ->");
        jumpDnaBtn.onClick = [this]
        {
            if (jumpAnalyzerCb) jumpAnalyzerCb();
        };
        addAndMakeVisible(jumpDnaBtn);

        undoAiBtn.setButtonText("Undo AI");
        undoAiBtn.onClick = [this]
        {
            if (undoClickedCb) undoClickedCb();
        };
        addAndMakeVisible(undoAiBtn);

        replyBox.setMultiLine(true);
        replyBox.setReadOnly(true);
        replyBox.setScrollbarsShown(true);
        replyBox.setFont(makeFont(11.4f));
        replyBox.setText(voxcraft::u8("Carrega em TALK em baixo para falar, escolhe um chip ou escreve o estilo (ex: \"XXXTENTACION 2017\", \"Chris Grey\", \"Faouzia\", \"s\xc3\xb3 no ouvido esquerdo\")."));
        addAndMakeVisible(replyBox);

        static const std::array<std::pair<const char*, const char*>, 6> quickPrompts {{
            { "XXXTENTACION 17", "XXXTENTACION 2017 lo-fi sad vocal" },
            { "Chris Grey",      "Chris Grey dark moody R&B" },
            { "Alex Warren",     "Alex Warren warm emotional pop" },
            { "Faouzia",         "Faouzia powerhouse cinematic pop" },
            { "BGV / Coro",      "Background vocals cama larga e suave" },
            { "Ouvido Esq.",     "Voz limpa so no ouvido esquerdo" }
        }};

        for (const auto& qp : quickPrompts)
        {
            auto btn = std::make_unique<juce::TextButton>(voxcraft::u8(qp.first));
            btn->onClick = [this, prompt = voxcraft::u8(qp.second)]
            {
                submitPrompt(prompt);
            };
            addAndMakeVisible(*btn);
            quickButtons.push_back(std::move(btn));
        }

        promptInput.setMultiLine(false);
        promptInput.setReturnKeyStartsNewLine(false);
        promptInput.setFont(makeFont(12.2f));
        promptInput.setTextToShowWhenEmpty(voxcraft::u8("Pede cantor, era, harmonia, pan ou usa TALK para falar..."), currentTheme().textDim);
        promptInput.onReturnKey = [this] { submitPrompt(promptInput.getText()); };
        addAndMakeVisible(promptInput);

        sendBtn.setButtonText("MIX");
        sendBtn.onClick = [this] { submitPrompt(promptInput.getText()); };
        addAndMakeVisible(sendBtn);

        syncThemeColours();
        startTimerHz(24);
    }

    ~HomeAiStageView() override { stopTimer(); }

    void syncThemeColours()
    {
        const auto th = currentTheme();
        replyBox.setColour(juce::TextEditor::backgroundColourId, th.bgInput.withAlpha(0.88f));
        replyBox.setColour(juce::TextEditor::textColourId, th.textMain);
        replyBox.setColour(juce::TextEditor::outlineColourId, th.border);

        promptInput.setColour(juce::TextEditor::backgroundColourId, th.bgInput);
        promptInput.setColour(juce::TextEditor::textColourId, th.textMain);
        promptInput.setColour(juce::TextEditor::outlineColourId, th.borderLight);

        sendBtn.setColour(juce::TextButton::buttonColourId, th.accentAI.withAlpha(0.32f));
        sendBtn.setColour(juce::TextButton::textColourOffId, th.accentAI.brighter(0.35f));

        jumpDnaBtn.setColour(juce::TextButton::buttonColourId, th.accentTune.withAlpha(0.24f));
        jumpDnaBtn.setColour(juce::TextButton::textColourOffId, th.accentTune.brighter(0.35f));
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
            replyBox.setText(msg);
    }

    void submitPrompt(const juce::String& text)
    {
        const auto trimmed = text.trim();
        if (trimmed.isEmpty() || processor.getAIClient().isBusy())
            return;

        promptInput.clear();
        replyBox.setText(voxcraft::u8("A construir mistura personalizada para \"") + trimmed + "\"...");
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
                    safeThis->replyBox.setText(msg);
                    safeThis->triggerPresetSplash(tempName);

                    if (safeThis->aiAppliedCb)
                        safeThis->aiAppliedCb(tempName);
                }
                else
                {
                    safeThis->replyBox.setText("Erro IA: " + res.errorMessage);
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
        g.setColour(th.bgInput.withAlpha(0.58f));
        g.fillRoundedRectangle(heroZone, 10.0f);
        g.setColour(th.border.withAlpha(0.7f));
        g.drawRoundedRectangle(heroZone, 10.0f, 1.0f);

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
                const float idle = std::sin(t * 14.0f + wavePhase) * 0.03f;
                const float s = std::clamp(waveform[static_cast<size_t>(i)] * 1.9f + idle, -1.0f, 1.0f);
                const float y = cy - s * ampH * env;
                if (i == 0) wPath.startNewSubPath(x, y);
                else        wPath.lineTo(x, y);
            }
            const auto wCol = (splashTimer > 0.0f) ? th.accentAI : th.accentTune;
            g.setColour(wCol.withAlpha(0.18f));
            g.strokePath(wPath, juce::PathStrokeType(5.0f));
            g.setColour(wCol.withAlpha(0.62f));
            g.strokePath(wPath, juce::PathStrokeType(1.6f));
        }

        // Centered Stylistic Hero Display (like "JUICE WRLD PRESET LOADED" in Vocalings!)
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
            ? "A PROCESSAR CADEIA IA..."
            : (eff == voxcraft::ai::AIProvider::OfflineOnly ? "MOTOR OFFLINE SMART 3.0  •  PRONTO"
                                                            : "CLOUD AI + VOICE DNA  •  PRONTO");

        g.setColour(th.accentAI.withAlpha(0.85f));
        g.setFont(makeFont(9.5f, true));
        g.drawText(provTag, txtBox.removeFromTop(14.0f), juce::Justification::centred);

        const float pulseAlpha = (splashTimer > 0.0f) ? 1.0f : 0.90f;
        const auto titleCol = (splashTimer > 0.0f) ? th.accentTune.brighter(0.35f) : th.textMain;
        g.setColour(titleCol.withAlpha(pulseAlpha));
        g.setFont(makeFont(24.0f, true, true));
        g.drawFittedText(cleanHeadline, txtBox.removeFromTop(34.0f).toNearestInt(), juce::Justification::centred, 1);

        const juce::String subLine = (splashTimer > 0.0f)
            ? "PRESET LOADED"
            : (processor.isTemporaryAIPreset() ? "AI CUSTOM MIX *" : "ESTUDIO VOCAL ATIVO");
        g.setColour(splashTimer > 0.0f ? th.accentAI : th.textMuted);
        g.setFont(makeFont(13.0f, true, true));
        g.drawText(subLine, txtBox.removeFromTop(18.0f), juce::Justification::centred);

        // Compact Voice DNA telemetry ribbon right beneath subline
        const auto prof = processor.getVocalAnalyzer().getProfile();
        const auto agRep = processor.getVocalChain().getAutoGainReport();
        juce::String dnaSummary;
        if (prof.hasSignal)
        {
            const auto& keys = voxcraft::params::keyChoices();
            dnaSummary << prof.registerLabel << " (" << prof.rangeLabel << ")  |  Tom ~"
                       << keys[static_cast<size_t>(std::clamp(prof.detectedKey, 0, 11))]
                       << (prof.detectedScale == 1 ? " Maj" : " Min");
        }
        else
        {
            dnaSummary = voxcraft::u8("Dica: Clica 'DNA Vocal' para medir a tua voz");
        }
        if (agRep.hasValidMeasurement)
            dnaSummary << "  |  Auto-Gain ON";

        g.setColour(th.textDim);
        g.setFont(makeFont(9.5f, false));
        g.drawText(dnaSummary, txtBox.removeFromBottom(14.0f), juce::Justification::centred, true);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(10, 6);
        area.removeFromTop(static_cast<int>(area.getHeight() * 0.44f) + 6);

        // Top action strip above prompt & replies
        auto actRow = area.removeFromTop(24);
        undoAiBtn.setBounds(actRow.removeFromLeft(84));
        jumpDnaBtn.setBounds(actRow.removeFromRight(178));
        area.removeFromTop(6);

        // Input bar at bottom
        auto inputRow = area.removeFromBottom(30);
        sendBtn.setBounds(inputRow.removeFromRight(60));
        inputRow.removeFromRight(6);
        promptInput.setBounds(inputRow);
        area.removeFromBottom(6);

        // 6 quick-tap prompt chips in single horizontal row (or 2x3 if narrow)
        if (area.getWidth() >= 680)
        {
            auto chipsRow = area.removeFromBottom(24);
            const int cw = (chipsRow.getWidth() - 25) / 6;
            for (size_t i = 0; i < quickButtons.size(); ++i)
                quickButtons[i]->setBounds(chipsRow.getX() + static_cast<int>(i) * (cw + 5), chipsRow.getY(), cw, 24);
            area.removeFromBottom(6);
        }
        else
        {
            auto quickArea = area.removeFromBottom(50);
            const int cw = (quickArea.getWidth() - 8) / 3;
            for (size_t i = 0; i < quickButtons.size(); ++i)
            {
                const int r = static_cast<int>(i / 3);
                const int c = static_cast<int>(i % 3);
                quickButtons[i]->setBounds(quickArea.getX() + c * (cw + 4), quickArea.getY() + r * 26, cw, 23);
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
    juce::String splashTitle;
    float splashTimer = 0.0f;
};

} // namespace voxcraft::ui
