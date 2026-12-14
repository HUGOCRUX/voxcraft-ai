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
              mascotCapsule.triggerCelebrationBurst();
              refreshHeaderState();
          }),
      talkButton([this] { handleTalkClicked(); }),
      macroTune(p.getAPVTS(),    voxcraft::params::ids::tuneRetuneSpeed, "TUNE",        currentTheme().accentTune,  "%", false, {}, true),
      macroClarity(p.getAPVTS(), voxcraft::params::ids::eqAir,           "CLARITY",     currentTheme().accentTone,  "%", false, {}, true),
      macroComp(p.getAPVTS(),    voxcraft::params::ids::compAmount,      "COMPRESSION", currentTheme().accentDyn,   "%", false, {}, true),
      macroReverb(p.getAPVTS(),  voxcraft::params::ids::reverbMix,       "REVERB",      currentTheme().accentSpace, "%", false, {}, true),
      macroDelay(p.getAPVTS(),   voxcraft::params::ids::delayMix,        "DELAY",       currentTheme().accentFx,    "%", false, {}, true),
      presetBrowser(
          p,
          [this](const juce::String& name)
          {
              presetSplashTimer = 2.0f;
              monitorStage.triggerPresetSplash(name);
              mascotCapsule.triggerCelebrationBurst();
              refreshHeaderState();
          },
          [this] { refreshHeaderState(); }),
      settingsOverlay(p, [this]
      {
          const auto cfgNow = audioProcessor.getPluginSettings().get();
          applyThemeIndex(cfgNow.themeIndex);
          applyLanguageIndex(cfgNow.uiLanguage);
          syncTooltipsFromSettings();
          applyWindowSizeFromSettings();
          updateTimerRate();
          refreshHeaderState();
      })
{
    const auto cfg = audioProcessor.getPluginSettings().get();
    voxcraft::i18n::setActiveLanguage(cfg.uiLanguage);
    setActiveTheme(cfg.themeIndex);
    lookAndFeel.syncThemeColours();
    setLookAndFeel(&lookAndFeel);
    syncTooltipsFromSettings();

    // Top Hardware Header Controls
    guideBtn.setButtonText("?");
    guideBtn.onClick = [this]
    {
        showingGuideModal = ! showingGuideModal;
        repaint();
    };
    addAndMakeVisible(guideBtn);

    prevPresetBtn.setButtonText("<");
    prevPresetBtn.onClick = [this] { stepFactoryPreset(-1); };
    addAndMakeVisible(prevPresetBtn);

    presetMenuBtn.onClick = [this] { presetBrowser.openBrowser(); };
    addAndMakeVisible(presetMenuBtn);

    favPresetBtn.onClick = [this]
    {
        audioProcessor.getPresetManager().toggleFavorite(audioProcessor.getCurrentPresetName());
        refreshHeaderState();
    };
    addAndMakeVisible(favPresetBtn);

    nextPresetBtn.setButtonText(">");
    nextPresetBtn.onClick = [this] { stepFactoryPreset(+1); };
    addAndMakeVisible(nextPresetBtn);

    savePresetBtn.setButtonText("+");
    savePresetBtn.onClick = [this] { showSavePresetBar(true); };
    addAndMakeVisible(savePresetBtn);

    saveNameEdit.onReturnKey = [this]
    {
        if (audioProcessor.getPresetManager().saveUserPreset(saveNameEdit.getText(), audioProcessor.getAPVTS()))
            audioProcessor.setCurrentPresetName(saveNameEdit.getText().trim());
        showSavePresetBar(false);
        refreshHeaderState();
    };
    addChildComponent(saveNameEdit);

    saveConfirmBtn.onClick = [this]
    {
        if (audioProcessor.getPresetManager().saveUserPreset(saveNameEdit.getText(), audioProcessor.getAPVTS()))
            audioProcessor.setCurrentPresetName(saveNameEdit.getText().trim());
        showSavePresetBar(false);
        refreshHeaderState();
    };
    addChildComponent(saveConfirmBtn);

    saveCancelBtn.onClick = [this] { showSavePresetBar(false); };
    addChildComponent(saveCancelBtn);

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

    analyzeVoiceBtn.onClick = [this]
    {
        monitorStage.selectTab(7);
        if (audioProcessor.getVocalAnalyzer().getScanState() == voxcraft::ai::ScanState::Idle)
            audioProcessor.getVocalAnalyzer().startGuidedScan(audioProcessor.getPluginSettings().get().voiceScanDurationSec);
        refreshHeaderState();
    };
    addAndMakeVisible(analyzeVoiceBtn);

    autoGainBtn.setClickingTogglesState(true);
    autoGainBtn.onClick = [this]
    {
        if (autoGainBtn.getToggleState() && ! audioProcessor.getVocalChain().getAutoGainReport().hasValidMeasurement)
            monitorStage.selectTab(7);
        refreshHeaderState();
    };
    addAndMakeVisible(autoGainBtn);
    autoGainAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        p.getAPVTS(), voxcraft::params::ids::autoGain, autoGainBtn);

    undoBtn.onClick = [this]
    {
        juce::String d;
        audioProcessor.undoLastChange(d);
        refreshHeaderState();
    };
    addAndMakeVisible(undoBtn);

    redoBtn.onClick = [this]
    {
        juce::String d;
        audioProcessor.redoLastChange(d);
        refreshHeaderState();
    };
    addAndMakeVisible(redoBtn);

    abBtn.setButtonText("A");
    abBtn.onClick = [this]
    {
        audioProcessor.toggleAB();
        refreshHeaderState();
    };
    addAndMakeVisible(abBtn);

    copyAbBtn.setButtonText("A>B");
    copyAbBtn.onClick = [this]
    {
        audioProcessor.copyActiveToOtherSlot();
        refreshHeaderState();
    };
    addAndMakeVisible(copyAbBtn);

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

    // Dragging any macro knob up auto-enables its parent module if turned off
    macroTune.slider.onValueChange = [this]
    {
        if (macroTune.slider.isMouseButtonDown() && macroTune.slider.getValue() > 1.5)
            enableModuleIfOff(audioProcessor.getAPVTS(), voxcraft::params::ids::tuneOn);
    };
    macroClarity.slider.onValueChange = [this]
    {
        if (macroClarity.slider.isMouseButtonDown() && macroClarity.slider.getValue() > 1.5)
            enableModuleIfOff(audioProcessor.getAPVTS(), voxcraft::params::ids::toneOn);
    };
    macroComp.slider.onValueChange = [this]
    {
        if (macroComp.slider.isMouseButtonDown() && macroComp.slider.getValue() > 1.5)
            enableModuleIfOff(audioProcessor.getAPVTS(), voxcraft::params::ids::dynamicsOn);
    };
    macroReverb.slider.onValueChange = [this]
    {
        if (macroReverb.slider.isMouseButtonDown() && macroReverb.slider.getValue() > 1.5)
            enableModuleIfOff(audioProcessor.getAPVTS(), voxcraft::params::ids::spaceOn);
    };
    macroDelay.slider.onValueChange = [this]
    {
        if (macroDelay.slider.isMouseButtonDown() && macroDelay.slider.getValue() > 1.5)
        {
            enableModuleIfOff(audioProcessor.getAPVTS(), voxcraft::params::ids::spaceOn);
            enableModuleIfOff(audioProcessor.getAPVTS(), voxcraft::params::ids::delayOn);
        }
    };

    bypassBtn.setClickingTogglesState(true);
    addAndMakeVisible(bypassBtn);
    bypassAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        p.getAPVTS(), voxcraft::params::ids::masterBypass, bypassBtn);

    addChildComponent(presetBrowser);
    addChildComponent(settingsOverlay);

    setResizable(true, true);
    setResizeLimits(1000, 640, 1800, 1120);
    const auto sz = cfg.getPreferredWindowSize();
    setSize(sz.first, sz.second);

    applyThemeIndex(cfg.themeIndex);
    applyLanguageIndex(cfg.uiLanguage);
    refreshHeaderState();
    updateTimerRate();
}

