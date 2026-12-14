#include "PluginEditor.h"
#include "Parameters.h"
#include <map>

using namespace voxcraft::ui;

namespace
{
juce::String formatPanValue(double v)
{
    if (std::abs(v) < 0.8)
        return "C";
    const int pct = static_cast<int>(std::round(std::abs(v)));
    return (v < 0.0) ? (juce::String(pct) + "% L") : (juce::String(pct) + "% R");
}
} // namespace

VoxCraftAudioProcessorEditor::VoxCraftAudioProcessorEditor(VoxCraftAudioProcessor& p)
    : AudioProcessorEditor(&p),
      audioProcessor(p),
      inKnob(p.getAPVTS(),  voxcraft::params::ids::inputGain,  "IN",  currentTheme().accentTune,  " dB", true),
      panKnob(p.getAPVTS(), voxcraft::params::ids::globalPan,  "PAN", currentTheme().accentSpace, "", true, formatPanValue),
      mixKnob(p.getAPVTS(), voxcraft::params::ids::globalMix,  "MIX", currentTheme().accentAI,    "%"),
      outKnob(p.getAPVTS(), voxcraft::params::ids::outputGain, "OUT", currentTheme().accentTune,  " dB", true),
      monitorStage(
          p,
          [this]
          {
              juce::String desc;
              audioProcessor.undoLastChange(desc);
              refreshHeaderState();
          },
          [this](const juce::String& name)
          {
              presetSplashTimer = 2.0f;
              monitorStage.triggerPresetSplash(name);
              refreshHeaderState();
          }),
      talkButton([this] { handleTalkClicked(); }),
      macroTune(p.getAPVTS(),    voxcraft::params::ids::tuneRetuneSpeed, "TUNE",        currentTheme().accentTune,  "%", false, {}, true),
      macroClarity(p.getAPVTS(), voxcraft::params::ids::eqAir,           "CLARITY",     currentTheme().accentTone,  "%", false, {}, true),
      macroComp(p.getAPVTS(),    voxcraft::params::ids::compAmount,      "COMPRESSION", currentTheme().accentDyn,   "%", false, {}, true),
      macroReverb(p.getAPVTS(),  voxcraft::params::ids::reverbMix,       "REVERB",      currentTheme().accentSpace, "%", false, {}, true),
      macroDelay(p.getAPVTS(),   voxcraft::params::ids::delayMix,        "DELAY",       currentTheme().accentFx,    "%", false, {}, true),
      settingsOverlay(p, [this]
      {
          applyThemeIndex(audioProcessor.getPluginSettings().get().themeIndex);
          applyWindowSizeFromSettings();
          refreshHeaderState();
      })
{
    const auto cfg = audioProcessor.getPluginSettings().get();
    setActiveTheme(cfg.themeIndex);
    lookAndFeel.syncThemeColours();
    setLookAndFeel(&lookAndFeel);

    // Top Hardware Header Controls
    guideBtn.setButtonText("?");
    guideBtn.setTooltip("Guia rapido de fluxo (Analisar -> Misturar -> Auto-Gain)");
    guideBtn.onClick = [this]
    {
        showingGuideModal = ! showingGuideModal;
        repaint();
    };
    addAndMakeVisible(guideBtn);

    prevPresetBtn.setButtonText("<");
    prevPresetBtn.onClick = [this] { stepFactoryPreset(-1); };
    addAndMakeVisible(prevPresetBtn);

    presetMenuBtn.setButtonText(audioProcessor.getCurrentPresetName() + "  v");
    presetMenuBtn.onClick = [this] { showPresetMenu(); };
    addAndMakeVisible(presetMenuBtn);

    nextPresetBtn.setButtonText(">");
    nextPresetBtn.onClick = [this] { stepFactoryPreset(+1); };
    addAndMakeVisible(nextPresetBtn);

    savePresetBtn.setButtonText("+");
    savePresetBtn.setTooltip("Guardar preset personalizado");
    savePresetBtn.onClick = [this] { showSavePresetBar(true); };
    addAndMakeVisible(savePresetBtn);

    saveNameEdit.setTextToShowWhenEmpty("Nome do preset...", currentTheme().textDim);
    saveNameEdit.onReturnKey = [this]
    {
        if (audioProcessor.getPresetManager().saveUserPreset(saveNameEdit.getText(), audioProcessor.getAPVTS()))
            audioProcessor.setCurrentPresetName(saveNameEdit.getText().trim());
        showSavePresetBar(false);
        refreshHeaderState();
    };
    addChildComponent(saveNameEdit);

    saveConfirmBtn.setButtonText("OK");
    saveConfirmBtn.onClick = [this]
    {
        if (audioProcessor.getPresetManager().saveUserPreset(saveNameEdit.getText(), audioProcessor.getAPVTS()))
            audioProcessor.setCurrentPresetName(saveNameEdit.getText().trim());
        showSavePresetBar(false);
        refreshHeaderState();
    };
    addChildComponent(saveConfirmBtn);

    saveCancelBtn.setButtonText("X");
    saveCancelBtn.onClick = [this] { showSavePresetBar(false); };
    addChildComponent(saveCancelBtn);

    engineModeBtn.setButtonText("STUDIO HQ");
    engineModeBtn.setTooltip(voxcraft::u8("STUDIO HQ = Qualidade m\xc3\xa1xima (pode ouvir em direto) | LIVE = Gravar em direto (~22ms)"));
    engineModeBtn.onClick = [this]
    {
        if (auto* param = audioProcessor.getAPVTS().getParameter(voxcraft::params::ids::tuneMode))
        {
            const int cur = static_cast<int>(std::round(audioProcessor.getAPVTS().getRawParameterValue(voxcraft::params::ids::tuneMode)->load()));
            const float next = (cur == 0) ? 1.0f : 0.0f;
            param->beginChangeGesture();
            param->setValueNotifyingHost(next);
            param->endChangeGesture();
            refreshHeaderState();
        }
    };
    addAndMakeVisible(engineModeBtn);

    analyzeVoiceBtn.setButtonText("Analisar Voz");
    analyzeVoiceBtn.setTooltip(voxcraft::u8("Abrir an\xc3\xa1lise profunda de DNA Vocal & Auto-Gain"));
    analyzeVoiceBtn.onClick = [this]
    {
        monitorStage.selectTab(7);
        if (audioProcessor.getVocalAnalyzer().getScanState() == voxcraft::ai::ScanState::Idle)
            audioProcessor.getVocalAnalyzer().startGuidedScan(audioProcessor.getPluginSettings().get().voiceScanDurationSec);
        refreshHeaderState();
    };
    addAndMakeVisible(analyzeVoiceBtn);

    autoGainBtn.setButtonText("AUTO-GAIN");
    autoGainBtn.setClickingTogglesState(true);
    autoGainBtn.setTooltip(voxcraft::u8("Auto-Gain P\xc3\xb3s-Grava\xc3\xa7\xc3\xa3o: calibra o ganho ideal de toda a faixa gravada"));
    autoGainBtn.onClick = [this]
    {
        // If user turns Auto-Gain ON when no track calibration has been measured yet, open Voice/Auto-Gain view!
        if (autoGainBtn.getToggleState() && ! audioProcessor.getVocalChain().getAutoGainReport().hasValidMeasurement)
            monitorStage.selectTab(7);
        refreshHeaderState();
    };
    addAndMakeVisible(autoGainBtn);
    autoGainAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        p.getAPVTS(), voxcraft::params::ids::autoGain, autoGainBtn);

    undoBtn.setButtonText("Undo");
    undoBtn.onClick = [this]
    {
        juce::String d;
        audioProcessor.undoLastChange(d);
        refreshHeaderState();
    };
    addAndMakeVisible(undoBtn);

    redoBtn.setButtonText("Redo");
    redoBtn.onClick = [this]
    {
        juce::String d;
        audioProcessor.redoLastChange(d);
        refreshHeaderState();
    };
    addAndMakeVisible(redoBtn);

    abBtn.setButtonText("A");
    abBtn.setTooltip("Alternar Slot A / B");
    abBtn.onClick = [this]
    {
        audioProcessor.toggleAB();
        refreshHeaderState();
    };
    addAndMakeVisible(abBtn);

    settingsBtn.setButtonText("Config");
    settingsBtn.onClick = [this]
    {
        settingsOverlay.openOnTab(0);
    };
    addAndMakeVisible(settingsBtn);

    addAndMakeVisible(inKnob);
    addAndMakeVisible(panKnob);
    addAndMakeVisible(mixKnob);
    addAndMakeVisible(outKnob);

    addAndMakeVisible(monitorStage);
    addAndMakeVisible(mascotCapsule);

    addAndMakeVisible(talkButton);
    addAndMakeVisible(macroTune);
    addAndMakeVisible(macroClarity);
    addAndMakeVisible(macroComp);
    addAndMakeVisible(macroReverb);
    addAndMakeVisible(macroDelay);

    // Turning DELAY macro knob up automatically enables Delay if it was off
    macroDelay.slider.onValueChange = [this]
    {
        if (macroDelay.slider.isMouseButtonDown() && macroDelay.slider.getValue() > 1.5)
        {
            if (auto* dOn = audioProcessor.getAPVTS().getParameter(voxcraft::params::ids::delayOn))
            {
                if (dOn->getValue() < 0.5f)
                {
                    dOn->beginChangeGesture();
                    dOn->setValueNotifyingHost(1.0f);
                    dOn->endChangeGesture();
                }
            }
        }
    };

    bypassBtn.setButtonText("BYPASS");
    bypassBtn.setClickingTogglesState(true);
    bypassBtn.setTooltip(voxcraft::u8("Comparar rapidamente o \xc3\xa1udio original seco vs processado"));
    addAndMakeVisible(bypassBtn);
    bypassAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        p.getAPVTS(), voxcraft::params::ids::masterBypass, bypassBtn);

    addChildComponent(settingsOverlay);

    setResizable(true, true);
    setResizeLimits(1000, 640, 1800, 1120);
    const auto sz = cfg.getPreferredWindowSize();
    setSize(sz.first, sz.second);

    applyThemeIndex(cfg.themeIndex);
    refreshHeaderState();
    startTimerHz(30);
}

