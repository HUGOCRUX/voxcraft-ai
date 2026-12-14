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
    void updateState(float inputPeak,
                     bool thinking,
                     const voxcraft::ai::VocalProfile& prof,
                     const std::array<float, 128>& waveSamples,
                     const juce::String& status)
    {
        peak = peak * 0.60f + inputPeak * 0.40f;
        isThinking = thinking;
        profile = prof;
        waveform = waveSamples;
        statusText = status;
        phase += thinking ? 0.24f : 0.09f;
        if (phase > 62.83185f) phase -= 62.83185f;
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        juce::ColourGradient screenBg(palette::bgInput.brighter(0.05f), b.getX(), b.getY(),
                                      palette::bgDeep, b.getX(), b.getBottom(), false);
        g.setGradientFill(screenBg);
        g.fillRoundedRectangle(b, 10.0f);

        const auto scanSt = profile.scanState;
        const auto glowCol = isThinking ? palette::accentSpace
                           : (scanSt == voxcraft::ai::ScanState::Scanning ? palette::amberWarn
                           : (peak > 0.02f || scanSt == voxcraft::ai::ScanState::Complete ? palette::accentAI : palette::accentTune));

        g.setColour(glowCol.withAlpha(0.45f));
        g.drawRoundedRectangle(b.reduced(0.5f), 10.0f, 1.3f);

        // Subtle oscilloscope grid
        g.setColour(palette::border.withAlpha(0.28f));
        g.drawHorizontalLine(static_cast<int>(b.getCentreY() - 4.0f), b.getX() + 10.0f, b.getRight() - 10.0f);

        // Real-time live audio oscilloscope wave across bottom-half of OLED screen
        {
            juce::Path wPath;
            const float waveY = b.getCentreY() + 8.0f;
            const float ampH  = b.getHeight() * 0.26f;
            for (int i = 0; i < 128; ++i)
            {
                const float t = static_cast<float>(i) / 127.0f;
                const float x = b.getX() + 10.0f + t * (b.getWidth() - 20.0f);
                const float env = std::sin(t * 3.14159265f);
                const float idleWiggle = std::sin(t * 14.0f + phase * 1.8f) * 0.025f;
                const float s = std::clamp(waveform[static_cast<size_t>(i)] * 1.8f + idleWiggle, -1.0f, 1.0f);
                const float y = waveY - s * ampH * env;
                if (i == 0) wPath.startNewSubPath(x, y);
                else        wPath.lineTo(x, y);
            }
            g.setColour(glowCol.withAlpha(0.22f));
            g.strokePath(wPath, juce::PathStrokeType(4.5f));
            g.setColour(glowCol.withAlpha(0.82f));
            g.strokePath(wPath, juce::PathStrokeType(1.6f));
        }

        // Left side: Animated OLED Buddy Ring / Scan Progress Ring
        const float ringCx = b.getX() + 42.0f;
        const float ringCy = b.getCentreY() - 6.0f;
        const float ringR  = 24.0f;

        juce::ColourGradient halo(glowCol.withAlpha(0.24f + std::min(0.24f, peak * 0.4f)), ringCx, ringCy,
                                  juce::Colours::transparentBlack, ringCx, ringCy + 36.0f, true);
        g.setGradientFill(halo);
        g.fillEllipse(ringCx - 34.0f, ringCy - 34.0f, 68.0f, 68.0f);

        g.setColour(palette::borderLight.withAlpha(0.4f));
        g.drawEllipse(ringCx - ringR, ringCy - ringR, ringR * 2.0f, ringR * 2.0f, 2.5f);

        if (scanSt == voxcraft::ai::ScanState::Scanning)
        {
            const float prog = std::clamp(profile.scanProgress01, 0.02f, 1.0f);
            juce::Path arc;
            arc.addCentredArc(ringCx, ringCy, ringR, ringR, 0.0f, 0.0f, prog * 6.2831853f, true);
            g.setColour(palette::amberWarn);
            g.strokePath(arc, juce::PathStrokeType(3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            g.setColour(palette::textMain);
            g.setFont(makeFont(10.5f, true));
            g.drawText(juce::String(profile.analyzedSeconds, 1) + "s",
                       static_cast<int>(ringCx - 20.0f), static_cast<int>(ringCy - 8.0f), 40, 16,
                       juce::Justification::centred);
        }
        else
        {
            // Expressive AI Eyes inside OLED Ring
            const float blink = (std::sin(phase * 0.35f) > 0.985f) ? 0.25f : 1.0f;
            const float eyeH = isThinking ? 3.5f : (8.0f * blink);
            g.setColour(glowCol);
            g.fillRoundedRectangle(ringCx - 9.5f, ringCy - eyeH * 0.5f - 2.0f, 5.5f, eyeH, 2.5f);
            g.fillRoundedRectangle(ringCx + 4.0f, ringCy - eyeH * 0.5f - 2.0f, 5.5f, eyeH, 2.5f);

            if (scanSt == voxcraft::ai::ScanState::Complete)
            {
                juce::Path arc;
                arc.addCentredArc(ringCx, ringCy, ringR, ringR, 0.0f, 0.0f, 6.2831853f, true);
                g.setColour(palette::accentAI.withAlpha(0.85f));
                g.strokePath(arc, juce::PathStrokeType(2.4f));
            }
        }

        // Right header readout inside OLED screen
        auto txtArea = b.reduced(10.0f, 7.0f).withTrimmedLeft(68.0f);
        g.setColour(glowCol);
        g.setFont(makeFont(11.0f, true));
        const juce::String topTitle = (scanSt == voxcraft::ai::ScanState::Scanning)
            ? (profile.voiceCurrentlyActive ? voxcraft::u8("A OUVIR VOZ ATIVA...") : voxcraft::u8("CANTA OU CARREGA PLAY..."))
            : (scanSt == voxcraft::ai::ScanState::Complete ? voxcraft::u8("PERFIL VOCAL CALIBRADO \xe2\x9c\x93") : "VOXCRAFT BUDDY AI");
        g.drawText(topTitle, txtArea.removeFromTop(16.0f), juce::Justification::left, true);

        g.setColour(palette::textMuted);
        g.setFont(makeFont(10.2f));
        g.drawText(statusText, b.reduced(10.0f, 4.0f).removeFromBottom(15.0f).withTrimmedLeft(68.0f),
                   juce::Justification::left, true);
    }

private:
    float peak = 0.0f;
    float phase = 0.0f;
    bool isThinking = false;
    voxcraft::ai::VocalProfile profile;
    std::array<float, 128> waveform {};
    juce::String statusText { "Pronto" };
};

class VoiceDiagnosisCard : public juce::Component
{
public:
    void setProfile(const voxcraft::ai::VocalProfile& p)
    {
        profile = p;
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour(palette::bgInput);
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(profile.hasSignal ? palette::accentAI.withAlpha(0.38f) : palette::border);
        g.drawRoundedRectangle(b.reduced(0.5f), 8.0f, 1.0f);

        auto inner = b.reduced(8.0f, 6.0f);
        if (! profile.hasSignal)
        {
            g.setColour(palette::textDim);
            g.setFont(makeFont(10.5f));
            g.drawFittedText(voxcraft::u8("Clica em 'Analisar Voz (5s)' e canta para medir tom, sibil\xc3\xa2ncia, graves e ganho ideal."),
                             inner.toNearestInt(), juce::Justification::centredLeft, 3);
            return;
        }

        // 2x3 compact telemetry pill grid
        struct Pill { juce::String k; juce::String v; juce::Colour c; };
        const auto& keys = voxcraft::params::keyChoices();
        const juce::String keyTxt = (profile.keyConfidence > 0.30f)
            ? (juce::String(keys[static_cast<size_t>(std::clamp(profile.detectedKey, 0, 11))]) + (profile.detectedScale == 1 ? " Maj" : " Min"))
            : "Livre / Auto";

        const juce::String regTxt = profile.registerLabel.isNotEmpty()
            ? (profile.registerLabel + (profile.medianF0Hz > 58.0f ? (" (" + juce::String(static_cast<int>(profile.medianF0Hz)) + "Hz)") : ""))
            : voxcraft::u8("M\xc3\xa9""dio");

        const bool harshSib = profile.sibilanceDb > -4.5f;
        const bool boomy    = profile.lowBoomDb > 4.5f || profile.subRumbleDb > -3.0f;
        const bool darkMic  = profile.presenceDb < -6.0f && profile.airDb < -11.0f;
        const bool noisy    = profile.noiseFloorDb > -52.0f && profile.noiseFloorDb < -15.0f;

        std::array<Pill, 6> pills {{
            { "REGISTO",                          regTxt,                            profile.medianF0Hz > 58.0f ? palette::accentTune : palette::textMuted },
            { "TOM",                              keyTxt,                            profile.keyConfidence > 0.35f ? palette::accentAI : palette::textMuted },
            { voxcraft::u8("SIBIL\xc3\x82NCIA"),  harshSib ? (juce::String(static_cast<int>(profile.sibilancePeakHz)) + " Hz (Alta)") : "Limpa", harshSib ? palette::amberWarn : palette::accentClean },
            { "GRAVES",                           boomy ? "Excessivos" : (profile.lowBoomDb < -4.5f ? "Fino" : "Equilibrado"), boomy ? palette::amberWarn : palette::accentAI },
            { "BRILHO",                           darkMic ? "Escuro" : (profile.presenceDb > 1.5f ? "Brilhante" : "Natural"), darkMic ? palette::accentTone : palette::accentAI },
            { "GAIN IDEAL",                       (profile.recommendedInputTrimDb >= 0 ? "+" : "") + juce::String(profile.recommendedInputTrimDb, 1) + " dB", noisy ? palette::amberWarn : palette::accentAI }
        }};

        const float colW = (inner.getWidth() - 6.0f) * 0.5f;
        const float rowH = (inner.getHeight() - 6.0f) / 3.0f;

        for (size_t i = 0; i < pills.size(); ++i)
        {
            const int r = static_cast<int>(i / 2);
            const int c = static_cast<int>(i % 2);
            juce::Rectangle<float> cell(inner.getX() + static_cast<float>(c) * (colW + 6.0f),
                                        inner.getY() + static_cast<float>(r) * (rowH + 3.0f),
                                        colW, rowH);

            g.setColour(palette::bgCard.withAlpha(0.72f));
            g.fillRoundedRectangle(cell, 5.0f);
            g.setColour(pills[i].c.withAlpha(0.85f));
            g.fillEllipse(cell.getX() + 5.0f, cell.getCentreY() - 2.5f, 5.0f, 5.0f);

            g.setColour(palette::textDim);
            g.setFont(makeFont(8.2f, true));
            g.drawText(pills[i].k,
                       static_cast<int>(cell.getX() + 13.0f), static_cast<int>(cell.getY() + 1.0f),
                       static_cast<int>(cell.getWidth() - 16.0f), 10, juce::Justification::left, true);

            g.setColour(palette::textMain);
            g.setFont(makeFont(9.8f, true));
            g.drawText(pills[i].v,
                       static_cast<int>(cell.getX() + 13.0f), static_cast<int>(cell.getY() + 10.0f),
                       static_cast<int>(cell.getWidth() - 16.0f), 13, juce::Justification::left, true);
        }
    }

private:
    voxcraft::ai::VocalProfile profile;
};

class BuddyPanelComponent : public juce::Component,
                            private juce::Timer
{
public:
    BuddyPanelComponent(VoxCraftAudioProcessor& proc,
                        std::function<void()> onOpenSettings,
                        std::function<void()> onUndoClicked,
                        std::function<void(const juce::String&)> onAiApplied)
        : processor(proc),
          openSettingsCb(std::move(onOpenSettings)),
          undoClickedCb(std::move(onUndoClicked)),
          aiAppliedCb(std::move(onAiApplied))
    {
        addAndMakeVisible(avatar);

        analyzeBtn.setButtonText("Analisar Voz (5s)");
        analyzeBtn.setColour(juce::TextButton::buttonColourId, palette::accentTune.withAlpha(0.28f));
        analyzeBtn.setColour(juce::TextButton::textColourOffId, palette::accentTune.brighter(0.35f));
        analyzeBtn.onClick = [this]
        {
            auto& analyzer = processor.getVocalAnalyzer();
            if (analyzer.getScanState() == voxcraft::ai::ScanState::Scanning)
            {
                analyzer.cancelGuidedScan();
            }
            else
            {
                processor.getVocalChain().resetPitchHistory();
                analyzer.startGuidedScan(5.0f);
                replyBox.setText(voxcraft::u8("Modo de an\xc3\xa1lise 5s ativo! Canta ou reproduz a voz no FL Studio para eu medir tom, sibil\xc3\xa2ncia, graves e ganho ideal."));
            }
            updateScanButtonText(analyzer.getProfile());
        };
        addAndMakeVisible(analyzeBtn);

        relistenBtn.setButtonText("Reset");
        relistenBtn.setTooltip("Limpar perfil medido");
        relistenBtn.onClick = [this]
        {
            processor.getVocalAnalyzer().reset();
            processor.getVocalChain().resetPitchHistory();
            diagCard.setProfile(processor.getVocalAnalyzer().getProfile());
        };
        addAndMakeVisible(relistenBtn);

        addAndMakeVisible(diagCard);

        replyBox.setMultiLine(true);
        replyBox.setReadOnly(true);
        replyBox.setScrollbarsShown(true);
        replyBox.setFont(makeFont(11.8f));
        replyBox.setColour(juce::TextEditor::backgroundColourId, palette::bgInput);
        replyBox.setColour(juce::TextEditor::textColourId, palette::textMain);
        replyBox.setText(voxcraft::u8("1. Clica em 'Analisar Voz (5s)' enquanto cantas.\n2. Pede qualquer cantor ou ajuste (ex: \"XXXTENTACION 2017\", \"Chris Grey\", \"Faouzia\", \"Background Vocal\", \"s\xc3\xb3 no ouvido esquerdo\")."));
        addAndMakeVisible(replyBox);

        undoAiBtn.setButtonText("Undo AI");
        undoAiBtn.onClick = [this]
        {
            if (undoClickedCb) undoClickedCb();
        };
        addAndMakeVisible(undoAiBtn);

        aiModeBtn.setButtonText("Config IA");
        aiModeBtn.onClick = [this]
        {
            if (openSettingsCb) openSettingsCb();
        };
        addAndMakeVisible(aiModeBtn);

        // Quick-tap v2.0 showcase prompt chips
        static const std::array<std::pair<const char*, const char*>, 6> quickPrompts {{
            { "XXXTENTACION 17", "XXXTENTACION 2017 lo-fi sad vocal" },
            { "Chris Grey",      "Chris Grey dark moody R&B" },
            { "Faouzia Pop",     "Faouzia powerhouse cinematic pop" },
            { "BGV / Coro",      "Background vocals cama larga e suave" },
            { "Ouvido Esq.",     "Voz limpa so no ouvido esquerdo" },
            { "Mais Brilho",     "Mais brilho e ar nos agudos, tira lama" }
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
        promptInput.setTextToShowWhenEmpty(voxcraft::u8("Pede cantor, era, estilo, harmonia ou ajuste..."), palette::textDim);
        promptInput.onReturnKey = [this] { submitPrompt(promptInput.getText()); };
        addAndMakeVisible(promptInput);

        sendBtn.setButtonText("MIX");
        sendBtn.setColour(juce::TextButton::buttonColourId, palette::accentAI.withAlpha(0.32f));
        sendBtn.setColour(juce::TextButton::textColourOffId, palette::accentAI.brighter(0.35f));
        sendBtn.onClick = [this] { submitPrompt(promptInput.getText()); };
        addAndMakeVisible(sendBtn);

        startTimerHz(20);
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
        replyBox.setText(voxcraft::u8("A construir cadeia personalizada para \"") + trimmed + "\"...");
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
                    const juce::String tempName = res.suggestedPresetName.isNotEmpty()
                        ? res.suggestedPresetName
                        : voxcraft::ai::MixPromptBuilder::buildPromptPresetName(trimmed);

                    safeThis->processor.applyParameterChangesSmoothly(res.parameterChanges, tempName);
                    safeThis->processor.setTemporaryAIPresetName(tempName);

                    juce::String msg;
                    msg << "[" << res.providerLabel << "]\n" << res.replyText;
                    safeThis->replyBox.setText(msg);

                    if (safeThis->aiAppliedCb)
                        safeThis->aiAppliedCb(tempName);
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
        drawGlassCard(g, getLocalBounds().toFloat(), 11.0f, palette::accentAI, false);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(10);

        avatar.setBounds(area.removeFromTop(88));
        area.removeFromTop(6);

        auto scanRow = area.removeFromTop(28);
        relistenBtn.setBounds(scanRow.removeFromRight(50));
        scanRow.removeFromRight(5);
        analyzeBtn.setBounds(scanRow);
        area.removeFromTop(6);

        diagCard.setBounds(area.removeFromTop(98));
        area.removeFromTop(6);

        // Input row at bottom
        auto inputRow = area.removeFromBottom(32);
        sendBtn.setBounds(inputRow.removeFromRight(56));
        inputRow.removeFromRight(5);
        promptInput.setBounds(inputRow);
        area.removeFromBottom(6);

        // Quick prompt pills (2 rows of 3)
        auto quickArea = area.removeFromBottom(52);
        const int colW = (quickArea.getWidth() - 8) / 3;
        const int rowH = 24;
        for (size_t i = 0; i < quickButtons.size(); ++i)
        {
            const int r = static_cast<int>(i / 3);
            const int c = static_cast<int>(i % 3);
            quickButtons[i]->setBounds(quickArea.getX() + c * (colW + 4),
                                       quickArea.getY() + r * (rowH + 4),
                                       colW, rowH);
        }
        area.removeFromBottom(6);

        // Action row above quick prompts
        auto actRow = area.removeFromBottom(24);
        undoAiBtn.setBounds(actRow.removeFromLeft(84));
        aiModeBtn.setBounds(actRow.removeFromRight(88));
        area.removeFromBottom(6);

        replyBox.setBounds(area);
    }

private:
    void updateScanButtonText(const voxcraft::ai::VocalProfile& prof)
    {
        if (prof.scanState == voxcraft::ai::ScanState::Scanning)
        {
            analyzeBtn.setButtonText("Cancelar (" + juce::String(prof.analyzedSeconds, 1) + "/5.0s)");
            analyzeBtn.setColour(juce::TextButton::buttonColourId, palette::amberWarn.withAlpha(0.32f));
            analyzeBtn.setColour(juce::TextButton::textColourOffId, palette::amberWarn.brighter(0.35f));
        }
        else if (prof.scanState == voxcraft::ai::ScanState::Complete)
        {
            analyzeBtn.setButtonText(voxcraft::u8("Voz Calibrada \xe2\x9c\x93 (Re-analisar)"));
            analyzeBtn.setColour(juce::TextButton::buttonColourId, palette::accentAI.withAlpha(0.28f));
            analyzeBtn.setColour(juce::TextButton::textColourOffId, palette::accentAI.brighter(0.35f));
        }
        else
        {
            analyzeBtn.setButtonText("Analisar Voz (5s)");
            analyzeBtn.setColour(juce::TextButton::buttonColourId, palette::accentTune.withAlpha(0.28f));
            analyzeBtn.setColour(juce::TextButton::textColourOffId, palette::accentTune.brighter(0.35f));
        }
    }

    void timerCallback() override
    {
        const float inPeak = processor.getVocalChain().getInputPeak();
        const bool busy = processor.getAIClient().isBusy();
        const auto cfg = processor.getAIClient().getConfig();
        const auto eff = cfg.resolveEffectiveProvider();

        juce::String modeBadge;
        if (busy)
            modeBadge = "A otimizar cadeia vocal...";
        else if (eff == voxcraft::ai::AIProvider::OfflineOnly)
            modeBadge = "Motor Offline Smart 2.0 (85+ Artistas)";
        else if (eff == voxcraft::ai::AIProvider::Gemini)
            modeBadge = voxcraft::u8("Gemini Cloud AI + Perfil Ac\xc3\xbastico");
        else if (eff == voxcraft::ai::AIProvider::OpenAI)
            modeBadge = voxcraft::u8("OpenAI Cloud AI + Perfil Ac\xc3\xbastico");
        else if (eff == voxcraft::ai::AIProvider::Claude)
            modeBadge = voxcraft::u8("Claude Cloud AI + Perfil Ac\xc3\xbastico");
        else
            modeBadge = voxcraft::u8("Custom AI Proxy + Perfil Ac\xc3\xbastico");

        const auto prof = processor.getVocalAnalyzer().getProfile();
        std::array<float, 128> wave {};
        processor.getVocalAnalyzer().readLiveWaveform(wave.data(), 128);
        avatar.updateState(inPeak, busy, prof, wave, modeBadge);

        if (lastScanState == voxcraft::ai::ScanState::Scanning
            && prof.scanState == voxcraft::ai::ScanState::Complete)
        {
            processor.applyScannedVoiceGainLock();
            replyBox.setText(voxcraft::u8("An\xc3\xa1lise completa! Ganho calibrado (")
                             + juce::String(prof.recommendedInputTrimDb >= 0 ? "+" : "")
                             + juce::String(prof.recommendedInputTrimDb, 1)
                             + voxcraft::u8(" dB). Agora pede qualquer artista ou estilo!"));
        }
        lastScanState = prof.scanState;

        updateScanButtonText(prof);

        if (++tickCounter % 4 == 0)
            diagCard.setProfile(prof);
        updateUndoButton();
    }

    void updateUndoButton()
    {
        undoAiBtn.setEnabled(processor.getPresetManager().canUndo());
    }

    VoxCraftAudioProcessor& processor;
    std::function<void()> openSettingsCb;
    std::function<void()> undoClickedCb;
    std::function<void(const juce::String&)> aiAppliedCb;

    BuddyAvatarView avatar;
    juce::TextButton analyzeBtn, relistenBtn;
    VoiceDiagnosisCard diagCard;
    juce::TextEditor replyBox;
    juce::TextButton undoAiBtn, aiModeBtn;
    std::vector<std::unique_ptr<juce::TextButton>> quickButtons;
    juce::TextEditor promptInput;
    juce::TextButton sendBtn;
    voxcraft::ai::ScanState lastScanState = voxcraft::ai::ScanState::Idle;
    int tickCounter = 0;
};

} // namespace voxcraft::ui