VoxCraftAudioProcessorEditor::~VoxCraftAudioProcessorEditor()
{
    stopTimer();
    talkRecognizer.cancel();
    setLookAndFeel(nullptr);
}

void VoxCraftAudioProcessorEditor::enableModuleIfOff(juce::AudioProcessorValueTreeState& apvts, const char* paramId)
{
    if (auto* p = apvts.getParameter(paramId))
    {
        if (p->getValue() < 0.5f)
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost(1.0f);
            p->endChangeGesture();
        }
    }
}

void VoxCraftAudioProcessorEditor::syncTooltipsFromSettings()
{
    const bool wantTips = audioProcessor.getPluginSettings().get().showTooltips;
    if (wantTips && tooltipWindow == nullptr)
        tooltipWindow = std::make_unique<juce::TooltipWindow>(this, 450);
    else if (! wantTips)
        tooltipWindow.reset();
}

void VoxCraftAudioProcessorEditor::updateTimerRate()
{
    const int animQ = audioProcessor.getPluginSettings().get().animationQuality;
    const int targetHz = (animQ == 0) ? 60 : ((animQ == 1) ? 20 : 5);
    if (targetHz != currentTimerHz || ! isTimerRunning())
    {
        currentTimerHz = targetHz;
        startTimerHz(currentTimerHz);
    }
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
    mascotCapsule.syncThemeColours();
    presetBrowser.syncThemeColours();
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

void VoxCraftAudioProcessorEditor::applyLanguageIndex(int langIdx)
{
    voxcraft::i18n::setActiveLanguage(langIdx);
    refreshLocalizedStrings();
    monitorStage.refreshLocalizedStrings();
    mascotCapsule.refreshLocalizedStrings();
    presetBrowser.refreshLocalizedStrings();
    settingsOverlay.refreshLocalizedStrings();
    refreshHeaderState();
    repaint();
}

void VoxCraftAudioProcessorEditor::refreshLocalizedStrings()
{
    using namespace voxcraft::i18n;
    guideBtn.setTooltip(tr(StrId::guideTooltip));
    favPresetBtn.setTooltip(tr(StrId::favTooltip));
    savePresetBtn.setTooltip(tr(StrId::savePresetTooltip));
    saveNameEdit.setTextToShowWhenEmpty(tr(StrId::presetSavePlaceholder), currentTheme().textDim);
    saveConfirmBtn.setButtonText(tr(StrId::confirmOk));
    saveCancelBtn.setButtonText(tr(StrId::cancelShort));
    analyzeVoiceBtn.setTooltip(tr(StrId::analyzeVoiceTooltip));
    autoGainBtn.setTooltip(tr(StrId::autoGainTooltip));
    undoBtn.setButtonText(tr(StrId::undoBtn));
    redoBtn.setButtonText(tr(StrId::redoBtn));
    abBtn.setTooltip(tr(StrId::abTooltip));
    copyAbBtn.setTooltip(tr(StrId::copyAbTooltip));
    settingsBtn.setButtonText(tr(StrId::settingsBtn));
    bypassBtn.setTooltip(tr(StrId::bypassTooltip));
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
        monitorStage.getHomeAiView().setTalkStatusMessage(voxcraft::i18n::tr(voxcraft::i18n::StrId::talkListenMsg));
        return;
    }

    monitorStage.getHomeAiView().setTalkStatusMessage(voxcraft::i18n::tr(voxcraft::i18n::StrId::talkTranscribeMsg));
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
                        "[" + res.engineLabel + "] \"" + res.transcript + "\"", res.transcript);
                }
            }
            else
            {
                safeThis->monitorStage.selectTab(0);
                const juce::String err = res.errorMessage.isNotEmpty()
                    ? res.errorMessage
                    : voxcraft::i18n::tr(voxcraft::i18n::StrId::talkEmptyErr);
                safeThis->monitorStage.getHomeAiView().setTalkStatusMessage("TALK: " + err);
            }
        });
}