VoxCraftAudioProcessorEditor::~VoxCraftAudioProcessorEditor()
{
    stopTimer();
    talkRecognizer.cancel();
    setLookAndFeel(nullptr);
}

void VoxCraftAudioProcessorEditor::applyWindowSizeFromSettings()
{
    const auto sz = audioProcessor.getPluginSettings().get().getPreferredWindowSize();
    if (getWidth() != sz.first || getHeight() != sz.second)
        setSize(sz.first, sz.second);
}

void VoxCraftAudioProcessorEditor::applyThemeIndex(int idx)
{
    setActiveTheme(idx);
    lookAndFeel.syncThemeColours();
    monitorStage.syncThemeColours();
    settingsOverlay.syncThemeColours();

    const auto th = currentTheme();
    for (auto* k : { &inKnob, &panKnob, &mixKnob, &outKnob, &macroTune, &macroClarity, &macroComp, &macroReverb, &macroDelay })
        k->syncLabelTheme();

    inKnob.setAccentColour(th.accentTune);
    panKnob.setAccentColour(th.accentSpace);
    mixKnob.setAccentColour(th.accentAI);
    outKnob.setAccentColour(th.accentTune);
    macroTune.setAccentColour(th.accentTune);
    macroClarity.setAccentColour(th.accentTone);
    macroComp.setAccentColour(th.accentDyn);
    macroReverb.setAccentColour(th.accentSpace);
    macroDelay.setAccentColour(th.accentFx);

    refreshHeaderState();
    repaint();
}

