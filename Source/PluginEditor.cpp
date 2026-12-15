#include "PluginEditor.h"
#include <algorithm>
#include <array>
#include <cmath>

VoxCraftAudioProcessorEditor::VoxCraftAudioProcessorEditor(VoxCraftAudioProcessor& p)
    : AudioProcessorEditor(&p),
      audioProcessor(p),
      inKnob(p.getAPVTS(),  voxcraft::params::ids::inputGain,  "IN",  voxcraft::ui::currentTheme().accentTune,  " dB", true),
      panKnob(p.getAPVTS(), voxcraft::params::ids::globalPan,  "PAN", voxcraft::ui::currentTheme().accentFx,    "%",   true,
              [](double v)
              {
                  const int iv = static_cast<int>(std::round(v));
                  if (std::abs(iv) <= 1) return juce::String("C");
                  return (iv < 0 ? juce::String(-iv) + "L" : juce::String(iv) + "R");
              }),
      mixKnob(p.getAPVTS(), voxcraft::params::ids::globalMix,  "MIX", voxcraft::ui::currentTheme().accentClean, "%"),
      outKnob(p.getAPVTS(), voxcraft::params::ids::outputGain, "OUT", voxcraft::ui::currentTheme().accentTone,  " dB", true),
      monitorStage(
          p,
          [this]
          {
              juce::String d;
              if (audioProcessor.undoLastChange(d))
              {
                  refreshHeaderState();
                  mascotCapsule.triggerMagicCast(0.6f);
              }
          },
          [this](const juce::String& tempName)
          {
              refreshHeaderState();
              presetSplashTimer = 1.6f;
              mascotCapsule.triggerCelebrationBurst();
              spawnMagicBoltToComponent(monitorStage, true);
              spawnMagicBoltToComponent(presetMenuBtn, true);
              juce::ignoreUnused(tempName);
          },
          [this]
          {
              settingsOverlay.openOnTab(0);
          }),
      talkButton([this] { handleTalkClicked(); }),
      // Tab 0 / 7 / 8 Macros
      macroTune(p.getAPVTS(),    voxcraft::params::ids::tuneRetuneSpeed, "TUNE SPEED",  voxcraft::ui::currentTheme().accentTune,  "%", false, {}, true),
      macroClarity(p.getAPVTS(), voxcraft::params::ids::eqAir,           "AIR / CLAR",  voxcraft::ui::currentTheme().accentTone,  "%", false, {}, true),
      macroComp(p.getAPVTS(),    voxcraft::params::ids::compAmount,      "COMP PUNCH",  voxcraft::ui::currentTheme().accentDyn,   "%", false, {}, true),
      macroReverb(p.getAPVTS(),  voxcraft::params::ids::reverbMix,       "REVERB",      voxcraft::ui::currentTheme().accentSpace, "%", false, {}, true),
      macroDelay(p.getAPVTS(),   voxcraft::params::ids::delayMix,        "DELAY",       voxcraft::ui::currentTheme().accentFx,    "%", false, {}, true),
      // Tab 1 Tune Console
      tuneSpeedHw(p.getAPVTS(),      voxcraft::params::ids::tuneRetuneSpeed, "RETUNE SPEED", voxcraft::ui::currentTheme().accentTune, "%", false, {}, true),
      tuneDetuneFader(p.getAPVTS(),  voxcraft::params::ids::tuneDetune,      "DETUNE",       voxcraft::ui::currentTheme().accentTune, " ct", true),
      tuneFormantFader(p.getAPVTS(), voxcraft::params::ids::tuneFormant,     "FORMANT",      voxcraft::ui::currentTheme().accentAI,   " st", true),
      tuneBendMixFader(p.getAPVTS(), voxcraft::params::ids::tuneBendMix,     "BEND",         voxcraft::ui::currentTheme().accentFx,   "%"),
      tuneMixFader(p.getAPVTS(),     voxcraft::params::ids::tuneAmount,      "MIX",          voxcraft::ui::currentTheme().accentClean,"%"),
      // Tab 2 Cleanup Console
      cleanDeessHw(p.getAPVTS(),   voxcraft::params::ids::deesserAmount, "DE-ESSER",    voxcraft::ui::currentTheme().accentClean, "%",   false, {}, true),
      cleanFocusHw(p.getAPVTS(),   voxcraft::params::ids::deesserFocus,  "FOCUS",       voxcraft::ui::currentTheme().accentFx,    " Hz", false, {}, true),
      cleanGateThrHw(p.getAPVTS(), voxcraft::params::ids::gateThreshold, "GATE THRESH", voxcraft::ui::currentTheme().accentTune,  " dB", false, {}, true),
      cleanGateAmtHw(p.getAPVTS(), voxcraft::params::ids::gateAmount,    "GATE DEPTH",  voxcraft::ui::currentTheme().accentTune,  "%",   false, {}, true),
      // Tab 3 Tone Console
      toneLowCutHw(p.getAPVTS(), voxcraft::params::ids::eqLowCut,   "LOW CUT",  voxcraft::ui::currentTheme().accentTone, " Hz", false, {}, true),
      toneLowHw(p.getAPVTS(),    voxcraft::params::ids::eqLowGain,  "LOW EQ",   voxcraft::ui::currentTheme().accentTone, " dB", true,  {}, true),
      toneMidHw(p.getAPVTS(),    voxcraft::params::ids::eqMidGain,  "MID EQ",   voxcraft::ui::currentTheme().accentTone, " dB", true,  {}, true),
      toneHighHw(p.getAPVTS(),   voxcraft::params::ids::eqHighGain, "HIGH EQ",  voxcraft::ui::currentTheme().accentTone, " dB", true,  {}, true),
      toneAirHw(p.getAPVTS(),    voxcraft::params::ids::eqAir,      "DYN AIR",  voxcraft::ui::currentTheme().accentAI,   "%",   false, {}, true),
      // Tab 4 Dynamics Console
      dynCompHw(p.getAPVTS(),    voxcraft::params::ids::compAmount,    "COMPRESSOR",  voxcraft::ui::currentTheme().accentDyn,  "%", false, {}, true),
      dynGlueHw(p.getAPVTS(),    voxcraft::params::ids::glueAmount,    "MAGIC GLUE",  voxcraft::ui::currentTheme().accentDyn,  "%", false, {}, true),
      dynTapeHw(p.getAPVTS(),    voxcraft::params::ids::tapeAmount,    "ANALOG TAPE", voxcraft::ui::currentTheme().accentTone, "%", false, {}, true),
      dynExciterHw(p.getAPVTS(), voxcraft::params::ids::exciterAmount, "EXCITER",     voxcraft::ui::currentTheme().accentTone, "%", false, {}, true),
      // Tab 5 Space Console
      spaceRevHw(p.getAPVTS(),        voxcraft::params::ids::reverbMix,  "REVERB",    voxcraft::ui::currentTheme().accentSpace, "%",   false, {}, true),
      spaceRevTimeHw(p.getAPVTS(),    voxcraft::params::ids::reverbTime, "REV TIME",  voxcraft::ui::currentTheme().accentSpace, " s", false, {}, true),
      spaceDelHw(p.getAPVTS(),        voxcraft::params::ids::delayMix,   "DELAY",     voxcraft::ui::currentTheme().accentFx,    "%",   false, {}, true),
      spaceRevDuckFader(p.getAPVTS(), voxcraft::params::ids::spaceDuck,  "REV DUCK",  voxcraft::ui::currentTheme().accentSpace, "%"),
      spaceDelDuckFader(p.getAPVTS(), voxcraft::params::ids::delayDuck,  "DEL DUCK",  voxcraft::ui::currentTheme().accentFx,    "%"),
      // Tab 6 FX Console
      fx1AmtHw(p.getAPVTS(), voxcraft::params::ids::fx1Amount, "FX 1 DEPTH", voxcraft::ui::currentTheme().accentTune, "%", false, {}, true),
      fx2AmtHw(p.getAPVTS(), voxcraft::params::ids::fx2Amount, "FX 2 DEPTH", voxcraft::ui::currentTheme().accentFx,   "%", false, {}, true),
      presetBrowser(
          p,
          [this](const juce::String& chosenName)
          {
              monitorStage.triggerPresetSplash(chosenName);
              mascotCapsule.triggerCelebrationBurst();
              presetSplashTimer = 1.6f;
              refreshHeaderState();
              spawnMagicBoltToComponent(monitorStage, true);
              spawnMagicBoltToComponent(presetMenuBtn, true);
          },
          [this] { refreshHeaderState(); }),
      settingsOverlay(
          p,
          [this]
          {
              const auto s = audioProcessor.getPluginSettings().get();
              voxcraft::ui::setActiveTheme(s.themeIndex);
              voxcraft::i18n::setActiveLanguage(s.uiLanguage);
              mascotCapsule.setAnimationQuality(s.animationQuality);
              syncTooltipsFromSettings();
              applyThemeIndex(s.themeIndex);
              refreshLocalizedStrings();
              updateTimerRate();
              applyWindowSizeFromSettings();
          })
{
    setLookAndFeel(&lookAndFeel);

    const auto& initSet = audioProcessor.getPluginSettings().get();
    voxcraft::ui::setActiveTheme(initSet.themeIndex);
    voxcraft::i18n::setActiveLanguage(initSet.uiLanguage);
    mascotCapsule.setAnimationQuality(initSet.animationQuality);

    auto& apvts = audioProcessor.getAPVTS();

    // ---- Top Bezel Controls ----
    guideBtn.setButtonText("?");
    guideBtn.setClickingTogglesState(true);
    guideBtn.onClick = [this]
    {
        showingGuideModal = guideBtn.getToggleState();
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
        const auto cur = audioProcessor.getCurrentPresetName();
        if (! audioProcessor.isTemporaryAIPreset() && cur.isNotEmpty())
        {
            audioProcessor.getPresetManager().toggleFavorite(cur);
            presetBrowser.refreshCatalog();
            refreshHeaderState();
        }
    };
    addAndMakeVisible(favPresetBtn);

    nextPresetBtn.setButtonText(">");
    nextPresetBtn.onClick = [this] { stepFactoryPreset(+1); };
    addAndMakeVisible(nextPresetBtn);

    savePresetBtn.setButtonText("+");
    savePresetBtn.onClick = [this] { showSavePresetBar(! showingSaveBar); };
    addAndMakeVisible(savePresetBtn);

    undoBtn.onClick = [this]
    {
        juce::String d;
        if (audioProcessor.undoLastChange(d))
        {
            refreshHeaderState();
            mascotCapsule.triggerMagicCast(0.6f);
        }
    };
    addAndMakeVisible(undoBtn);

    redoBtn.onClick = [this]
    {
        juce::String d;
        if (audioProcessor.redoLastChange(d))
        {
            refreshHeaderState();
            mascotCapsule.triggerMagicCast(0.6f);
        }
    };
    addAndMakeVisible(redoBtn);

    // Inline Save Custom Preset overlay bar
    saveNameEdit.setMultiLine(false);
    saveNameEdit.setFont(voxcraft::ui::makeFont(12.0f));
    saveNameEdit.onReturnKey = [this]
    {
        const auto name = saveNameEdit.getText().trim();
        if (name.isNotEmpty() && audioProcessor.getPresetManager().saveUserPreset(name, audioProcessor.getAPVTS()))
        {
            audioProcessor.setCurrentPresetName(name);
            presetBrowser.refreshCatalog();
            refreshHeaderState();
        }
        showSavePresetBar(false);
    };
    addChildComponent(saveNameEdit);

    saveConfirmBtn.onClick = [this] { if (saveNameEdit.onReturnKey) saveNameEdit.onReturnKey(); };
    addChildComponent(saveConfirmBtn);

    saveCancelBtn.onClick = [this] { showSavePresetBar(false); };
    addChildComponent(saveCancelBtn);

    // Top Unclipped 3D Mini Knobs
    auto miniHook = [this](juce::Component& c) { spawnMagicBoltToComponent(c); };
    for (auto* mk : { &inKnob, &panKnob, &mixKnob, &outKnob })
    {
        mk->setOnInteract(miniHook);
        addAndMakeVisible(*mk);
    }

    // Center Hero Stage
    monitorStage.setOnTabChanged([this](int)
    {
        updateContextualConsoleVisibility();
        resized();
        repaint();
    });
    monitorStage.setOnControlInteract([this](juce::Component& c)
    {
        spawnMagicBoltToComponent(c);
    });
    monitorStage.setOnSettingsUpdated([this]
    {
        const auto s = audioProcessor.getPluginSettings().get();
        mascotCapsule.setAnimationQuality(s.animationQuality);
        applyThemeIndex(s.themeIndex);
        refreshLocalizedStrings();
        updateTimerRate();
    });
    addAndMakeVisible(monitorStage);
    addAndMakeVisible(mascotCapsule);

    // Bottom Left & Right Console Pods
    addAndMakeVisible(talkButton);

    bypassBtn.setClickingTogglesState(true);
    addAndMakeVisible(bypassBtn);
    bypassAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        apvts, voxcraft::params::ids::masterBypass, bypassBtn);

    // Macro knobs (auto-enable target module when dragged manually + magic bolts)
    auto wireMacro = [this](voxcraft::ui::LabeledKnob& k, const char* enablePid)
    {
        k.setOnInteract([this, enablePid](juce::Component& c)
        {
            if (enablePid != nullptr)
                enableModuleIfOff(audioProcessor.getAPVTS(), enablePid);
            spawnMagicBoltToComponent(c);
        });
        addChildComponent(k);
    };
    wireMacro(macroTune,    voxcraft::params::ids::tuneOn);
    wireMacro(macroClarity, voxcraft::params::ids::toneOn);
    wireMacro(macroComp,    voxcraft::params::ids::dynamicsOn);
    wireMacro(macroReverb,  voxcraft::params::ids::spaceOn);
    wireMacro(macroDelay,   voxcraft::params::ids::delayOn);

    // Tune Console Hardware controls
    tuneSpeedHw.setOnInteract([this](juce::Component& c)
    {
        enableModuleIfOff(audioProcessor.getAPVTS(), voxcraft::params::ids::tuneOn);
        spawnMagicBoltToComponent(c);
    });
    addChildComponent(tuneSpeedHw);

    auto wireTuneOctBtn = [this](juce::TextButton& btn, int octChoice, const char* txt)
    {
        btn.setButtonText(txt);
        btn.setClickingTogglesState(false);
        btn.onClick = [this, octChoice, &btn]
        {
            enableModuleIfOff(audioProcessor.getAPVTS(), voxcraft::params::ids::tuneOn);
            if (auto* param = audioProcessor.getAPVTS().getParameter(voxcraft::params::ids::tuneBendOctave))
                param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(octChoice)));
            refreshBendButtons();
            spawnMagicBoltToComponent(btn, true);
        };
        addChildComponent(btn);
    };
    wireTuneOctBtn(bendDownBtn, 0, "-1 OCT");
    wireTuneOctBtn(bendOffBtn,  1, "BEND OFF");
    wireTuneOctBtn(bendUpBtn,   2, "+1 OCT");

    auto wireVert = [this](voxcraft::ui::VerticalTactileFader& vf, const char* enablePid)
    {
        vf.setOnInteract([this, enablePid](juce::Component& c)
        {
            if (enablePid != nullptr)
                enableModuleIfOff(audioProcessor.getAPVTS(), enablePid);
            spawnMagicBoltToComponent(c);
        });
        addChildComponent(vf);
    };
    wireVert(tuneDetuneFader,  voxcraft::params::ids::tuneOn);
    wireVert(tuneFormantFader, voxcraft::params::ids::tuneOn);
    wireVert(tuneBendMixFader, voxcraft::params::ids::tuneOn);
    wireVert(tuneMixFader,     voxcraft::params::ids::tuneOn);

    // Cleanup Console Hardware knobs
    wireMacro(cleanDeessHw,   voxcraft::params::ids::cleanupOn);
    wireMacro(cleanFocusHw,   voxcraft::params::ids::cleanupOn);
    wireMacro(cleanGateThrHw, voxcraft::params::ids::cleanupOn);
    wireMacro(cleanGateAmtHw, voxcraft::params::ids::cleanupOn);

    // Tone Console Hardware knobs
    wireMacro(toneLowCutHw, voxcraft::params::ids::toneOn);
    wireMacro(toneLowHw,    voxcraft::params::ids::toneOn);
    wireMacro(toneMidHw,    voxcraft::params::ids::toneOn);
    wireMacro(toneHighHw,   voxcraft::params::ids::toneOn);
    wireMacro(toneAirHw,    voxcraft::params::ids::toneOn);

    // Dynamics Console Hardware knobs
    wireMacro(dynCompHw,    voxcraft::params::ids::dynamicsOn);
    wireMacro(dynGlueHw,    voxcraft::params::ids::dynamicsOn);
    wireMacro(dynTapeHw,    voxcraft::params::ids::dynamicsOn);
    wireMacro(dynExciterHw, voxcraft::params::ids::dynamicsOn);

    // Space Console Hardware knobs & faders
    wireMacro(spaceRevHw,     voxcraft::params::ids::spaceOn);
    wireMacro(spaceRevTimeHw, voxcraft::params::ids::spaceOn);
    wireMacro(spaceDelHw,     voxcraft::params::ids::delayOn);
    wireVert(spaceRevDuckFader, voxcraft::params::ids::spaceOn);
    wireVert(spaceDelDuckFader, voxcraft::params::ids::delayOn);

    // FX Console Hardware knobs & buttons
    wireMacro(fx1AmtHw, voxcraft::params::ids::fxOn);
    wireMacro(fx2AmtHw, voxcraft::params::ids::fxOn);
    fx1PostBtn.setClickingTogglesState(true);
    fx2PostBtn.setClickingTogglesState(true);
    fx1PostBtn.onClick = [this] { spawnMagicBoltToComponent(fx1PostBtn, true); };
    fx2PostBtn.onClick = [this] { spawnMagicBoltToComponent(fx2PostBtn, true); };
    addChildComponent(fx1PostBtn);
    addChildComponent(fx2PostBtn);
    fx1PostAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, voxcraft::params::ids::fx1PostSpace, fx1PostBtn);
    fx2PostAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, voxcraft::params::ids::fx2PostSpace, fx2PostBtn);

    // Modals always on top
    addChildComponent(presetBrowser);
    addChildComponent(settingsOverlay);

    setResizable(true, true);
    setResizeLimits(960, 620, 1680, 1080);

    const auto prefSize = initSet.getPreferredWindowSize();
    setSize(prefSize.first, prefSize.second);

    syncTooltipsFromSettings();
    applyThemeIndex(initSet.themeIndex);
    refreshLocalizedStrings();
    updateContextualConsoleVisibility();
    refreshHeaderState();
    updateTimerRate();
}