void VoxCraftAudioProcessorEditor::showSavePresetBar(bool show)
{
    showingSaveBar = show;
    guideBtn.setVisible(! show);
    prevPresetBtn.setVisible(! show);
    presetMenuBtn.setVisible(! show);
    favPresetBtn.setVisible(! show);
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
        if (isShowing())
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
    mascotCapsule.triggerCelebrationBurst();
    refreshHeaderState();
}

void VoxCraftAudioProcessorEditor::refreshHeaderState()
{
    const auto th = currentTheme();
    const bool isTempAI = audioProcessor.isTemporaryAIPreset();
    const juce::String name = audioProcessor.getCurrentPresetName();
    const bool isFav = (! isTempAI) && audioProcessor.getPresetManager().isFavorite(name);

    if (isTempAI)
    {
        presetMenuBtn.setButtonText(voxcraft::u8("\xe2\x97\x8f ") + name + " *");
        presetMenuBtn.setColour(juce::TextButton::buttonColourId, th.amberWarn.withAlpha(0.28f));
        presetMenuBtn.setColour(juce::TextButton::textColourOffId, th.amberWarn.brighter(0.25f));
    }
    else
    {
        presetMenuBtn.setButtonText(name + "  v");
        presetMenuBtn.setColour(juce::TextButton::buttonColourId, th.bgInput);
        presetMenuBtn.setColour(juce::TextButton::textColourOffId, th.textMain);
    }

    favPresetBtn.setButtonText(voxcraft::u8(isFav ? "\xe2\x98\x85" : "\xe2\x98\x86"));
    favPresetBtn.setEnabled(! isTempAI);
    favPresetBtn.setColour(juce::TextButton::buttonColourId, isFav ? th.amberWarn.withAlpha(0.26f) : th.hwBtnBg);
    favPresetBtn.setColour(juce::TextButton::textColourOffId, isFav ? th.amberWarn.brighter(0.2f) : th.hwTextMuted);

    for (auto* b : { &guideBtn, &prevPresetBtn, &nextPresetBtn, &savePresetBtn, &undoBtn, &redoBtn, &abBtn, &copyAbBtn, &settingsBtn })
    {
        b->setColour(juce::TextButton::buttonColourId, th.hwBtnBg);
        b->setColour(juce::TextButton::textColourOffId, th.hwTextMain);
    }

    const int modeIdx = static_cast<int>(std::round(audioProcessor.getAPVTS().getRawParameterValue(voxcraft::params::ids::tuneMode)->load()));
    const float latMs = audioProcessor.getCurrentLatencyMs();
    engineModeBtn.setButtonText((modeIdx == 0 ? "LIVE ~" : "STUDIO ") + juce::String(latMs, 0) + "ms");
    engineModeBtn.setTooltip(voxcraft::i18n::tr(modeIdx == 0 ? voxcraft::i18n::StrId::modeLiveTooltip : voxcraft::i18n::StrId::modeStudioTooltip));
    engineModeBtn.setColour(juce::TextButton::buttonColourId,
                            modeIdx == 0 ? th.amberWarn.withAlpha(0.32f) : th.accentAI.withAlpha(0.26f));
    engineModeBtn.setColour(juce::TextButton::textColourOffId, th.hwTextMain);

    const auto vProf = audioProcessor.getVocalAnalyzer().getProfile();
    if (vProf.scanState == voxcraft::ai::ScanState::Scanning)
    {
        analyzeVoiceBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::dnaFinishBtn) + " " + juce::String(vProf.analyzedSeconds, 1) + "s");
        analyzeVoiceBtn.setColour(juce::TextButton::buttonColourId, th.amberWarn.withAlpha(0.35f));
    }
    else if (vProf.hasSignal)
    {
        analyzeVoiceBtn.setButtonText("DNA OK");
        analyzeVoiceBtn.setColour(juce::TextButton::buttonColourId, th.accentTune.withAlpha(0.28f));
    }
    else
    {
        analyzeVoiceBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::analyzeVoiceBtn));
        analyzeVoiceBtn.setColour(juce::TextButton::buttonColourId, th.hwBtnBg);
    }
    analyzeVoiceBtn.setColour(juce::TextButton::textColourOffId, th.hwTextMain);

    const auto agRep = audioProcessor.getVocalChain().getAutoGainReport();
    const bool agOn  = autoGainBtn.getToggleState();
    if (agRep.state == voxcraft::dsp::AutoGainScanState::Measuring)
    {
        autoGainBtn.setButtonText(juce::String(agRep.measuredSec, 1) + "s...");
        autoGainBtn.setColour(juce::TextButton::buttonColourId, th.amberWarn.withAlpha(0.34f));
    }
    else if (agOn && agRep.hasValidMeasurement)
    {
        autoGainBtn.setButtonText("AG " + juce::String(agRep.appliedOutTrimDb >= 0 ? "+" : "") + juce::String(agRep.appliedOutTrimDb, 1) + "dB");
        autoGainBtn.setColour(juce::TextButton::buttonOnColourId, th.accentAI.withAlpha(0.45f));
    }
    else
    {
        autoGainBtn.setButtonText(agRep.hasValidMeasurement ? "AG OFF" : voxcraft::i18n::tr(voxcraft::i18n::StrId::autoGainBtn));
        autoGainBtn.setColour(juce::TextButton::buttonColourId, th.hwBtnBg);
    }
    autoGainBtn.setColour(juce::TextButton::textColourOffId, th.hwTextMain);
    autoGainBtn.setColour(juce::TextButton::textColourOnId, th.hwTextMain);

    const bool isBypassed = bypassBtn.getToggleState();
    bypassBtn.setButtonText(isBypassed ? "BYPASSED" : voxcraft::i18n::tr(voxcraft::i18n::StrId::bypassBtn));
    bypassBtn.setColour(juce::TextButton::buttonColourId, th.hwBtnBg);
    bypassBtn.setColour(juce::TextButton::buttonOnColourId, th.danger.withAlpha(0.38f));
    bypassBtn.setColour(juce::TextButton::textColourOffId, th.hwTextMain);
    bypassBtn.setColour(juce::TextButton::textColourOnId, th.hwTextMain);

    const bool isB = audioProcessor.isSlotBActive();
    abBtn.setButtonText(isB ? "B" : "A");
    copyAbBtn.setButtonText(isB ? "B>A" : "A>B");
    undoBtn.setEnabled(audioProcessor.getPresetManager().canUndo());
    redoBtn.setEnabled(audioProcessor.getPresetManager().canRedo());
}