void VoxCraftAudioProcessorEditor::handleTalkClicked()
{
    const auto cfg = audioProcessor.getPluginSettings().get();
    if (talkRecognizer.isTranscribing())
        return;

    if (! talkRecognizer.isListening())
    {
        talkRecognizer.startListening(audioProcessor, cfg);
        monitorStage.selectTab(0);
        monitorStage.getHomeAiView().setTalkStatusMessage(voxcraft::u8("A ouvir o teu microfone... Fala o que queres e carrega em TALK para terminar."));
        return;
    }

    monitorStage.getHomeAiView().setTalkStatusMessage(voxcraft::u8("A transcrever comando de voz..."));
    juce::Component::SafePointer<VoxCraftAudioProcessorEditor> safeThis(this);
    talkRecognizer.stopAndTranscribeAsync(audioProcessor.getAIClient().getConfig(), cfg,
        [safeThis](voxcraft::ai::SpeechResult res)
        {
            if (safeThis == nullptr)
                return;

            if (res.success && res.transcript.isNotEmpty())
            {
                const auto curCfg = safeThis->audioProcessor.getPluginSettings().get();
                if (curCfg.autoSubmitVoicePrompt)
                {
                    safeThis->monitorStage.selectTab(0);
                    safeThis->monitorStage.getHomeAiView().submitPrompt(res.transcript);
                }
                else
                {
                    safeThis->monitorStage.selectTab(0);
                    safeThis->monitorStage.getHomeAiView().setTalkStatusMessage(
                        "[" + res.engineLabel + "] Reconhecido: \"" + res.transcript + "\"", res.transcript);
                }
            }
            else
            {
                safeThis->monitorStage.selectTab(0);
                safeThis->monitorStage.getHomeAiView().setTalkStatusMessage("TALK: " + res.errorMessage);
            }
        });
}

void VoxCraftAudioProcessorEditor::showSavePresetBar(bool show)
{
    showingSaveBar = show;
    guideBtn.setVisible(! show);
    prevPresetBtn.setVisible(! show);
    presetMenuBtn.setVisible(! show);
    nextPresetBtn.setVisible(! show);
    savePresetBtn.setVisible(! show);

    saveNameEdit.setVisible(show);
    saveConfirmBtn.setVisible(show);
    saveCancelBtn.setVisible(show);
    if (show)
    {
        juce::String prefill = audioProcessor.getCurrentPresetName();
        if (prefill.startsWithIgnoreCase("AI: "))
            prefill = prefill.substring(4).trim();
        else if (! audioProcessor.isTemporaryAIPreset())
            prefill.clear();

        saveNameEdit.setText(prefill, juce::dontSendNotification);
        saveNameEdit.selectAll();
        saveNameEdit.grabKeyboardFocus();
    }
    resized();
}