VoxCraftAudioProcessorEditor::~VoxCraftAudioProcessorEditor()
{
    stopTimer();
    talkRecognizer.cancel();
    setLookAndFeel(nullptr);
}

void VoxCraftAudioProcessorEditor::selectMonitorTab(int idx)
{
    monitorStage.selectTab(idx);
    updateContextualConsoleVisibility();
    resized();
    repaint();
}

void VoxCraftAudioProcessorEditor::enableModuleIfOff(juce::AudioProcessorValueTreeState& apvts, const char* paramId)
{
    if (auto* raw = apvts.getRawParameterValue(paramId))
    {
        if (raw->load() < 0.5f)
        {
            if (auto* param = apvts.getParameter(paramId))
                param->setValueNotifyingHost(1.0f);
        }
    }
}

void VoxCraftAudioProcessorEditor::spawnMagicBoltToComponent(juce::Component& target, bool forceBypassCooldown)
{
    if (! target.isShowing())
        return;

    const auto localCenter = getLocalPoint(&target, target.getLocalBounds().getCentre()).toFloat();
    spawnMagicBoltToPoint(localCenter, forceBypassCooldown);
}

void VoxCraftAudioProcessorEditor::spawnMagicBoltToPoint(juce::Point<float> destPoint, bool forceBypassCooldown)
{
    if (audioProcessor.getPluginSettings().get().animationQuality >= 2)
        return;

    const double nowMs = juce::Time::getMillisecondCounterHiRes();
    if (! forceBypassCooldown && (nowMs - lastBoltSpawnMs) < 62.0)
        return;
    lastBoltSpawnMs = nowMs;

    const auto th = voxcraft::ui::currentTheme();
    const juce::Point<float> origin = mascotCapsule.getMagicOriginInParent();
    const juce::Colour boltCol = ((++boltSeedCounter % 2u) == 0u) ? th.accentTune : th.accentAI;

    activeBolts.push_back({ origin, destPoint, 0.42f, 0.42f, boltSeedCounter, boltCol });
    if (activeBolts.size() > 8)
        activeBolts.erase(activeBolts.begin());

    mascotCapsule.triggerMagicCast(0.85f);
    repaint();
}