void VoxCraftAudioProcessorEditor::mouseDown(const juce::MouseEvent& e)
{
    if (metersBounds.contains(e.getPosition()))
    {
        inClipped = false;
        outClipped = false;
        repaint(metersBounds);
    }
}

void VoxCraftAudioProcessorEditor::timerCallback()
{
    const auto& chain = audioProcessor.getVocalChain();
    inPeakL  = std::max(chain.getInputPeakL(),  inPeakL  * 0.80f);
    inPeakR  = std::max(chain.getInputPeakR(),  inPeakR  * 0.80f);
    outPeakL = std::max(chain.getOutputPeakL(), outPeakL * 0.80f);
    outPeakR = std::max(chain.getOutputPeakR(), outPeakR * 0.80f);

    if (std::max(inPeakL, inPeakR) > 0.97f)   inClipped  = true;
    if (std::max(outPeakL, outPeakR) > 0.97f) outClipped = true;

    const auto cfg = audioProcessor.getPluginSettings().get();
    const float dt = 1.0f / static_cast<float>(std::max(1, currentTimerHz));
    animPhase += (cfg.animationQuality == 0) ? 0.06f : 0.14f;
    if (animPhase > 62.83185f) animPhase -= 62.83185f;
    if (presetSplashTimer > 0.0f)
        presetSplashTimer = std::max(0.0f, presetSplashTimer - dt);

    const auto prof = audioProcessor.getVocalAnalyzer().getProfile();
    const bool isListening = talkRecognizer.isListening();
    const bool isBusySpeech = talkRecognizer.isTranscribing();
    const bool isBusyAI = audioProcessor.getAIClient().isBusy();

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

    juce::ColourGradient chassisG(th.chassisTop, 0.0f, 0.0f, th.chassisBot, 0.0f, b.getBottom(), false);
    g.setGradientFill(chassisG);
    g.fillRect(b);

    g.setColour(th.chassisBevelDark.withAlpha(0.35f));
    g.drawHorizontalLine(55, 10.0f, b.getRight() - 10.0f);
    g.setColour(juce::Colours::white.withAlpha(0.32f));
    g.drawHorizontalLine(56, 10.0f, b.getRight() - 10.0f);

    if (! monitorBezelBounds.isEmpty())
        drawScreenBezel(g, monitorBezelBounds.toFloat(), monitorStage.getBounds().toFloat());

    if (! leftHandleBounds.isEmpty())  drawGrabHandle(g, leftHandleBounds.toFloat());
    if (! rightHandleBounds.isEmpty()) drawGrabHandle(g, rightHandleBounds.toFloat());

    // Bypass Status Jewel LED centered above hardware BYPASS switch
    {
        auto bRect = bypassBtn.getBounds().toFloat();
        const float ledCx = bRect.getCentreX();
        const float ledCy = bRect.getY() - 10.0f;
        const bool isBp = bypassBtn.getToggleState();
        const auto ledCol = isBp ? th.danger : th.accentAI;
        g.setColour(ledCol.withAlpha(0.42f));
        g.fillEllipse(ledCx - 7.5f, ledCy - 7.5f, 15.0f, 15.0f);
        g.setColour(th.chassisBevelDark);
        g.fillRoundedRectangle(ledCx - 6.0f, ledCy - 5.0f, 12.0f, 10.0f, 4.5f);
        g.setColour(ledCol);
        g.fillRoundedRectangle(ledCx - 4.2f, ledCy - 3.2f, 8.4f, 6.4f, 3.2f);
    }

    // Compact Dual Stereo Peak Meters (IN & OUT) with latched clickable clip LEDs
    if (! metersBounds.isEmpty())
    {
        auto mb = metersBounds.toFloat();
        auto inArea  = mb.removeFromLeft(mb.getWidth() * 0.45f);
        auto outArea = mb.removeFromRight(mb.getWidth() * 0.82f);

        auto drawStereoPair = [&](juce::Rectangle<float> area, float pL, float pR, bool latchedClip, const char* lbl)
        {
            g.setColour(th.hwTextMain);
            g.setFont(makeFont(8.0f, true));
            g.drawText(lbl, area.removeFromBottom(10.0f), juce::Justification::centred);

            auto clipBox = area.removeFromTop(5.0f);
            g.setColour(latchedClip ? th.danger : th.bgInput);
            g.fillRoundedRectangle(clipBox.reduced(1.0f, 0.5f), 2.5f);
            area.removeFromTop(1.5f);

            auto barL = area.removeFromLeft(area.getWidth() * 0.45f);
            auto barR = area.removeFromRight(area.getWidth() * 0.82f);

            for (auto pair : { std::pair(barL, pL), std::pair(barR, pR) })
            {
                const auto r = pair.first;
                const float pk = pair.second;
                g.setColour(th.bgInput);
                g.fillRoundedRectangle(r, 2.5f);

                const float db = 20.0f * std::log10(std::max(1e-4f, pk));
                const float norm = std::clamp((db + 54.0f) / 54.0f, 0.0f, 1.0f);
                if (norm > 0.01f)
                {
                    const float h = r.getHeight() * norm;
                    juce::ColourGradient mg(th.accentAI, r.getX(), r.getBottom(),
                                            th.danger, r.getX(), r.getY(), false);
                    mg.addColour(0.68, th.accentTone);
                    g.setGradientFill(mg);
                    g.fillRoundedRectangle(r.getX(), r.getBottom() - h, r.getWidth(), h, 2.5f);
                }
            }
        };

        drawStereoPair(inArea,  inPeakL,  inPeakR,  inClipped,  "IN");
        drawStereoPair(outArea, outPeakL, outPeakR, outClipped, "OUT");
    }
}