void VoxCraftAudioProcessorEditor::stepFactoryPreset(int delta)
{
    const auto& all = audioProcessor.getPresetManager().getFactoryPresets();
    if (all.empty()) return;

    int cur = audioProcessor.getCurrentProgram();
    if (audioProcessor.isTemporaryAIPreset() || cur < 0 || cur >= static_cast<int>(all.size()))
        cur = 0;

    const int next = (cur + delta + static_cast<int>(all.size())) % static_cast<int>(all.size());
    audioProcessor.setCurrentProgram(next);
    presetSplashTimer = 2.0f;
    monitorStage.triggerPresetSplash(all[static_cast<size_t>(next)].name);
    refreshHeaderState();
}

void VoxCraftAudioProcessorEditor::showPresetMenu()
{
    juce::PopupMenu menu;
    const auto allPresets = audioProcessor.getPresetManager().getAllPresets();

    const std::vector<juce::String> catOrder {
        "My Presets",
        "Studio Strips",
        "Artists - Male",
        "Artists - Female",
        "Background & Harmonies",
        "Spatial & Single-Ear",
        "Hip-Hop & Trap",
        "R&B & Pop",
        "Rock, Indie & Acoustic",
        "Creative & Lo-Fi FX"
    };

    int itemId = 1;
    std::map<int, voxcraft::presets::Preset> idMap;

    for (const auto& cat : catOrder)
    {
        juce::PopupMenu sub;
        int countInCat = 0;
        for (const auto& pr : allPresets)
        {
            if (pr.category == cat)
            {
                const bool isCurrent = (! audioProcessor.isTemporaryAIPreset())
                                    && (pr.name == audioProcessor.getCurrentPresetName());
                sub.addItem(itemId, pr.name, true, isCurrent);
                idMap[itemId] = pr;
                ++itemId;
                ++countInCat;
            }
        }
        if (countInCat > 0)
            menu.addSubMenu(cat + " (" + juce::String(countInCat) + ")", sub);
    }

    juce::Component::SafePointer<VoxCraftAudioProcessorEditor> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&presetMenuBtn),
        [safeThis, idMap = std::move(idMap)](int chosen)
        {
            if (safeThis == nullptr || chosen <= 0)
                return;
            auto it = idMap.find(chosen);
            if (it != idMap.end())
            {
                safeThis->audioProcessor.applyPreset(it->second, true);
                safeThis->presetSplashTimer = 2.0f;
                safeThis->monitorStage.triggerPresetSplash(it->second.name);
                safeThis->refreshHeaderState();
            }
        });
}