void VoxCraftAudioProcessorEditor::applyWindowSizeFromSettings()
{
    const auto sz = audioProcessor.getPluginSettings().get().getPreferredWindowSize();
    if (getWidth() != sz.first || getHeight() != sz.second)
        setSize(sz.first, sz.second);
}

void VoxCraftAudioProcessorEditor::syncTooltipsFromSettings()
{
    const bool enabled = audioProcessor.getPluginSettings().get().showTooltips;
    if (enabled && ! tooltipWindow)
        tooltipWindow = std::make_unique<juce::TooltipWindow>(this, 550);
    else if (! enabled)
        tooltipWindow.reset();
}

void VoxCraftAudioProcessorEditor::updateTimerRate()
{
    const int q = audioProcessor.getPluginSettings().get().animationQuality;
    const int desiredHz = (q == 0) ? 60 : ((q == 1) ? 20 : 8);
    if (desiredHz != currentTimerHz || ! isTimerRunning())
    {
        currentTimerHz = desiredHz;
        startTimerHz(currentTimerHz);
    }
}

void VoxCraftAudioProcessorEditor::applyThemeIndex(int idx)
{
    voxcraft::ui::setActiveTheme(std::clamp(idx, 0, 7));
    const auto th = voxcraft::ui::currentTheme();

    inKnob.setAccentColour(th.accentTune);
    panKnob.setAccentColour(th.accentFx);
    mixKnob.setAccentColour(th.accentClean);
    outKnob.setAccentColour(th.accentTone);

    macroTune.setAccentColour(th.accentTune);       macroTune.syncLabelTheme();
    macroClarity.setAccentColour(th.accentTone);    macroClarity.syncLabelTheme();
    macroComp.setAccentColour(th.accentDyn);        macroComp.syncLabelTheme();
    macroReverb.setAccentColour(th.accentSpace);    macroReverb.syncLabelTheme();
    macroDelay.setAccentColour(th.accentFx);        macroDelay.syncLabelTheme();

    tuneSpeedHw.setAccentColour(th.accentTune);     tuneSpeedHw.syncLabelTheme();
    tuneDetuneFader.setAccentColour(th.accentTune);
    tuneFormantFader.setAccentColour(th.accentAI);
    tuneBendMixFader.setAccentColour(th.accentFx);
    tuneMixFader.setAccentColour(th.accentClean);

    cleanDeessHw.setAccentColour(th.accentClean);   cleanDeessHw.syncLabelTheme();
    cleanFocusHw.setAccentColour(th.accentFx);      cleanFocusHw.syncLabelTheme();
    cleanGateThrHw.setAccentColour(th.accentTune);  cleanGateThrHw.syncLabelTheme();
    cleanGateAmtHw.setAccentColour(th.accentTune);  cleanGateAmtHw.syncLabelTheme();

    toneLowCutHw.setAccentColour(th.accentTone);    toneLowCutHw.syncLabelTheme();
    toneLowHw.setAccentColour(th.accentTone);       toneLowHw.syncLabelTheme();
    toneMidHw.setAccentColour(th.accentTone);       toneMidHw.syncLabelTheme();
    toneHighHw.setAccentColour(th.accentTone);      toneHighHw.syncLabelTheme();
    toneAirHw.setAccentColour(th.accentAI);         toneAirHw.syncLabelTheme();

    dynCompHw.setAccentColour(th.accentDyn);        dynCompHw.syncLabelTheme();
    dynGlueHw.setAccentColour(th.accentDyn);        dynGlueHw.syncLabelTheme();
    dynTapeHw.setAccentColour(th.accentTone);       dynTapeHw.syncLabelTheme();
    dynExciterHw.setAccentColour(th.accentTone);    dynExciterHw.syncLabelTheme();

    spaceRevHw.setAccentColour(th.accentSpace);     spaceRevHw.syncLabelTheme();
    spaceRevTimeHw.setAccentColour(th.accentSpace); spaceRevTimeHw.syncLabelTheme();
    spaceDelHw.setAccentColour(th.accentFx);        spaceDelHw.syncLabelTheme();
    spaceRevDuckFader.setAccentColour(th.accentSpace);
    spaceDelDuckFader.setAccentColour(th.accentFx);

    fx1AmtHw.setAccentColour(th.accentTune);        fx1AmtHw.syncLabelTheme();
    fx2AmtHw.setAccentColour(th.accentFx);          fx2AmtHw.syncLabelTheme();
    fx1PostBtn.setColour(juce::TextButton::buttonColourId, th.bgElevated);
    fx1PostBtn.setColour(juce::TextButton::buttonOnColourId, th.accentTune.withAlpha(0.36f));
    fx2PostBtn.setColour(juce::TextButton::buttonColourId, th.bgElevated);
    fx2PostBtn.setColour(juce::TextButton::buttonOnColourId, th.accentFx.withAlpha(0.36f));

    for (auto* b : { &guideBtn, &prevPresetBtn, &presetMenuBtn, &favPresetBtn, &nextPresetBtn,
                     &savePresetBtn, &undoBtn, &redoBtn, &saveCancelBtn })
    {
        b->setColour(juce::TextButton::buttonColourId, th.hwBtnBg);
        b->setColour(juce::TextButton::textColourOffId, th.hwTextMain);
    }
    saveConfirmBtn.setColour(juce::TextButton::buttonColourId, th.accentClean.withAlpha(0.30f));
    saveConfirmBtn.setColour(juce::TextButton::textColourOffId, th.hwTextMain);
    saveNameEdit.setColour(juce::TextEditor::backgroundColourId, th.bgDeep);
    saveNameEdit.setColour(juce::TextEditor::textColourId, th.textMain);
    saveNameEdit.setColour(juce::TextEditor::outlineColourId, th.borderLight);

    monitorStage.syncThemeColours();
    mascotCapsule.syncThemeColours();
    presetBrowser.syncThemeColours();
    settingsOverlay.syncThemeColours();
    refreshBendButtons();
    refreshHeaderState();
    repaint();
}