void VoxCraftAudioProcessorEditor::paintOverChildren(juce::Graphics& g)
{
    const auto th = currentTheme();
    if (bypassBtn.getToggleState())
    {
        auto rackArea = monitorStage.getBounds().toFloat();
        g.setColour(th.bgDeep.withAlpha(0.45f));
        g.fillRoundedRectangle(rackArea, 14.0f);

        auto pill = rackArea.withSizeKeepingCentre(310.0f, 36.0f);
        g.setColour(th.bgPanel.withAlpha(0.95f));
        g.fillRoundedRectangle(pill, 18.0f);
        g.setColour(th.danger.withAlpha(0.88f));
        g.drawRoundedRectangle(pill, 18.0f, 1.6f);
        g.setColour(th.danger.brighter(0.35f));
        g.setFont(makeFont(12.0f, true));
        g.drawText("MASTER BYPASS", pill, juce::Justification::centred);
    }

    if (showingGuideModal)
    {
        using namespace voxcraft::i18n;
        auto card = getLocalBounds().toFloat().withSizeKeepingCentre(580.0f, 290.0f);
        g.setColour(juce::Colours::black.withAlpha(0.64f));
        g.fillAll();
        drawGlassCard(g, card, 16.0f, th.accentAI, true);

        auto in = card.reduced(22.0f, 16.0f);
        g.setColour(th.accentAI);
        g.setFont(makeFont(15.0f, true));
        g.drawText(tr(StrId::guideTitle), in.removeFromTop(26.0f), juce::Justification::left);
        in.removeFromTop(6.0f);

        g.setColour(th.textMain);
        g.setFont(makeFont(11.8f));
        const juce::String guideText = tr(StrId::guideStep1) + "\n\n"
                                     + tr(StrId::guideStep2) + "\n\n"
                                     + tr(StrId::guideStep3) + "\n\n"
                                     + tr(StrId::guideStep4) + "\n\n"
                                     + tr(StrId::guideStep5) + "\n\n("
                                     + tr(StrId::guideClose) + ")";
        g.drawFittedText(guideText, in.toNearestInt(), juce::Justification::topLeft, 16);
    }
}

void VoxCraftAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds();

    // 1. Top Hardware Header (56px)
    auto header = bounds.removeFromTop(56).reduced(12, 6);
    guideBtn.setBounds(header.removeFromLeft(28).withSizeKeepingCentre(26, 26));
    header.removeFromLeft(5);

    if (showingSaveBar)
    {
        auto saveW = header.removeFromLeft(268);
        saveCancelBtn.setBounds(saveW.removeFromRight(26).withSizeKeepingCentre(24, 26));
        saveW.removeFromRight(3);
        saveConfirmBtn.setBounds(saveW.removeFromRight(38).withSizeKeepingCentre(36, 26));
        saveW.removeFromRight(4);
        saveNameEdit.setBounds(saveW.withSizeKeepingCentre(saveW.getWidth(), 26));
    }
    else
    {
        prevPresetBtn.setBounds(header.removeFromLeft(24).withSizeKeepingCentre(22, 26));
        header.removeFromLeft(3);
        const int pBtnW = std::clamp(static_cast<int>(getWidth() * 0.14f), 128, 195);
        presetMenuBtn.setBounds(header.removeFromLeft(pBtnW).withSizeKeepingCentre(pBtnW, 26));
        header.removeFromLeft(3);
        favPresetBtn.setBounds(header.removeFromLeft(26).withSizeKeepingCentre(24, 26));
        header.removeFromLeft(3);
        nextPresetBtn.setBounds(header.removeFromLeft(24).withSizeKeepingCentre(22, 26));
        header.removeFromLeft(3);
        savePresetBtn.setBounds(header.removeFromLeft(26).withSizeKeepingCentre(24, 26));
    }
    header.removeFromLeft(7);

    // Right side of header: Stereo LED Meters + 4 mini global knobs + Config + A/B + A>B
    metersBounds = header.removeFromRight(48).reduced(0, 2);
    header.removeFromRight(4);
    outKnob.setBounds(header.removeFromRight(46));
    mixKnob.setBounds(header.removeFromRight(46));
    panKnob.setBounds(header.removeFromRight(48));
    inKnob.setBounds(header.removeFromRight(46));
    header.removeFromRight(6);

    settingsBtn.setBounds(header.removeFromRight(58).withSizeKeepingCentre(56, 26));
    header.removeFromRight(4);
    copyAbBtn.setBounds(header.removeFromRight(38).withSizeKeepingCentre(36, 26));
    header.removeFromRight(3);
    abBtn.setBounds(header.removeFromRight(28).withSizeKeepingCentre(26, 26));
    header.removeFromRight(3);
    redoBtn.setBounds(header.removeFromRight(44).withSizeKeepingCentre(42, 26));
    header.removeFromRight(3);
    undoBtn.setBounds(header.removeFromRight(44).withSizeKeepingCentre(42, 26));
    header.removeFromRight(7);

    const int remW = std::max(165, header.getWidth());
    const int btnW3 = (remW - 8) / 3;
    engineModeBtn.setBounds(header.removeFromLeft(btnW3).withSizeKeepingCentre(btnW3, 26));
    header.removeFromLeft(4);
    analyzeVoiceBtn.setBounds(header.removeFromLeft(btnW3).withSizeKeepingCentre(btnW3, 26));
    header.removeFromLeft(4);
    autoGainBtn.setBounds(header.removeFromLeft(btnW3).withSizeKeepingCentre(btnW3, 26));

    // 2. Bottom Tactile Macro Console (120px to leave room for OLED value pills beneath hardware knobs)
    auto botConsole = bounds.removeFromBottom(120).reduced(10, 6);
    leftHandleBounds  = botConsole.removeFromLeft(30);
    rightHandleBounds = botConsole.removeFromRight(30);
    botConsole.removeFromLeft(12);
    botConsole.removeFromRight(12);

    talkButton.setBounds(botConsole.removeFromLeft(88).withSizeKeepingCentre(84, 98));
    botConsole.removeFromLeft(14);

    auto bpArea = botConsole.removeFromRight(108);
    bypassBtn.setBounds(bpArea.withSizeKeepingCentre(98, 42).translated(0, 6));
    botConsole.removeFromRight(14);

    const int macroTotalW = std::min(700, botConsole.getWidth());
    auto macroRow = botConsole.withSizeKeepingCentre(macroTotalW, botConsole.getHeight());
    const int mkW = (macroRow.getWidth() - 24) / 5;
    macroTune.setBounds(macroRow.getX(), macroRow.getY(), mkW, macroRow.getHeight());
    macroClarity.setBounds(macroRow.getX() + (mkW + 6), macroRow.getY(), mkW, macroRow.getHeight());
    macroComp.setBounds(macroRow.getX() + 2 * (mkW + 6), macroRow.getY(), mkW, macroRow.getHeight());
    macroReverb.setBounds(macroRow.getX() + 3 * (mkW + 6), macroRow.getY(), mkW, macroRow.getHeight());
    macroDelay.setBounds(macroRow.getX() + 4 * (mkW + 6), macroRow.getY(), mkW, macroRow.getHeight());

    // 3. Center Hero Stage (Monitor Bezel + 3D Capsule)
    auto stage = bounds.reduced(16, 4);
    const int capW = std::clamp(static_cast<int>(stage.getWidth() * 0.235f), 205, 290);
    mascotCapsule.setBounds(stage.removeFromRight(capW));
    stage.removeFromRight(14);

    monitorBezelBounds = stage;
    monitorStage.setBounds(monitorBezelBounds.reduced(14, 14));

    presetBrowser.setBounds(getLocalBounds());
    settingsOverlay.setBounds(getLocalBounds());
}