void VoxCraftAudioProcessorEditor::refreshHeaderState()
{
    const auto th = currentTheme();
    const bool isTempAI = audioProcessor.isTemporaryAIPreset();
    const juce::String name = audioProcessor.getCurrentPresetName();

    if (isTempAI)
    {
        presetMenuBtn.setButtonText(voxcraft::u8("\xe2\x97\x8f ") + name + " *");
        presetMenuBtn.setColour(juce::TextButton::buttonColourId, th.amberWarn.withAlpha(0.26f));
        presetMenuBtn.setColour(juce::TextButton::textColourOffId, th.amberWarn.brighter(0.25f));
    }
    else
    {
        presetMenuBtn.setButtonText(name);
        presetMenuBtn.setColour(juce::TextButton::buttonColourId, th.bgInput);
        presetMenuBtn.setColour(juce::TextButton::textColourOffId, th.textMain);
    }

    for (auto* b : { &guideBtn, &prevPresetBtn, &nextPresetBtn, &savePresetBtn, &undoBtn, &redoBtn, &abBtn, &settingsBtn })
    {
        b->setColour(juce::TextButton::buttonColourId, th.hwBtnBg);
        b->setColour(juce::TextButton::textColourOffId, th.hwTextMain);
    }

    const int modeIdx = static_cast<int>(std::round(audioProcessor.getAPVTS().getRawParameterValue(voxcraft::params::ids::tuneMode)->load()));
    engineModeBtn.setButtonText(modeIdx == 0 ? "LIVE ~22ms" : "STUDIO HQ");
    engineModeBtn.setColour(juce::TextButton::buttonColourId,
                            modeIdx == 0 ? th.amberWarn.withAlpha(0.32f) : th.accentAI.withAlpha(0.26f));
    engineModeBtn.setColour(juce::TextButton::textColourOffId, th.hwTextMain);

    const auto vProf = audioProcessor.getVocalAnalyzer().getProfile();
    if (vProf.scanState == voxcraft::ai::ScanState::Scanning)
    {
        analyzeVoiceBtn.setButtonText("Voz " + juce::String(vProf.analyzedSeconds, 1) + "s...");
        analyzeVoiceBtn.setColour(juce::TextButton::buttonColourId, th.amberWarn.withAlpha(0.35f));
    }
    else if (vProf.hasSignal)
    {
        analyzeVoiceBtn.setButtonText("DNA OK");
        analyzeVoiceBtn.setColour(juce::TextButton::buttonColourId, th.accentTune.withAlpha(0.28f));
    }
    else
    {
        analyzeVoiceBtn.setButtonText("Analisar Voz");
        analyzeVoiceBtn.setColour(juce::TextButton::buttonColourId, th.hwBtnBg);
    }
    analyzeVoiceBtn.setColour(juce::TextButton::textColourOffId, th.hwTextMain);

    const auto agRep = audioProcessor.getVocalChain().getAutoGainReport();
    const bool agOn  = autoGainBtn.getToggleState();
    if (agRep.state == voxcraft::dsp::AutoGainScanState::Measuring)
    {
        autoGainBtn.setButtonText("Medindo " + juce::String(agRep.measuredSec, 1) + "s");
        autoGainBtn.setColour(juce::TextButton::buttonColourId, th.amberWarn.withAlpha(0.34f));
    }
    else if (agOn && agRep.hasValidMeasurement)
    {
        autoGainBtn.setButtonText("AG " + juce::String(agRep.appliedOutTrimDb >= 0 ? "+" : "") + juce::String(agRep.appliedOutTrimDb, 1) + "dB");
        autoGainBtn.setColour(juce::TextButton::buttonOnColourId, th.accentAI.withAlpha(0.45f));
    }
    else
    {
        autoGainBtn.setButtonText(agRep.hasValidMeasurement ? "AG OFF" : "Auto-Gain");
        autoGainBtn.setColour(juce::TextButton::buttonColourId, th.hwBtnBg);
    }
    autoGainBtn.setColour(juce::TextButton::textColourOffId, th.hwTextMain);
    autoGainBtn.setColour(juce::TextButton::textColourOnId, th.hwTextMain);

    const bool isBypassed = bypassBtn.getToggleState();
    bypassBtn.setButtonText(isBypassed ? "BYPASSED" : "BYPASS");
    bypassBtn.setColour(juce::TextButton::buttonColourId, th.hwBtnBg);
    bypassBtn.setColour(juce::TextButton::buttonOnColourId, th.danger.withAlpha(0.36f));
    bypassBtn.setColour(juce::TextButton::textColourOffId, th.hwTextMain);
    bypassBtn.setColour(juce::TextButton::textColourOnId, th.hwTextMain);

    const bool isB = audioProcessor.isSlotBActive();
    abBtn.setButtonText(isB ? "B" : "A");
    undoBtn.setEnabled(audioProcessor.getPresetManager().canUndo());
    redoBtn.setEnabled(audioProcessor.getPresetManager().canRedo());
}

void VoxCraftAudioProcessorEditor::timerCallback()
{
    const auto& chain = audioProcessor.getVocalChain();
    inPeakL  = std::max(chain.getInputPeakL(),  inPeakL  * 0.80f);
    inPeakR  = std::max(chain.getInputPeakR(),  inPeakR  * 0.80f);
    outPeakL = std::max(chain.getOutputPeakL(), outPeakL * 0.80f);
    outPeakR = std::max(chain.getOutputPeakR(), outPeakR * 0.80f);

    const auto cfg = audioProcessor.getPluginSettings().get();
    ++timerTick;
    if (cfg.animationQuality == 1 && (timerTick % 2 != 0)) // throttle animation steps on 20fps Reduced mode
        return;

    animPhase += (cfg.animationQuality == 0) ? 0.08f : 0.14f;
    if (animPhase > 62.83185f) animPhase -= 62.83185f;
    if (presetSplashTimer > 0.0f)
        presetSplashTimer = std::max(0.0f, presetSplashTimer - (1.0f / 30.0f));

    const auto prof = audioProcessor.getVocalAnalyzer().getProfile();
    const bool isListening = talkRecognizer.isListening();
    const bool isBusySpeech = talkRecognizer.isTranscribing();
    const bool isBusyAI = audioProcessor.getAIClient().isBusy();

    // Auto-apply detected key/voice-type when guided scan completes (if setting enabled)
    if (lastVoiceScanState == voxcraft::ai::ScanState::Scanning
        && prof.scanState == voxcraft::ai::ScanState::Complete
        && cfg.autoApplyDetectedKey)
    {
        audioProcessor.applyDetectedKeyToTune();
    }
    lastVoiceScanState = prof.scanState;

    mascotCapsule.updateAnimationState(
        std::max(inPeakL, inPeakR),
        prof.voiceCurrentlyActive,
        prof.scanState == voxcraft::ai::ScanState::Scanning,
        isListening,
        isBusyAI || isBusySpeech,
        presetSplashTimer > 0.0f,
        cfg.animationQuality);

    talkButton.setStates(isListening, isBusySpeech, talkRecognizer.getLiveLevel(), animPhase);

    const bool bp = bypassBtn.getToggleState();
    const bool ag = autoGainBtn.getToggleState();
    const int md  = static_cast<int>(std::round(audioProcessor.getAPVTS().getRawParameterValue(voxcraft::params::ids::tuneMode)->load()));
    const int agSt = static_cast<int>(chain.getAutoGainState());
    if (bp != lastBypassState || ag != lastAutoGainState || md != lastEngineMode || agSt != lastAgStateInt)
    {
        lastBypassState = bp;
        lastAutoGainState = ag;
        lastEngineMode = md;
        lastAgStateInt = agSt;
        refreshHeaderState();
        repaint();
    }

    repaint(metersBounds);
    repaint(bypassBtn.getBounds().expanded(0, 14));
}