void VoxCraftAudioProcessorEditor::applyLanguageIndex(int langIdx)
{
    auto s = audioProcessor.getPluginSettings().get();
    s.uiLanguage = std::clamp(langIdx, 0, voxcraft::i18n::kNumLanguages - 1);
    audioProcessor.applyPluginSettings(s);
    voxcraft::i18n::setActiveLanguage(s.uiLanguage);
    refreshLocalizedStrings();
}

void VoxCraftAudioProcessorEditor::refreshLocalizedStrings()
{
    using S = voxcraft::i18n::StrId;
    guideBtn.setTooltip(voxcraft::i18n::tr(S::guideTooltip));
    savePresetBtn.setTooltip(voxcraft::i18n::tr(S::savePresetTooltip));
    favPresetBtn.setTooltip(voxcraft::i18n::tr(S::favTooltip));
    undoBtn.setButtonText(voxcraft::i18n::tr(S::undoBtn));
    redoBtn.setButtonText(voxcraft::i18n::tr(S::redoBtn));
    bypassBtn.setButtonText(voxcraft::i18n::tr(S::bypassBtn));
    bypassBtn.setTooltip(voxcraft::i18n::tr(S::bypassTooltip));
    saveConfirmBtn.setButtonText(voxcraft::i18n::tr(S::confirmOk));
    saveCancelBtn.setButtonText(voxcraft::i18n::tr(S::cancelShort));
    saveNameEdit.setTextToShowWhenEmpty(voxcraft::i18n::tr(S::presetSavePlaceholder),
                                        voxcraft::ui::currentTheme().textDim);

    spaceRevDuckFader.setLabelText(voxcraft::i18n::tr(S::reverbDuckLbl));
    spaceDelDuckFader.setLabelText(voxcraft::i18n::tr(S::delayDuckLbl));
    fx1PostBtn.setButtonText("FX1 " + voxcraft::i18n::tr(S::fxSpaceToggle));
    fx2PostBtn.setButtonText("FX2 " + voxcraft::i18n::tr(S::fxSpaceToggle));

    monitorStage.refreshLocalizedStrings();
    presetBrowser.refreshLocalizedStrings();
    settingsOverlay.refreshLocalizedStrings();
    refreshHeaderState();
}

void VoxCraftAudioProcessorEditor::stepFactoryPreset(int delta)
{
    const auto all = audioProcessor.getPresetManager().getAllPresets();
    if (all.empty()) return;

    const auto cur = audioProcessor.getCurrentPresetName();
    int curIdx = -1;
    for (int i = 0; i < static_cast<int>(all.size()); ++i)
    {
        if (all[static_cast<size_t>(i)].name == cur)
        {
            curIdx = i;
            break;
        }
    }

    const int n = static_cast<int>(all.size());
    const int nextIdx = (curIdx < 0) ? 0 : ((curIdx + delta + n) % n);
    audioProcessor.applyPreset(all[static_cast<size_t>(nextIdx)], true);
    monitorStage.triggerPresetSplash(all[static_cast<size_t>(nextIdx)].name);
    mascotCapsule.triggerCelebrationBurst();
    presetSplashTimer = 1.6f;
    refreshHeaderState();
    spawnMagicBoltToComponent(presetMenuBtn, true);
}

