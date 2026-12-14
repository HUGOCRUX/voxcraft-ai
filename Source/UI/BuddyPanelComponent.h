#pragma once

#include "VoxCraftLookAndFeel.h"
#include "../PluginProcessor.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <cmath>
#include <vector>

namespace voxcraft::ui
{

class BuddyAvatarView : public juce::Component
{
public:
    void updateState(float inputPeak, bool thinking, bool hasSignal, const juce::String& status)
    {
        peak = peak * 0.65f + inputPeak * 0.35f;
        isThinking = thinking;
        signalPresent = hasSignal;
        statusText = status;
        phase += thinking ? 0.22f : 0.08f;
        if (phase > 62.83185f) phase -= 62.83185f;
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour(palette::bgInput);
        g.fillRoundedRectangle(b, 10.0f);

        const auto glowCol = isThinking ? palette::accentSpace
                           : (peak > 0.02f ? palette::accentAI : palette::accentTune);
        g.setColour(glowCol.withAlpha(0.35f));
        g.drawRoundedRectangle(b.reduced(0.5f), 10.0f, 1.3f);

        // Face screen center
        const float cx = b.getCentreX();
        const float cy = b.getCentreY() - 6.0f;

        // Ambient glow halo
        juce::ColourGradient halo(glowCol.withAlpha(0.18f + std::min(0.25f, peak * 0.4f)), cx, cy,
                                  juce::Colours::transparentBlack, cx, cy + 44.0f, true);
        g.setGradientFill(halo);
        g.fillEllipse(cx - 46.0f, cy - 36.0f, 92.0f, 72.0f);

        // Eyes (blink subtly or squint happily when thinking)
        const float blink = (std::sin(phase * 0.35f) > 0.985f) ? 0.2f : 1.0f;
        const float eyeH = isThinking ? 4.0f : (9.0f * blink);
        g.setColour(glowCol);
        g.fillRoundedRectangle(cx - 19.0f, cy - 10.0f - eyeH * 0.5f, 7.0f, eyeH, 3.0f);
        g.fillRoundedRectangle(cx + 12.0f, cy - 10.0f - eyeH * 0.5f, 7.0f, eyeH, 3.0f);

        // Mouth / Voice waveform or thinking dots
        if (isThinking)
        {
            for (int i = -1; i <= 1; ++i)
            {
                const float dy = std::sin(phase * 2.5f + static_cast<float>(i) * 1.1f) * 3.5f;
                g.fillEllipse(cx + static_cast<float>(i) * 11.0f - 2.5f, cy + 8.0f + dy, 5.0f, 5.0f);
            }
        }
        else
        {
            juce::Path mouth;
            const float amp = 2.0f + std::min(9.0f, peak * 24.0f);
            for (int k = 0; k <= 16; ++k)
            {
                const float t = static_cast<float>(k) / 16.0f;
                const float x = cx - 18.0f + t * 36.0f;
                const float env = std::sin(t * 3.14159265f);
                const float y = cy + 9.0f + std::sin(t * 12.0f + phase * 2.2f) * amp * env * (peak > 0.01f ? 1.0f : 0.25f);
                if (k == 0) mouth.startNewSubPath(x, y);
                else        mouth.lineTo(x, y);
            }
            g.strokePath(mouth, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Bottom status strip
        g.setColour(palette::textMuted);
        g.setFont(makeFont(10.5f, true));
        g.drawText(statusText, b.reduced(8.0f, 3.0f).removeFromBottom(16.0f), juce::Justification::centred, true);
    }

private:
    float peak = 0.0f;
    float phase = 0.0f;
    bool isThinking = false;
    bool signalPresent = false;
    juce::String statusText { "Listening for vocals..." };
};

class BuddyPanelComponent : public juce::Component,
                            private juce::Timer
{
public:
    BuddyPanelComponent(VoxCraftAudioProcessor& proc,
                        std::function<void()> onOpenSettings,
                        std::function<void()> onUndoClicked)
        : processor(proc),
          openSettingsCb(std::move(onOpenSettings)),
          undoClickedCb(std::move(onUndoClicked))
    {
        addAndMakeVisible(avatar);

        heardHeader.setText("WHAT I HEARD", juce::dontSendNotification);
        heardHeader.setFont(makeFont(10.5f, true));
        heardHeader.setColour(juce::Label::textColourId, palette::textDim);
        addAndMakeVisible(heardHeader);

        relistenBtn.setButtonText("Reset");
        relistenBtn.setTooltip("Reset vocal analyzer to measure a fresh vocal phrase");
        relistenBtn.onClick = [this]
        {
            processor.getVocalAnalyzer().reset();
            processor.getVocalChain().resetPitchHistory();
            refreshAnalysisChips();
        };
        addAndMakeVisible(relistenBtn);

        heardSummary.setFont(makeFont(11.5f));
        heardSummary.setColour(juce::Label::textColourId, palette::accentAI);
        heardSummary.setText("Play vocal track to measure voice & key...", juce::dontSendNotification);
        heardSummary.setMinimumHorizontalScale(0.75f);
        addAndMakeVisible(heardSummary);

        replyBox.setMultiLine(true);
        replyBox.setReadOnly(true);
        replyBox.setScrollbarsShown(true);
        replyBox.setFont(makeFont(12.0f));
        replyBox.setColour(juce::TextEditor::backgroundColourId, palette::bgInput);
        replyBox.setColour(juce::TextEditor::textColourId, palette::textMain);
        replyBox.setText("Diz-me o estilo ou artista que queres (ex: \"Don Toliver em F# menor\", \"warm R&B\", \"menos sibilância\").");
        addAndMakeVisible(replyBox);

        undoAiBtn.setButtonText("Undo AI");
        undoAiBtn.onClick = [this]
        {
            if (undoClickedCb) undoClickedCb();
        };
        addAndMakeVisible(undoAiBtn);

        aiModeBtn.setButtonText("AI Config");
        aiModeBtn.onClick = [this]
        {
            if (openSettingsCb) openSettingsCb();
        };
        addAndMakeVisible(aiModeBtn);

        // Quick-tap prompt chips
        static const std::array<std::pair<const char*, const char*>, 6> quickPrompts {{
            { "Don Toliver", "Don Toliver type vocal" },
            { "Travis Scott", "Travis Scott dark melodic trap vocal" },
            { "Warm R&B", "Warm R&B vocal, silky and smooth" },
            { "Less Harsh", "Less harsh, soften S's and tame upper mids" },
            { "More Space", "More reverb and synced delay" },
            { "Phone FX", "Phone effect" }
        }};

        for (const auto& qp : quickPrompts)
        {
            auto btn = std::make_unique<juce::TextButton>(qp.first);
            btn->onClick = [this, prompt = juce::String(qp.second)]
            {
                submitPrompt(prompt);
            };
            addAndMakeVisible(*btn);
            quickButtons.push_back(std::move(btn));
        }

        promptInput.setMultiLine(false);
        promptInput.setReturnKeyStartsNewLine(false);
        promptInput.setFont(makeFont(12.5f));
        promptInput.setTextToShowWhenEmpty("Ask Buddy: artist, vibe, key, or fix...", palette::textDim);
        promptInput.onReturnKey = [this] { submitPrompt(promptInput.getText()); };
        addAndMakeVisible(promptInput);

        sendBtn.setButtonText("MIX");
        sendBtn.setColour(juce::TextButton::buttonColourId, palette::accentAI.withAlpha(0.28f));
        sendBtn.setColour(juce::TextButton::textColourOffId, palette::accentAI.brighter(0.3f));
        sendBtn.onClick = [this] { submitPrompt(promptInput.getText()); };
        addAndMakeVisible(sendBtn);

        startTimerHz(15);
    }

    ~BuddyPanelComponent() override
    {
        stopTimer();
    }

    void submitPrompt(const juce::String& text)
    {
        const auto trimmed = text.trim();
        if (trimmed.isEmpty() || processor.getAIClient().isBusy())
            return;

        promptInput.clear();
        replyBox.setText("A analisar a tua voz e a construir a cadeia para \"" + trimmed + "\"...");
        sendBtn.setEnabled(false);

        const auto profile = processor.getVocalAnalyzer().getProfile();
        juce::Component::SafePointer<BuddyPanelComponent> safeThis(this);

        processor.getAIClient().requestMixAsync(trimmed, profile, processor.getAPVTS(),
            [safeThis, trimmed](voxcraft::ai::AIMixResult res)
            {
                if (safeThis == nullptr)
                    return;

                safeThis->sendBtn.setEnabled(true);
                if (res.success)
                {
                    safeThis->processor.applyParameterChangesSmoothly(res.parameterChanges, "AI: " + trimmed);
                    juce::String msg;
                    msg << "[" << res.providerLabel << "]\n" << res.replyText;
                    safeThis->replyBox.setText(msg);
                }
                else
                {
                    safeThis->replyBox.setText("Erro IA: " + res.errorMessage);
                }
                safeThis->updateUndoButton();
            });
    }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour(palette::bgPanel);
        g.fillRoundedRectangle(b, 10.0f);
        g.setColour(palette::border);
        g.drawRoundedRectangle(b.reduced(0.5f), 10.0f, 1.0f);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(10);

        avatar.setBounds(area.removeFromTop(96));
        area.removeFromTop(8);

        auto heardRow = area.removeFromTop(20);
        relistenBtn.setBounds(heardRow.removeFromRight(54));
        heardHeader.setBounds(heardRow);

        heardSummary.setBounds(area.removeFromTop(34));
        area.removeFromTop(6);

        // Input row at bottom
        auto inputRow = area.removeFromBottom(34);
        sendBtn.setBounds(inputRow.removeFromRight(60));
        inputRow.removeFromRight(6);
        promptInput.setBounds(inputRow);
        area.removeFromBottom(8);

        // Quick prompt pills (2 rows of 3)
        auto quickArea = area.removeFromBottom(56);
        const int colW = (quickArea.getWidth() - 8) / 3;
        const int rowH = 25;
        for (size_t i = 0; i < quickButtons.size(); ++i)
        {
            const int r = static_cast<int>(i / 3);
            const int c = static_cast<int>(i % 3);
            quickButtons[i]->setBounds(quickArea.getX() + c * (colW + 4),
                                       quickArea.getY() + r * (rowH + 5),
                                       colW, rowH);
        }
        area.removeFromBottom(8);

        // Action row above quick prompts
        auto actRow = area.removeFromBottom(24);
        undoAiBtn.setBounds(actRow.removeFromLeft(86));
        actRow.removeFromLeft(6);
        aiModeBtn.setBounds(actRow.removeFromRight(92));
        area.removeFromBottom(6);

        replyBox.setBounds(area);
    }

private:
    void timerCallback() override
    {
        const float inPeak = processor.getVocalChain().getInputPeak();
        const bool busy = processor.getAIClient().isBusy();
        const auto cfg = processor.getAIClient().getConfig();
        const auto eff = cfg.resolveEffectiveProvider();

        juce::String modeBadge;
        if (busy)
            modeBadge = "Buddy is mixing your chain...";
        else if (eff == voxcraft::ai::AIProvider::OfflineOnly)
            modeBadge = "Ready • Offline Smart AI";
        else if (eff == voxcraft::ai::AIProvider::Gemini)
            modeBadge = "Ready • Gemini Cloud AI";
        else if (eff == voxcraft::ai::AIProvider::OpenAI)
            modeBadge = "Ready • OpenAI Cloud AI";
        else if (eff == voxcraft::ai::AIProvider::Claude)
            modeBadge = "Ready • Claude Cloud AI";
        else
            modeBadge = "Ready • Custom AI Proxy";

        const auto prof = processor.getVocalAnalyzer().getProfile();
        avatar.updateState(inPeak, busy, prof.hasSignal, modeBadge);

        if (++tickCounter % 5 == 0)
            refreshAnalysisChips();
        updateUndoButton();
    }

    void refreshAnalysisChips()
    {
        const auto prof = processor.getVocalAnalyzer().getProfile();
        if (! prof.hasSignal)
        {
            heardSummary.setColour(juce::Label::textColourId, palette::textDim);
            heardSummary.setText("Play vocal track to measure tone, S's & key...", juce::dontSendNotification);
            return;
        }

        juce::String line;
        for (size_t i = 0; i < prof.tags.size() && i < 4; ++i)
        {
            if (i > 0) line << "  •  ";
            line << prof.tags[i];
        }
        heardSummary.setColour(juce::Label::textColourId, palette::accentAI);
        heardSummary.setText(line, juce::dontSendNotification);
    }

    void updateUndoButton()
    {
        undoAiBtn.setEnabled(processor.getPresetManager().canUndo());
    }

    VoxCraftAudioProcessor& processor;
    std::function<void()> openSettingsCb;
    std::function<void()> undoClickedCb;

    BuddyAvatarView avatar;
    juce::Label heardHeader, heardSummary;
    juce::TextButton relistenBtn;
    juce::TextEditor replyBox;
    juce::TextButton undoAiBtn, aiModeBtn;
    std::vector<std::unique_ptr<juce::TextButton>> quickButtons;
    juce::TextEditor promptInput;
    juce::TextButton sendBtn;
    int tickCounter = 0;
};

} // namespace voxcraft::ui