void VoxCraftAudioProcessorEditor::paint(juce::Graphics& g)
{
    const auto th = currentTheme();
    auto b = getLocalBounds().toFloat();

    // Rich Hardware Studio Chassis Gradient Background
    juce::ColourGradient chassisG(th.chassisTop, 0.0f, 0.0f, th.chassisBot, 0.0f, b.getBottom(), false);
    g.setGradientFill(chassisG);
    g.fillRect(b);

    // Subtle chassis horizontal groove separating top bar & main deck
    g.setColour(th.chassisBevelDark.withAlpha(0.35f));
    g.drawHorizontalLine(55, 10.0f, b.getRight() - 10.0f);
    g.setColour(juce::Colours::white.withAlpha(0.28f));
    g.drawHorizontalLine(56, 10.0f, b.getRight() - 10.0f);

    // Centered Hero Monitor Beveled Metallic Frame with 4 corner screws
    if (! monitorBezelBounds.isEmpty())
        drawScreenBezel(g, monitorBezelBounds.toFloat(), monitorStage.getBounds().toFloat());

    // Twin Left & Right Chrome Hardware Grab Handles
    if (! leftHandleBounds.isEmpty())  drawGrabHandle(g, leftHandleBounds.toFloat());
    if (! rightHandleBounds.isEmpty()) drawGrabHandle(g, rightHandleBounds.toFloat());

    // Bypass Status LED centered above hardware BYPASS switch
    {
        auto bRect = bypassBtn.getBounds().toFloat();
        const float ledCx = bRect.getCentreX();
        const float ledCy = bRect.getY() - 10.0f;
        const bool isBp = bypassBtn.getToggleState();
        const auto ledCol = isBp ? th.danger : th.accentAI;
        g.setColour(ledCol.withAlpha(0.36f));
        g.fillEllipse(ledCx - 7.0f, ledCy - 7.0f, 14.0f, 14.0f);
        g.setColour(th.chassisBevelDark);
        g.fillRoundedRectangle(ledCx - 5.5f, ledCy - 4.5f, 11.0f, 9.0f, 2.5f);
        g.setColour(ledCol);
        g.fillRoundedRectangle(ledCx - 4.0f, ledCy - 3.0f, 8.0f, 6.0f, 2.0f);
    }

    // Compact Dual Stereo Peak Meters (IN & OUT)
    if (! metersBounds.isEmpty())
    {
        auto mb = metersBounds.toFloat();
        auto inArea  = mb.removeFromLeft(mb.getWidth() * 0.45f);
        auto outArea = mb.removeFromRight(mb.getWidth() * 0.82f);

        auto drawStereoPair = [&](juce::Rectangle<float> area, float pL, float pR, const char* lbl)
        {
            g.setColour(th.hwTextMain);
            g.setFont(makeFont(8.0f, true));
            g.drawText(lbl, area.removeFromBottom(10.0f), juce::Justification::centred);

            auto clipBox = area.removeFromTop(4.5f);
            const bool clipped = (std::max(pL, pR) > 0.96f);
            g.setColour(clipped ? th.danger : th.bgInput);
            g.fillRoundedRectangle(clipBox.reduced(1.0f, 0.5f), 2.0f);
            area.removeFromTop(1.5f);

            auto barL = area.removeFromLeft(area.getWidth() * 0.45f);
            auto barR = area.removeFromRight(area.getWidth() * 0.82f);

            for (auto pair : { std::pair(barL, pL), std::pair(barR, pR) })
            {
                const auto r = pair.first;
                const float pk = pair.second;
                g.setColour(th.bgInput);
                g.fillRoundedRectangle(r, 2.0f);

                const float db = 20.0f * std::log10(std::max(1e-4f, pk));
                const float norm = std::clamp((db + 54.0f) / 54.0f, 0.0f, 1.0f);
                if (norm > 0.01f)
                {
                    const float h = r.getHeight() * norm;
                    juce::ColourGradient mg(th.accentAI, r.getX(), r.getBottom(),
                                            th.danger, r.getX(), r.getY(), false);
                    mg.addColour(0.68, th.accentTone);
                    g.setGradientFill(mg);
                    g.fillRoundedRectangle(r.getX(), r.getBottom() - h, r.getWidth(), h, 2.0f);
                }
            }
        };

        drawStereoPair(inArea,  inPeakL,  inPeakR,  "IN");
        drawStereoPair(outArea, outPeakL, outPeakR, "OUT");
    }
}