void VoxCraftAudioProcessorEditor::showSavePresetBar(bool show)
{
    showingSaveBar = show;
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
        saveNameEdit.clear();
        saveNameEdit.grabKeyboardFocus();
    }
    resized();
}

void VoxCraftAudioProcessorEditor::handleTalkClicked()
{
    if (talkRecognizer.isTranscribing())
        return;

    if (talkRecognizer.isListening())
    {
        monitorStage.setTalkStatusMessage(voxcraft::i18n::tr(voxcraft::i18n::StrId::talkTranscribeMsg));
        juce::Component::SafePointer<VoxCraftAudioProcessorEditor> safeEd(this);
        const auto s   = audioProcessor.getPluginSettings().get();
        const auto cfg = audioProcessor.getAIClient().getConfig();
        talkRecognizer.stopAndTranscribeAsync(cfg, s, [safeEd](voxcraft::ai::SpeechResult res)
        {
            if (safeEd == nullptr) return;
            if (res.success && res.transcript.trim().isNotEmpty())
            {
                const auto autoSubmit = safeEd->audioProcessor.getPluginSettings().get().autoSubmitVoicePrompt;
                safeEd->monitorStage.setTalkStatusMessage("[" + res.engineLabel + "]: \"" + res.transcript + "\"", res.transcript);
                if (autoSubmit)
                    safeEd->monitorStage.submitPrompt(res.transcript);
            }
            else
            {
                safeEd->monitorStage.setTalkStatusMessage(res.errorMessage.isNotEmpty()
                    ? res.errorMessage
                    : voxcraft::i18n::tr(voxcraft::i18n::StrId::talkEmptyErr));
            }
        });
    }
    else
    {
        monitorStage.selectTab(0);
        monitorStage.setTalkStatusMessage(voxcraft::i18n::tr(voxcraft::i18n::StrId::talkListenMsg));
        talkRecognizer.startListening(audioProcessor, audioProcessor.getPluginSettings().get());
    }
}

void VoxCraftAudioProcessorEditor::refreshBendButtons()
{
    const auto th = voxcraft::ui::currentTheme();
    const int bendIdx = static_cast<int>(std::round(
        audioProcessor.getAPVTS().getRawParameterValue(voxcraft::params::ids::tuneBendOctave)->load()));
    lastBendChoice = bendIdx;

    auto styleBtn = [&](juce::TextButton& b, bool active, juce::Colour col)
    {
        b.setToggleState(active, juce::dontSendNotification);
        b.setColour(juce::TextButton::buttonColourId, active ? col.withAlpha(0.36f) : th.hwBtnBg);
        b.setColour(juce::TextButton::buttonOnColourId, col.withAlpha(0.45f));
        b.setColour(juce::TextButton::textColourOffId, active ? th.textMain : th.hwTextMuted);
        b.setColour(juce::TextButton::textColourOnId, th.textMain);
    };

    styleBtn(bendDownBtn, bendIdx == 0, th.accentTune);
    styleBtn(bendOffBtn,  bendIdx == 1, th.textMuted);
    styleBtn(bendUpBtn,   bendIdx == 2, th.accentAI);
}

void VoxCraftAudioProcessorEditor::refreshHeaderState()
{
    const auto th = voxcraft::ui::currentTheme();
    const auto curName = audioProcessor.getCurrentPresetName();
    const bool isTempAi = audioProcessor.isTemporaryAIPreset();
    const bool isFav = (! isTempAi) && audioProcessor.getPresetManager().isFavorite(curName);

    presetMenuBtn.setButtonText((isTempAi ? "[AI] " : "") + curName + " v");
    presetMenuBtn.setColour(juce::TextButton::buttonColourId, isTempAi ? th.accentAI.withAlpha(0.24f) : th.hwBtnBg);
    presetMenuBtn.setColour(juce::TextButton::textColourOffId, isTempAi ? th.accentAI.brighter(0.32f) : th.hwTextMain);

    favPresetBtn.setButtonText(isFav ? voxcraft::u8("\xe2\x98\x85") : voxcraft::u8("\xe2\x98\x86"));
    favPresetBtn.setColour(juce::TextButton::textColourOffId, isFav ? th.amberWarn : th.hwTextMuted);
    favPresetBtn.setEnabled(! isTempAi);

    undoBtn.setEnabled(audioProcessor.getPresetManager().canUndo());
    redoBtn.setEnabled(audioProcessor.getPresetManager().canRedo());

    const bool bypassed = audioProcessor.getAPVTS().getRawParameterValue(voxcraft::params::ids::masterBypass)->load() >= 0.5f;
    lastBypassState = bypassed;
    bypassBtn.setColour(juce::TextButton::buttonColourId, bypassed ? th.danger.withAlpha(0.65f) : th.hwBtnBg);
    bypassBtn.setColour(juce::TextButton::buttonOnColourId, th.danger.withAlpha(0.85f));
    bypassBtn.setColour(juce::TextButton::textColourOffId, bypassed ? juce::Colours::white : th.hwTextMain);
    bypassBtn.setColour(juce::TextButton::textColourOnId, juce::Colours::white);

    guideBtn.setColour(juce::TextButton::buttonOnColourId, th.accentTune.withAlpha(0.38f));

    refreshBendButtons();
    monitorStage.refreshTopHudStatus();
}

void VoxCraftAudioProcessorEditor::updateContextualConsoleVisibility()
{
    const int tab = monitorStage.getActiveTab();
    const bool isMacro = (tab == 0 || tab == 7 || tab == 8);
    const bool isTune  = (tab == 1);
    const bool isClean = (tab == 2);
    const bool isTone  = (tab == 3);
    const bool isDyn   = (tab == 4);
    const bool isSpace = (tab == 5);
    const bool isFx    = (tab == 6);

    for (auto* c : std::array<juce::Component*, 5>{ &macroTune, &macroClarity, &macroComp, &macroReverb, &macroDelay })
        c->setVisible(isMacro);

    tuneSpeedHw.setVisible(isTune);
    bendDownBtn.setVisible(isTune);
    bendOffBtn.setVisible(isTune);
    bendUpBtn.setVisible(isTune);
    tuneDetuneFader.setVisible(isTune);
    tuneFormantFader.setVisible(isTune);
    tuneBendMixFader.setVisible(isTune);
    tuneMixFader.setVisible(isTune);

    for (auto* c : std::array<juce::Component*, 4>{ &cleanDeessHw, &cleanFocusHw, &cleanGateThrHw, &cleanGateAmtHw })
        c->setVisible(isClean);

    for (auto* c : std::array<juce::Component*, 5>{ &toneLowCutHw, &toneLowHw, &toneMidHw, &toneHighHw, &toneAirHw })
        c->setVisible(isTone);

    for (auto* c : std::array<juce::Component*, 4>{ &dynCompHw, &dynGlueHw, &dynTapeHw, &dynExciterHw })
        c->setVisible(isDyn);

    spaceRevHw.setVisible(isSpace);
    spaceRevDuckFader.setVisible(isSpace);
    spaceRevTimeHw.setVisible(isSpace);
    spaceDelHw.setVisible(isSpace);
    spaceDelDuckFader.setVisible(isSpace);

    fx1AmtHw.setVisible(isFx);
    fx2AmtHw.setVisible(isFx);
    fx1PostBtn.setVisible(isFx);
    fx2PostBtn.setVisible(isFx);
}

void VoxCraftAudioProcessorEditor::layoutContextualConsole(juce::Rectangle<int> centerArea)
{
    const int tab = monitorStage.getActiveTab();
    const int h = centerArea.getHeight();
    const int knobH = std::min(126, h);

    auto placeRow = [&](auto& items)
    {
        const int n = static_cast<int>(items.size());
        const int gap = 10;
        const int cw = std::min(138, (centerArea.getWidth() - gap * (n - 1)) / n);
        const int totalW = cw * n + gap * (n - 1);
        int x = centerArea.getCentreX() - totalW / 2;
        const int y = centerArea.getCentreY() - knobH / 2;
        for (int i = 0; i < n; ++i)
            items[static_cast<size_t>(i)]->setBounds(x + i * (cw + gap), y, cw, knobH);
    };

    if (tab == 0 || tab == 7 || tab == 8)
    {
        std::array<juce::Component*, 5> items { &macroTune, &macroClarity, &macroComp, &macroReverb, &macroDelay };
        placeRow(items);
    }
    else if (tab == 1)
    {
        // Big Retune Hero Knob | 3 Bend Keycaps | 4 Vertical Hardware Faders
        const int totalW = std::min(centerArea.getWidth(), 640);
        auto strip = centerArea.withSizeKeepingCentre(totalW, knobH);

        tuneSpeedHw.setBounds(strip.removeFromLeft(134));
        strip.removeFromLeft(14);

        auto bendCol = strip.removeFromLeft(102).reduced(0, 6);
        const int bh = (bendCol.getHeight() - 10) / 3;
        bendUpBtn.setBounds(bendCol.removeFromTop(bh));
        bendCol.removeFromTop(5);
        bendOffBtn.setBounds(bendCol.removeFromTop(bh));
        bendCol.removeFromTop(5);
        bendDownBtn.setBounds(bendCol);
        strip.removeFromLeft(16);

        const int fw = std::min(76, (strip.getWidth() - 24) / 4);
        const int fadersW = fw * 4 + 24;
        auto fArea = strip.withSizeKeepingCentre(fadersW, strip.getHeight());
        tuneDetuneFader.setBounds(fArea.removeFromLeft(fw));  fArea.removeFromLeft(8);
        tuneFormantFader.setBounds(fArea.removeFromLeft(fw)); fArea.removeFromLeft(8);
        tuneBendMixFader.setBounds(fArea.removeFromLeft(fw)); fArea.removeFromLeft(8);
        tuneMixFader.setBounds(fArea);
    }
    else if (tab == 2)
    {
        std::array<juce::Component*, 4> items { &cleanDeessHw, &cleanFocusHw, &cleanGateThrHw, &cleanGateAmtHw };
        placeRow(items);
    }
    else if (tab == 3)
    {
        std::array<juce::Component*, 5> items { &toneLowCutHw, &toneLowHw, &toneMidHw, &toneHighHw, &toneAirHw };
        placeRow(items);
    }
    else if (tab == 4)
    {
        std::array<juce::Component*, 4> items { &dynCompHw, &dynGlueHw, &dynTapeHw, &dynExciterHw };
        placeRow(items);
    }
    else if (tab == 5)
    {
        const int totalW = std::min(centerArea.getWidth(), 620);
        auto strip = centerArea.withSizeKeepingCentre(totalW, knobH);
        const int kw = 116;
        const int fw = 76;
        spaceRevHw.setBounds(strip.removeFromLeft(kw));        strip.removeFromLeft(8);
        spaceRevDuckFader.setBounds(strip.removeFromLeft(fw)); strip.removeFromLeft(12);
        spaceRevTimeHw.setBounds(strip.removeFromLeft(kw));    strip.removeFromLeft(12);
        spaceDelHw.setBounds(strip.removeFromLeft(kw));        strip.removeFromLeft(8);
        spaceDelDuckFader.setBounds(strip);
    }
    else if (tab == 6)
    {
        const int totalW = std::min(centerArea.getWidth(), 560);
        auto strip = centerArea.withSizeKeepingCentre(totalW, knobH);
        fx1AmtHw.setBounds(strip.removeFromLeft(134));
        strip.removeFromLeft(10);
        fx1PostBtn.setBounds(strip.removeFromLeft(124).withSizeKeepingCentre(124, 34));
        strip.removeFromLeft(16);
        fx2PostBtn.setBounds(strip.removeFromLeft(124).withSizeKeepingCentre(124, 34));
        strip.removeFromLeft(10);
        fx2AmtHw.setBounds(strip.removeFromLeft(134));
    }
}

void VoxCraftAudioProcessorEditor::mouseDown(const juce::MouseEvent& e)
{
    if (showingGuideModal)
    {
        showingGuideModal = false;
        guideBtn.setToggleState(false, juce::dontSendNotification);
        repaint();
        return;
    }

    if (metersBounds.contains(e.getPosition()))
    {
        inClipped = false;
        outClipped = false;
        repaint();
    }
}

void VoxCraftAudioProcessorEditor::paint(juce::Graphics& g)
{
    const auto th = voxcraft::ui::currentTheme();

    // 1. Hardware Chassis Metallic / Velvet Surface
    juce::ColourGradient chassisGrad(th.chassisTop, 0.0f, 0.0f,
                                     th.chassisBot, 0.0f, static_cast<float>(getHeight()), false);
    g.setGradientFill(chassisGrad);
    g.fillAll();

    // Top brushed highlight & bottom bezel shadow
    g.setColour(juce::Colours::white.withAlpha(0.28f));
    g.drawHorizontalLine(0, 0.0f, static_cast<float>(getWidth()));
    g.setColour(th.chassisBevelDark.withAlpha(0.45f));
    g.drawHorizontalLine(60, 14.0f, static_cast<float>(getWidth() - 14));

    // Bottom Console subtle recessed deck bed
    if (! bottomConsoleBounds.isEmpty())
    {
        auto deckR = bottomConsoleBounds.toFloat().reduced(26.0f, 4.0f);
        g.setColour(th.chassisBevelDark.withAlpha(0.14f));
        g.fillRoundedRectangle(deckR, 16.0f);
        g.setColour(juce::Colours::white.withAlpha(0.22f));
        g.drawRoundedRectangle(deckR, 16.0f, 1.0f);
    }

    // 2. Machined Chrome Rack Grab Handles on Left & Right Studio Edges
    voxcraft::ui::drawGrabHandle(g, leftHandleBounds.toFloat());
    voxcraft::ui::drawGrabHandle(g, rightHandleBounds.toFloat());

    // 3. Vocalings-2 Recessed 3D CRT Monitor Bezel Housing
    if (! monitorBezelBounds.isEmpty() && ! crtInnerBounds.isEmpty())
        voxcraft::ui::drawScreenBezel(g, monitorBezelBounds.toFloat(), crtInnerBounds.toFloat());

    // 4. Compact Top Stereo IN / OUT Meters with Peak Clip LEDs
    if (! metersBounds.isEmpty())
    {
        auto mb = metersBounds.toFloat();
        g.setColour(th.bgDeep);
        g.fillRoundedRectangle(mb, 7.0f);
        g.setColour(th.borderLight.withAlpha(0.7f));
        g.drawRoundedRectangle(mb, 7.0f, 1.0f);

        auto inArea = mb.reduced(6.0f, 4.0f);
        auto rowIn  = inArea.removeFromTop(inArea.getHeight() * 0.45f);
        inArea.removeFromTop(3.0f);
        auto rowOut = inArea;

        auto drawPair = [&](juce::Rectangle<float> row, const char* lbl, float lPeak, float rPeak, bool clipped, juce::Colour col)
        {
            g.setColour(th.textMuted);
            g.setFont(voxcraft::ui::makeFont(7.8f, true));
            g.drawText(lbl, row.removeFromLeft(18.0f).toNearestInt(), juce::Justification::centredLeft, false);

            auto clipLed = row.removeFromRight(6.0f).withSizeKeepingCentre(5.5f, 5.5f);
            g.setColour(clipped ? th.danger : th.textDim.withAlpha(0.25f));
            g.fillEllipse(clipLed);
            row.removeFromRight(3.0f);

            const float hBar = std::max(2.5f, (row.getHeight() - 2.0f) * 0.5f);
            for (int ch = 0; ch < 2; ++ch)
            {
                const float pk = (ch == 0) ? lPeak : rPeak;
                const float db = 20.0f * std::log10(std::max(1e-4f, pk));
                const float norm = std::clamp((db + 48.0f) / 48.0f, 0.0f, 1.0f);
                auto barR = juce::Rectangle<float>(row.getX(), row.getY() + static_cast<float>(ch) * (hBar + 1.5f),
                                                   row.getWidth(), hBar);
                g.setColour(th.bgCard);
                g.fillRoundedRectangle(barR, 1.5f);
                if (norm > 0.01f)
                {
                    g.setColour(norm > 0.90f ? th.danger : col);
                    g.fillRoundedRectangle(barR.withWidth(barR.getWidth() * norm), 1.5f);
                }
            }
        };

        drawPair(rowIn,  "IN",  inPeakL,  inPeakR,  inClipped,  th.accentTune);
        drawPair(rowOut, "OUT", outPeakL, outPeakR, outClipped, th.accentClean);
    }

    // 5. Bypass Jewel LED Dot beside BYPASS Keycap
    if (bypassBtn.isVisible())
    {
        auto bR = bypassBtn.getBounds().toFloat();
        const float ledX = bR.getX() + 12.0f;
        const float ledY = bR.getCentreY();
        const juce::Colour ledCol = lastBypassState ? th.danger : th.accentClean;
        g.setColour(ledCol.withAlpha(0.35f));
        g.fillEllipse(ledX - 6.0f, ledY - 6.0f, 12.0f, 12.0f);
        g.setColour(ledCol.brighter(0.3f));
        g.fillEllipse(ledX - 3.0f, ledY - 3.0f, 6.0f, 6.0f);
    }
}