void VoxCraftAudioProcessorEditor::paintOverChildren(juce::Graphics& g)
{
    const auto th = currentTheme();
    if (bypassBtn.getToggleState())
    {
        auto rackArea = monitorStage.getBounds().toFloat();
        g.setColour(th.bgDeep.withAlpha(0.45f));
        g.fillRoundedRectangle(rackArea, 12.0f);

        auto pill = rackArea.withSizeKeepingCentre(310.0f, 36.0f);
        g.setColour(th.bgPanel.withAlpha(0.95f));
        g.fillRoundedRectangle(pill, 18.0f);
        g.setColour(th.danger.withAlpha(0.88f));
        g.drawRoundedRectangle(pill, 18.0f, 1.6f);
        g.setColour(th.danger.brighter(0.35f));
        g.setFont(makeFont(12.0f, true));
        g.drawText(voxcraft::u8("MASTER BYPASS ATIVO - \xc3\x81UDIO ORIGINAL"), pill, juce::Justification::centred);
    }

    if (showingGuideModal)
    {
        auto card = getLocalBounds().toFloat().withSizeKeepingCentre(540.0f, 250.0f);
        g.setColour(juce::Colours::black.withAlpha(0.60f));
        g.fillAll();
        drawGlassCard(g, card, 14.0f, th.accentAI, true);

        auto in = card.reduced(20.0f, 16.0f);
        g.setColour(th.accentAI);
        g.setFont(makeFont(15.0f, true));
        g.drawText("FLUXO DE TRABALHO RECOMENDADO (VOXCRAFT AI 3.0)", in.removeFromTop(26.0f), juce::Justification::left);
        in.removeFromTop(6.0f);

        g.setColour(th.textMain);
        g.setFont(makeFont(12.0f));
        const juce::String guideText = voxcraft::u8(
            "1. ANALISAR VOZ: Clica 'Analisar Voz' e canta ou reproduz a voz no FL Studio.\n"
            "   O plugin mede registo, tom, picos de resson\xc3\xa2ncia, sibil\xc3\xa2ncia e LUFS.\n\n"
            "2. PEDIR OU FALAR (TALK): Carrega no bot\xc3\xa3o vermelho TALK em baixo para\n"
            "   falar o pedido por voz, ou escreve/escolhe um dos 152+ presets.\n\n"
            "3. MODO LIVE vs STUDIO HQ: Usa 'LIVE' ao gravar (~22ms sem eco) e deixa\n"
            "   'STUDIO HQ' para mistura final e playback com 4x Oversampling.\n\n"
            "4. AUTO-GAIN P\xc3\x93S-GRAVA\xc3\x87\xc3\x83O: No fim, abre VOZ/GAIN -> 'Analisar Faixa' -> Play\n"
            "   na grava\xc3\xa7\xc3\xa3o inteira -> 'Aplicar Gain Ideal' para nivelar sem erros!\n\n"
            "(Clica novamente em '?' para fechar este guia)");
        g.drawFittedText(guideText, in.toNearestInt(), juce::Justification::topLeft, 12);
    }
}

void VoxCraftAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds();

    // 1. Top Hardware Header (55px)
    auto header = bounds.removeFromTop(55).reduced(12, 6);
    guideBtn.setBounds(header.removeFromLeft(28).withSizeKeepingCentre(26, 26));
    header.removeFromLeft(6);

    if (showingSaveBar)
    {
        auto saveW = header.removeFromLeft(260);
        saveCancelBtn.setBounds(saveW.removeFromRight(26).withSizeKeepingCentre(24, 26));
        saveW.removeFromRight(3);
        saveConfirmBtn.setBounds(saveW.removeFromRight(36).withSizeKeepingCentre(34, 26));
        saveW.removeFromRight(4);
        saveNameEdit.setBounds(saveW.withSizeKeepingCentre(saveW.getWidth(), 26));
    }
    else
    {
        prevPresetBtn.setBounds(header.removeFromLeft(24).withSizeKeepingCentre(22, 26));
        header.removeFromLeft(3);
        const int pBtnW = std::clamp(static_cast<int>(getWidth() * 0.16f), 145, 220);
        presetMenuBtn.setBounds(header.removeFromLeft(pBtnW).withSizeKeepingCentre(pBtnW, 26));
        header.removeFromLeft(3);
        nextPresetBtn.setBounds(header.removeFromLeft(24).withSizeKeepingCentre(22, 26));
        header.removeFromLeft(3);
        savePresetBtn.setBounds(header.removeFromLeft(26).withSizeKeepingCentre(24, 26));
    }
    header.removeFromLeft(8);

    // Right side of header: Stereo LED Meters + 4 mini global knobs + Config
    metersBounds = header.removeFromRight(48).reduced(0, 2);
    header.removeFromRight(4);
    outKnob.setBounds(header.removeFromRight(48));
    mixKnob.setBounds(header.removeFromRight(48));
    panKnob.setBounds(header.removeFromRight(50));
    inKnob.setBounds(header.removeFromRight(48));
    header.removeFromRight(6);

    settingsBtn.setBounds(header.removeFromRight(58).withSizeKeepingCentre(56, 26));
    header.removeFromRight(4);
    abBtn.setBounds(header.removeFromRight(28).withSizeKeepingCentre(26, 26));
    header.removeFromRight(3);
    redoBtn.setBounds(header.removeFromRight(44).withSizeKeepingCentre(42, 26));
    header.removeFromRight(3);
    undoBtn.setBounds(header.removeFromRight(44).withSizeKeepingCentre(42, 26));
    header.removeFromRight(8);

    // Center workflow strip in remaining header space: LIVE/STUDIO | Analisar Voz | Auto-Gain
    const int remW = std::max(180, header.getWidth());
    const int btnW3 = (remW - 8) / 3;
    engineModeBtn.setBounds(header.removeFromLeft(btnW3).withSizeKeepingCentre(btnW3, 26));
    header.removeFromLeft(4);
    analyzeVoiceBtn.setBounds(header.removeFromLeft(btnW3).withSizeKeepingCentre(btnW3, 26));
    header.removeFromLeft(4);
    autoGainBtn.setBounds(header.removeFromLeft(btnW3).withSizeKeepingCentre(btnW3, 26));

    // 2. Bottom Tactile Macro Console (112px)
    auto botConsole = bounds.removeFromBottom(112).reduced(10, 6);
    leftHandleBounds  = botConsole.removeFromLeft(30);
    rightHandleBounds = botConsole.removeFromRight(30);
    botConsole.removeFromLeft(12);
    botConsole.removeFromRight(12);

    talkButton.setBounds(botConsole.removeFromLeft(86).withSizeKeepingCentre(82, 92));
    botConsole.removeFromLeft(16);

    auto bpArea = botConsole.removeFromRight(106);
    bypassBtn.setBounds(bpArea.withSizeKeepingCentre(98, 42).translated(0, 6));
    botConsole.removeFromRight(14);

    // 5 Centered Big Sculpted Hardware Macro Knobs
    const int macroTotalW = std::min(680, botConsole.getWidth());
    auto macroRow = botConsole.withSizeKeepingCentre(macroTotalW, botConsole.getHeight());
    const int mkW = (macroRow.getWidth() - 24) / 5;
    macroTune.setBounds(macroRow.getX(), macroRow.getY(), mkW, macroRow.getHeight());
    macroClarity.setBounds(macroRow.getX() + (mkW + 6), macroRow.getY(), mkW, macroRow.getHeight());
    macroComp.setBounds(macroRow.getX() + 2 * (mkW + 6), macroRow.getY(), mkW, macroRow.getHeight());
    macroReverb.setBounds(macroRow.getX() + 3 * (mkW + 6), macroRow.getY(), mkW, macroRow.getHeight());
    macroDelay.setBounds(macroRow.getX() + 4 * (mkW + 6), macroRow.getY(), mkW, macroRow.getHeight());

    // 3. Center Hero Stage (Monitor Bezel + Capsule)
    auto stage = bounds.reduced(16, 4);
    const int capW = std::clamp(static_cast<int>(stage.getWidth() * 0.235f), 205, 290);
    mascotCapsule.setBounds(stage.removeFromRight(capW));
    stage.removeFromRight(14);

    monitorBezelBounds = stage;
    monitorStage.setBounds(monitorBezelBounds.reduced(14, 14));

    settingsOverlay.setBounds(getLocalBounds());
}