void VoxCraftAudioProcessorEditor::paintOverChildren(juce::Graphics& g)
{
    const auto th = voxcraft::ui::currentTheme();

    // 1. VoxBot Electric Magic Lightning Bolts Firing to Active Controls
    for (const auto& bolt : activeBolts)
    {
        const float alpha = std::clamp(bolt.life / std::max(0.01f, bolt.maxLife), 0.0f, 1.0f);
        if (alpha <= 0.01f)
            continue;

        const juce::Point<float> delta = bolt.to - bolt.from;
        const float dist = delta.getDistanceFromOrigin();
        if (dist < 8.0f)
            continue;

        const juce::Point<float> perp(-delta.y / dist, delta.x / dist);
        constexpr int kSegs = 11;
        juce::Path mainPath;
        mainPath.startNewSubPath(bolt.from);

        juce::Path forkPath;
        bool hasFork = false;

        uint32_t rng = bolt.seed * 747796405u + 2891336453u;
        auto nextRand = [&]() -> float
        {
            rng = rng * 1664525u + 1013904223u;
            return static_cast<float>(rng & 0xFFFFu) / 32767.5f - 1.0f;
        };

        for (int s = 1; s < kSegs; ++s)
        {
            const float t = static_cast<float>(s) / static_cast<float>(kSegs);
            const float env = std::sin(t * 3.14159265f);
            const float jitter = nextRand() * std::min(22.0f, dist * 0.12f) * env;
            const juce::Point<float> pt = bolt.from + delta * t + perp * jitter;
            mainPath.lineTo(pt);

            if (s == 5 && ! hasFork)
            {
                hasFork = true;
                forkPath.startNewSubPath(pt);
                const float fj = nextRand() * 26.0f;
                forkPath.lineTo(pt + delta * 0.14f + perp * fj);
            }
        }
        mainPath.lineTo(bolt.to);

        // 3-pass neon glow arc
        g.setColour(bolt.colour.withAlpha(0.24f * alpha));
        g.strokePath(mainPath, juce::PathStrokeType(7.5f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
        g.setColour(bolt.colour.brighter(0.25f).withAlpha(0.78f * alpha));
        g.strokePath(mainPath, juce::PathStrokeType(2.8f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
        g.setColour(juce::Colours::white.withAlpha(0.92f * alpha));
        g.strokePath(mainPath, juce::PathStrokeType(1.1f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));

        if (hasFork)
        {
            g.setColour(bolt.colour.brighter(0.3f).withAlpha(0.65f * alpha));
            g.strokePath(forkPath, juce::PathStrokeType(1.6f));
        }

        // Target impact plasma spark ring
        const float ringR = (1.0f - alpha) * 18.0f + 5.0f;
        g.setColour(bolt.colour.withAlpha(0.65f * alpha));
        g.drawEllipse(bolt.to.x - ringR, bolt.to.y - ringR, ringR * 2.0f, ringR * 2.0f, 1.8f);
        g.setColour(juce::Colours::white.withAlpha(0.9f * alpha));
        g.fillEllipse(bolt.to.x - 3.0f, bolt.to.y - 3.0f, 6.0f, 6.0f);
    }

    // 2. Quick Inline Signal Flow Guide Overlay (?)
    if (showingGuideModal)
    {
        g.setColour(juce::Colours::black.withAlpha(0.68f));
        g.fillAll();

        const auto card = getLocalBounds().toFloat().withSizeKeepingCentre(560.0f, 290.0f);
        voxcraft::ui::drawGlassCard(g, card, 16.0f, th.accentTune, true);

        auto ci = card.reduced(20.0f, 16.0f);
        g.setColour(th.accentTune.brighter(0.3f));
        g.setFont(voxcraft::ui::makeFont(16.0f, true));
        g.drawText("VOXCRAFT AI v5.0 — SIGNAL FLOW", ci.removeFromTop(24.0f).toNearestInt(), juce::Justification::centredLeft);

        ci.removeFromTop(8.0f);
        g.setColour(th.textMain);
        g.setFont(voxcraft::ui::makeFont(11.6f));
        const juce::String guideBody =
            "1. TOP BEZEL: Pick 257 Factory/User Presets, Star Favorites, Undo/Redo, IN/PAN/MIX/OUT & Stereo Meters.\n\n"
            "2. CRT HUD: Toggle LIVE (~5ms PSOLA) vs STUDIO HQ (8x + 4x True-Peak), REC MUTE (mute monitor while recording), A/B & Settings (8 Themes).\n\n"
            "3. TUNE: Use AUTO-KEY (5s) in Tune Deck to scan & lock Key+Scale (Voice DNA never alters Tune Key automatically).\n\n"
            "4. AUTO-GAIN: Run Voice DNA -> Auto-Gain Calibration after recording a vocal take for true EBU R128 loudness leveling.";
        g.drawFittedText(guideBody, ci.toNearestInt(), juce::Justification::topLeft, 12);
    }
}

void VoxCraftAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced(10, 8);

    // 1. Clean 60 px Top Hardware Bezel
    auto topBar = area.removeFromTop(54);
    guideBtn.setBounds(topBar.removeFromLeft(30).withSizeKeepingCentre(28, 28));
    topBar.removeFromLeft(6);

    // Right side: Unclipped Mini Hardware Knobs (IN / PAN / MIX / OUT) + Stereo Meters
    metersBounds = topBar.removeFromRight(92).reduced(0, 3);
    topBar.removeFromRight(6);
    for (auto* mk : { &outKnob, &mixKnob, &panKnob, &inKnob })
    {
        mk->setBounds(topBar.removeFromRight(50));
        topBar.removeFromRight(3);
    }
    topBar.removeFromRight(6);

    // Left/Center: Undo/Redo + Preset Switcher Pod
    redoBtn.setBounds(topBar.removeFromRight(54).withSizeKeepingCentre(52, 28));
    topBar.removeFromRight(4);
    undoBtn.setBounds(topBar.removeFromRight(54).withSizeKeepingCentre(52, 28));
    topBar.removeFromRight(8);

    if (showingSaveBar)
    {
        saveCancelBtn.setBounds(topBar.removeFromRight(64).withSizeKeepingCentre(62, 28));
        topBar.removeFromRight(4);
        saveConfirmBtn.setBounds(topBar.removeFromRight(52).withSizeKeepingCentre(50, 28));
        topBar.removeFromRight(4);
        saveNameEdit.setBounds(topBar.reduced(0, 12));
    }
    else
    {
        prevPresetBtn.setBounds(topBar.removeFromLeft(28).withSizeKeepingCentre(26, 28));
        topBar.removeFromLeft(3);
        savePresetBtn.setBounds(topBar.removeFromRight(30).withSizeKeepingCentre(28, 28));
        topBar.removeFromRight(3);
        nextPresetBtn.setBounds(topBar.removeFromRight(28).withSizeKeepingCentre(26, 28));
        topBar.removeFromRight(3);
        favPresetBtn.setBounds(topBar.removeFromRight(30).withSizeKeepingCentre(28, 28));
        topBar.removeFromRight(3);
        presetMenuBtn.setBounds(topBar.reduced(0, 12));
    }

    area.removeFromTop(6);

    // 2. Bottom Contextual Hardware Console (144 px)
    bottomConsoleBounds = area.removeFromBottom(142);
    area.removeFromBottom(8);

    // Rack Grab Handles flanking Bottom Console + Stage edges
    leftHandleBounds  = bottomConsoleBounds.removeFromLeft(16).reduced(3, 18);
    rightHandleBounds = bottomConsoleBounds.removeFromRight(16).reduced(3, 18);

    auto consoleInner = bottomConsoleBounds.reduced(12, 6);
    talkButton.setBounds(consoleInner.removeFromLeft(108));
    consoleInner.removeFromLeft(8);
    bypassBtn.setBounds(consoleInner.removeFromRight(114).withSizeKeepingCentre(108, 46));
    consoleInner.removeFromRight(8);

    layoutContextualConsole(consoleInner);

    // 3. Middle Hero Stage: Recessed CRT Bezel (~80% width) + 3D VoxBot Capsule (~20%)
    const int capW = std::clamp(static_cast<int>(area.getWidth() * 0.21f), 192, 248);
    mascotCapsule.setBounds(area.removeFromRight(capW));
    area.removeFromRight(10);

    monitorBezelBounds = area;
    crtInnerBounds     = monitorBezelBounds.reduced(18, 16);
    monitorStage.setBounds(crtInnerBounds);

    presetBrowser.setBounds(getLocalBounds());
    settingsOverlay.setBounds(getLocalBounds());
}

void VoxCraftAudioProcessorEditor::timerCallback()
{
    const float dt = 1.0f / static_cast<float>(std::max(1, currentTimerHz));
    animPhase += dt * 2.4f;
    if (animPhase > 628.3185f) animPhase -= 628.3185f;

    if (presetSplashTimer > 0.0f)
        presetSplashTimer = std::max(0.0f, presetSplashTimer - dt);

    // Advance & prune VoxBot magic bolts
    if (! activeBolts.empty())
    {
        for (auto& b : activeBolts)
            b.life -= dt;
        activeBolts.erase(
            std::remove_if(activeBolts.begin(), activeBolts.end(),
                           [](const MagicBolt& b) { return b.life <= 0.0f; }),
            activeBolts.end());
        repaint();
    }

    // Read Audio Chain Peak & Voiced Telemetry
    const auto& chain = audioProcessor.getVocalChain();
    inPeakL  = std::max(chain.getInputPeakL(),  inPeakL  * 0.86f);
    inPeakR  = std::max(chain.getInputPeakR(),  inPeakR  * 0.86f);
    outPeakL = std::max(chain.getOutputPeakL(), outPeakL * 0.86f);
    outPeakR = std::max(chain.getOutputPeakR(), outPeakR * 0.86f);
    if (chain.getInputPeak() >= 0.99f)  inClipped = true;
    if (chain.getOutputPeak() >= 0.99f) outClipped = true;

    const auto& apvts = audioProcessor.getAPVTS();
    const bool bypassed = apvts.getRawParameterValue(voxcraft::params::ids::masterBypass)->load() >= 0.5f;
    const int modeNow   = static_cast<int>(std::round(apvts.getRawParameterValue(voxcraft::params::ids::tuneMode)->load()));
    const int recNow    = static_cast<int>(std::round(apvts.getRawParameterValue(voxcraft::params::ids::recMuteMode)->load()));
    const int bendNow   = static_cast<int>(std::round(apvts.getRawParameterValue(voxcraft::params::ids::tuneBendOctave)->load()));
    const float latNow  = audioProcessor.getCurrentLatencyMs();

    if (bypassed != lastBypassState || bendNow != lastBendChoice)
        refreshHeaderState();

    if (modeNow != lastEngineMode || recNow != lastRecMuteMode || std::abs(latNow - lastShownLatencyMs) > 0.1f)
    {
        lastEngineMode = modeNow;
        lastRecMuteMode = recNow;
        lastShownLatencyMs = latNow;
        monitorStage.refreshTopHudStatus();
    }

    // Edge-triggered completion ONLY for dedicated 5s AUTO-KEY scan (Voice DNA NEVER auto-applies Tune Key)
    const auto ak = audioProcessor.getVocalAnalyzer().getAutoKeyResult();
    if (lastAutoKeyState == voxcraft::ai::AutoKeyState::Scanning && ak.state == voxcraft::ai::AutoKeyState::Complete)
    {
        if (audioProcessor.applyAutoKeyResultToTune())
        {
            monitorStage.flashAutoKeyApplied();
            mascotCapsule.triggerCelebrationBurst();
            spawnMagicBoltToComponent(monitorStage, true);
        }
    }
    lastAutoKeyState = ak.state;

    // Update VoxBot 3D Capsule & TALK Dictation Button Telemetry
    const bool voiceScanning = (audioProcessor.getVocalAnalyzer().getScanState() == voxcraft::ai::ScanState::Scanning)
                            || (ak.state == voxcraft::ai::AutoKeyState::Scanning);
    mascotCapsule.updateTelemetry(chain.getInputRms(),
                                  chain.getTuneModule().isVoiced(),
                                  bypassed,
                                  voiceScanning,
                                  audioProcessor.getAIClient().isBusy(),
                                  monitorStage.getActiveTab());

    talkButton.setStates(talkRecognizer.isListening(),
                         talkRecognizer.isTranscribing(),
                         talkRecognizer.getLiveLevel(),
                         animPhase);

    if (! metersBounds.isEmpty())
        repaint(metersBounds);
}
