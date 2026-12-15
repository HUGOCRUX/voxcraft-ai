#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace pid = voxcraft::params::ids;

VoxCraftAudioProcessor::VoxCraftAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "VOXCRAFT_PARAMS", voxcraft::params::createParameterLayout())
{
    const auto cfg = pluginSettings.get();
    voxcraft::i18n::setActiveLanguage(cfg.uiLanguage);
    if (auto* modeParam = apvts.getParameter(pid::tuneMode))
        modeParam->setValueNotifyingHost(modeParam->convertTo0to1(static_cast<float>(cfg.defaultEngineMode)));

    slotAState = voxcraft::presets::PresetManager::captureState(apvts);
    slotBState = slotAState;
}

VoxCraftAudioProcessor::~VoxCraftAudioProcessor()
{
    cancelPendingUpdate();
    finishActiveGlidesAndStop();
    aiClient.cancelPending();
}

void VoxCraftAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    preparedSampleRate.store(std::max(8000.0, sampleRate), std::memory_order_relaxed);
    vocalChain.prepare(sampleRate, samplesPerBlock);
    vocalAnalyzer.prepare(sampleRate);

    const auto p = readChainParams();
    const int lat = vocalChain.getLatencySamples(p);
    lastLatencySamples.store(lat, std::memory_order_relaxed);
    pendingLatencySamples.store(lat, std::memory_order_relaxed);
    setLatencySamples(lat);
}

void VoxCraftAudioProcessor::releaseResources()
{
    vocalChain.reset();
}

bool VoxCraftAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto& mainIn  = layouts.getMainInputChannelSet();
    const auto& mainOut = layouts.getMainOutputChannelSet();

    if (mainOut != juce::AudioChannelSet::mono() && mainOut != juce::AudioChannelSet::stereo())
        return false;

    if (mainIn != juce::AudioChannelSet::mono() && mainIn != juce::AudioChannelSet::stereo())
        return false;

    return true;
}

voxcraft::dsp::ChainParams VoxCraftAudioProcessor::readChainParams() const noexcept
{
    auto getF = [&](const char* id) -> float
    {
        if (auto* p = apvts.getRawParameterValue(id))
            return p->load(std::memory_order_relaxed);
        return 0.0f;
    };
    auto getB = [&](const char* id) -> bool { return getF(id) >= 0.5f; };
    auto getI = [&](const char* id) -> int  { return static_cast<int>(std::round(getF(id))); };

    const auto cfg = pluginSettings.getAudioSnapshot();

    voxcraft::dsp::ChainParams p;
    p.masterBypass        = getB(pid::masterBypass);
    p.autoGain            = getB(pid::autoGain);
    p.bypassLoudnessMatch = cfg.bypassLoudnessMatch;
    p.globalPanPct        = getF(pid::globalPan);
    p.inputGainDb         = getF(pid::inputGain);
    p.outputGainDb        = getF(pid::outputGain);
    p.globalMixPct        = getF(pid::globalMix);
    p.recMuteMode         = getI(pid::recMuteMode);
    p.limiterCeilingDb    = cfg.truePeakCeilingDb;

    p.tune.active         = getB(pid::tuneOn);
    p.tune.mode           = getI(pid::tuneMode);
    const bool studioHQ   = (p.tune.mode == 1);
    p.tune.keyIndex       = getI(pid::tuneKey);
    p.tune.scaleIndex     = getI(pid::tuneScale);
    p.tune.retuneSpeed    = getF(pid::tuneRetuneSpeed);
    p.tune.humanize       = getF(pid::tuneHumanize);
    p.tune.flexTune       = getF(pid::tuneFlexTune);
    p.tune.naturalVibrato = getF(pid::tuneVibrato);
    p.tune.correctionMix  = getF(pid::tuneAmount);
    p.tune.voiceFormant   = getF(pid::tuneFormant);
    p.tune.detuneCents    = getF(pid::tuneDetune);
    p.tune.voiceType      = getI(pid::tuneVoiceType);
    p.tune.noteMask       = static_cast<uint16_t>(std::clamp(static_cast<int>(std::round(getF(pid::tuneNoteMask))), 0, 4095));
    p.tune.referenceA4Hz  = cfg.referenceA4Hz;
    p.tune.bendOctave     = getI(pid::tuneBendOctave);
    p.tune.bendFormant    = getF(pid::tuneBendFormant);
    p.tune.bendMix        = getF(pid::tuneBendMix);

    p.cleanup.active          = getB(pid::cleanupOn);
    p.cleanup.studioLookahead = studioHQ;
    p.cleanup.deesserAmount   = getF(pid::deesserAmount);
    p.cleanup.deesserFocus    = getF(pid::deesserFocus);
    p.cleanup.gateThreshold   = getF(pid::gateThreshold);
    p.cleanup.gateAmount      = getF(pid::gateAmount);
    p.cleanup.gateRelease     = getF(pid::gateRelease);

    p.tone.active            = getB(pid::toneOn);
    p.tone.studioHighQuality = studioHQ;
    p.tone.eqCharacter       = getI(pid::eqCharacter);
    p.tone.lowCutHz          = getF(pid::eqLowCut);
    p.tone.highCutHz         = getF(pid::eqHighCut);
    p.tone.lowGainDb         = getF(pid::eqLowGain);
    p.tone.midFreqHz         = getF(pid::eqMidFreq);
    p.tone.midGainDb         = getF(pid::eqMidGain);
    p.tone.midQ              = getF(pid::eqMidQ);
    p.tone.highGainDb        = getF(pid::eqHighGain);
    p.tone.airPct            = getF(pid::eqAir);

    p.dynamics.active            = getB(pid::dynamicsOn);
    p.dynamics.studioHighQuality = studioHQ && cfg.studio4xOversampling;
    p.dynamics.compCharacter     = getI(pid::compCharacter);
    p.dynamics.compAmount        = getF(pid::compAmount);
    p.dynamics.glueAmount        = getF(pid::glueAmount);
    p.dynamics.tapeAmount        = getF(pid::tapeAmount);
    p.dynamics.exciterAmount     = getF(pid::exciterAmount);

    p.space.active        = getB(pid::spaceOn);
    p.space.reverbType    = getI(pid::reverbType);
    p.space.reverbMix     = getF(pid::reverbMix);
    p.space.reverbTime    = getF(pid::reverbTime);
    p.space.reverbTone    = getF(pid::reverbTone);
    p.space.delayOn       = getB(pid::delayOn);
    p.space.delaySyncDiv  = getI(pid::delaySyncDiv);
    p.space.delayMix      = getF(pid::delayMix);
    p.space.delayFeedback = getF(pid::delayFeedback);
    p.space.delayTone     = getF(pid::delayTone);
    p.space.spaceDuck     = getF(pid::spaceDuck);
    p.space.delayDuck     = getF(pid::delayDuck);
    p.space.hostBpm       = lastHostBpm.load(std::memory_order_relaxed);

    p.fx.active            = getB(pid::fxOn);
    p.fx.studioHighQuality = studioHQ;
    p.fx.fx1Type           = getI(pid::fx1Type);
    p.fx.fx1Amount         = getF(pid::fx1Amount);
    p.fx.fx1PostSpace      = getB(pid::fx1PostSpace);
    p.fx.fx2Type           = getI(pid::fx2Type);
    p.fx.fx2Amount         = getF(pid::fx2Amount);
    p.fx.fx2PostSpace      = getB(pid::fx2PostSpace);

    return p;
}

float VoxCraftAudioProcessor::getCurrentLatencyMs() const noexcept
{
    const double sr = std::max(8000.0, preparedSampleRate.load(std::memory_order_relaxed));
    const int samples = std::max(0, vocalChain.getLatencySamples(readChainParams()));
    return static_cast<float>((static_cast<double>(samples) / sr) * 1000.0);
}

void VoxCraftAudioProcessor::syncLatencyImmediate() noexcept
{
    const int lat = std::max(0, vocalChain.getLatencySamples(readChainParams()));
    lastLatencySamples.store(lat, std::memory_order_relaxed);
    pendingLatencySamples.store(lat, std::memory_order_relaxed);
    setLatencySamples(lat);
}

void VoxCraftAudioProcessor::scheduleLatencyUpdateIfNeeded(int newLatencySamples) noexcept
{
    if (newLatencySamples != lastLatencySamples.load(std::memory_order_relaxed))
    {
        pendingLatencySamples.store(newLatencySamples, std::memory_order_relaxed);
        triggerAsyncUpdate();
    }
}

void VoxCraftAudioProcessor::handleAsyncUpdate()
{
    const int lat = pendingLatencySamples.load(std::memory_order_relaxed);
    if (lat >= 0 && lat != lastLatencySamples.load(std::memory_order_relaxed))
    {
        lastLatencySamples.store(lat, std::memory_order_relaxed);
        setLatencySamples(lat);
    }
}

void VoxCraftAudioProcessor::finishActiveGlidesAndStop() noexcept
{
    stopTimer();
    if (glideStep >= 1 && glideStep < kGlideTotalSteps)
    {
        for (const auto& item : activeGlides)
        {
            if (auto* p = apvts.getParameter(item.paramId))
                p->endChangeGesture();
        }
    }
    activeGlides.clear();
    glideStep = 0;
}

void VoxCraftAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused(midiMessages);
    juce::ScopedNoDenormals noDenormals;

    bool hostRecording = false;
    bool hostPlaying   = false;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto bpmOpt = pos->getBpm())
            {
                if (*bpmOpt > 20.0 && *bpmOpt < 350.0)
                    lastHostBpm.store(*bpmOpt, std::memory_order_relaxed);
            }
            hostRecording = pos->getIsRecording();
            hostPlaying   = pos->getIsPlaying();
        }
    }

    auto params = readChainParams();
    params.hostIsRecording = hostRecording;
    params.hostIsPlaying   = hostPlaying;
    // Never call setLatencySamples() directly on audio thread; notify host cleanly via AsyncUpdater!
    scheduleLatencyUpdateIfNeeded(vocalChain.getLatencySamples(params));
    vocalChain.process(buffer, params, &vocalAnalyzer);
}

void VoxCraftAudioProcessor::applyPluginSettings(const voxcraft::settings::PluginSettingsData& newSettings)
{
    pluginSettings.save(newSettings);
    voxcraft::i18n::setActiveLanguage(pluginSettings.get().uiLanguage);
}

void VoxCraftAudioProcessor::applyParameterChangesSmoothly(const std::map<juce::String, float>& changes,
                                                           const juce::String& undoDesc)
{
    finishActiveGlidesAndStop();
    const auto beforeState = voxcraft::presets::PresetManager::captureState(apvts);
    auto afterState = beforeState;

    for (const auto& kv : changes)
    {
        const auto* spec = voxcraft::params::findSpec(kv.first);
        if (spec == nullptr)
            continue;
        const float target = voxcraft::params::clampSpecValue(*spec, kv.second);
        afterState[kv.first] = target;

        if (spec->kind == voxcraft::params::ParamKind::Float)
        {
            const float start = beforeState.count(kv.first) ? beforeState.at(kv.first) : spec->defaultVal;
            if (std::abs(target - start) > 1e-4f)
                activeGlides.push_back({ kv.first, start, target, true });
        }
        else
        {
            if (auto* p = apvts.getParameter(kv.first))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost(p->convertTo0to1(target));
                p->endChangeGesture();
            }
        }
    }

    presetManager.pushUndo(undoDesc, beforeState, afterState);

    if (! activeGlides.empty())
    {
        glideStep = 0;
        startTimerHz(60);
    }
}

void VoxCraftAudioProcessor::timerCallback()
{
    ++glideStep;
    const float t = std::clamp(static_cast<float>(glideStep) / static_cast<float>(kGlideTotalSteps), 0.0f, 1.0f);
    const float ease = t * t * (3.0f - 2.0f * t);

    for (const auto& item : activeGlides)
    {
        if (auto* p = apvts.getParameter(item.paramId))
        {
            const float val = item.startVal + (item.targetVal - item.startVal) * ease;
            if (glideStep == 1)
                p->beginChangeGesture();
            p->setValueNotifyingHost(p->convertTo0to1(val));
            if (glideStep >= kGlideTotalSteps)
                p->endChangeGesture();
        }
    }

    if (glideStep >= kGlideTotalSteps)
    {
        activeGlides.clear();
        glideStep = 0;
        stopTimer();
    }
}

void VoxCraftAudioProcessor::applyPreset(const voxcraft::presets::Preset& preset, bool recordUndo)
{
    finishActiveGlidesAndStop();

    const auto before = voxcraft::presets::PresetManager::captureState(apvts);
    const bool keepAutoGain = pluginSettings.get().autoLevelPresetSwitch;

    // Preserve user's workflow Engine Mode (Live vs Studio HQ), Master Bypass, Rec Mute, and (optionally) Auto-Gain!
    auto valuesToApply = preset.values;
    if (before.count(pid::tuneMode))     valuesToApply[pid::tuneMode]     = before.at(pid::tuneMode);
    if (before.count(pid::masterBypass)) valuesToApply[pid::masterBypass] = before.at(pid::masterBypass);
    if (before.count(pid::recMuteMode))  valuesToApply[pid::recMuteMode]  = before.at(pid::recMuteMode);
    if (keepAutoGain && before.count(pid::autoGain))
        valuesToApply[pid::autoGain] = before.at(pid::autoGain);
    else if (! keepAutoGain)
    {
        valuesToApply[pid::autoGain] = 0.0f;
        vocalChain.resetAutoGainCalibration();
    }

    voxcraft::presets::PresetManager::applyStateImmediate(apvts, valuesToApply);
    if (recordUndo)
        presetManager.pushUndo("Preset: " + preset.name, before, valuesToApply);

    setCurrentPresetName(preset.name);
}

bool VoxCraftAudioProcessor::undoLastChange(juce::String& outDesc)
{
    finishActiveGlidesAndStop();
    return presetManager.undo(apvts, outDesc);
}

bool VoxCraftAudioProcessor::redoLastChange(juce::String& outDesc)
{
    finishActiveGlidesAndStop();
    return presetManager.redo(apvts, outDesc);
}

void VoxCraftAudioProcessor::toggleAB()
{
    finishActiveGlidesAndStop();

    if (slotBActive)
    {
        slotBState = voxcraft::presets::PresetManager::captureState(apvts);
        voxcraft::presets::PresetManager::applyStateImmediate(apvts, slotAState);
        slotBActive = false;
    }
    else
    {
        slotAState = voxcraft::presets::PresetManager::captureState(apvts);
        voxcraft::presets::PresetManager::applyStateImmediate(apvts, slotBState);
        slotBActive = true;
    }
}

void VoxCraftAudioProcessor::copyActiveToOtherSlot()
{
    auto cur = voxcraft::presets::PresetManager::captureState(apvts);
    if (slotBActive)
        slotAState = std::move(cur);
    else
        slotBState = std::move(cur);
}

juce::String VoxCraftAudioProcessor::getCurrentPresetName() const
{
    std::lock_guard<std::mutex> lock(metaMutex);
    return currentPresetName;
}

void VoxCraftAudioProcessor::setCurrentPresetName(const juce::String& name)
{
    std::lock_guard<std::mutex> lock(metaMutex);
    currentPresetName = name;
    temporaryAIPreset = false;
}

void VoxCraftAudioProcessor::setTemporaryAIPresetName(const juce::String& name)
{
    std::lock_guard<std::mutex> lock(metaMutex);
    currentPresetName = name.trim().isNotEmpty() ? name.trim() : juce::String("AI: Custom Mix");
    temporaryAIPreset = true;
    currentProgramIndex = -1;
}

bool VoxCraftAudioProcessor::isTemporaryAIPreset() const
{
    std::lock_guard<std::mutex> lock(metaMutex);
    return temporaryAIPreset;
}

void VoxCraftAudioProcessor::setBoolParamImmediate(const char* id, bool val)
{
    if (auto* p = apvts.getParameter(id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost(val ? 1.0f : 0.0f);
        p->endChangeGesture();
    }
}

void VoxCraftAudioProcessor::setChoiceParamImmediate(const char* id, int choiceIdx)
{
    if (auto* p = apvts.getParameter(id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(choiceIdx)));
        p->endChangeGesture();
    }
}

bool VoxCraftAudioProcessor::applyDetectedKeyToTune()
{
    const auto prof = vocalAnalyzer.getProfile();
    if (! prof.hasSignal || prof.keyConfidence < 0.18f)
        return false;

    setChoiceParamImmediate(pid::tuneKey, std::clamp(prof.detectedKey, 0, 11));
    setChoiceParamImmediate(pid::tuneScale, std::clamp(prof.detectedScale, 1, 2));
    if (prof.recommendedVoiceType > 0)
        setChoiceParamImmediate(pid::tuneVoiceType, prof.recommendedVoiceType);
    return true;
}

void VoxCraftAudioProcessor::startAutoKeyScan(float durationSec)
{
    vocalChain.resetPitchHistory();
    vocalAnalyzer.startAutoKeyScan(durationSec);
}

void VoxCraftAudioProcessor::cancelAutoKeyScan()
{
    vocalAnalyzer.cancelAutoKeyScan();
}

bool VoxCraftAudioProcessor::applyAutoKeyResultToTune()
{
    const auto res = vocalAnalyzer.getAutoKeyResult();
    if (! res.hasResult)
        return false;

    setChoiceParamImmediate(pid::tuneKey, std::clamp(res.bestKey, 0, 11));
    setChoiceParamImmediate(pid::tuneScale, std::clamp(res.bestScale, 1, 2));
    return true;
}

void VoxCraftAudioProcessor::startAutoGainCalibration()
{
    // Temporarily disengage auto_gain parameter while measuring clean baseline + current preset curve
    setBoolParamImmediate(pid::autoGain, false);
    vocalChain.startAutoGainMeasure();
}

void VoxCraftAudioProcessor::cancelAutoGainCalibration()
{
    vocalChain.cancelAutoGainMeasure();
    if (vocalChain.getAutoGainReport().hasValidMeasurement)
        setBoolParamImmediate(pid::autoGain, true);
}

voxcraft::dsp::AutoGainReport VoxCraftAudioProcessor::finalizeAutoGainCalibration()
{
    const auto cfg = pluginSettings.get();
    const auto report = vocalChain.finalizeAndApplyAutoGain(cfg.targetLufs, cfg.truePeakCeilingDb);
    if (report.hasValidMeasurement)
        setBoolParamImmediate(pid::autoGain, true);
    return report;
}

void VoxCraftAudioProcessor::resetAutoGainCalibration()
{
    vocalChain.resetAutoGainCalibration();
    setBoolParamImmediate(pid::autoGain, false);
}

int VoxCraftAudioProcessor::getNumPrograms()
{
    return std::max(1, static_cast<int>(presetManager.getFactoryPresets().size()));
}

int VoxCraftAudioProcessor::getCurrentProgram()
{
    return std::max(0, currentProgramIndex);
}

void VoxCraftAudioProcessor::setCurrentProgram(int index)
{
    const auto& list = presetManager.getFactoryPresets();
    if (index >= 0 && index < static_cast<int>(list.size()))
    {
        currentProgramIndex = index;
        applyPreset(list[static_cast<size_t>(index)], false);
    }
}

const juce::String VoxCraftAudioProcessor::getProgramName(int index)
{
    const auto& list = presetManager.getFactoryPresets();
    if (index >= 0 && index < static_cast<int>(list.size()))
        return list[static_cast<size_t>(index)].name;
    return "Default";
}

void VoxCraftAudioProcessor::changeProgramName(int, const juce::String&) {}

void VoxCraftAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty("voxcraft_preset_name", getCurrentPresetName(), nullptr);
    state.setProperty("voxcraft_preset_temp", isTemporaryAIPreset(), nullptr);

    const auto agRep = vocalChain.getAutoGainReport();
    state.setProperty("voxcraft_ag_calibrated", agRep.hasValidMeasurement, nullptr);
    state.setProperty("voxcraft_ag_in_db",      agRep.appliedInTrimDb, nullptr);
    state.setProperty("voxcraft_ag_out_db",     agRep.appliedOutTrimDb, nullptr);

    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void VoxCraftAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName(apvts.state.getType()))
    {
        auto tree = juce::ValueTree::fromXml(*xmlState);
        if (tree.hasProperty("voxcraft_preset_name"))
        {
            std::lock_guard<std::mutex> lock(metaMutex);
            currentPresetName = tree.getProperty("voxcraft_preset_name").toString();
            temporaryAIPreset = static_cast<bool>(tree.getProperty("voxcraft_preset_temp", false));
        }
        const bool agCal = static_cast<bool>(tree.getProperty("voxcraft_ag_calibrated", false));
        const float agIn = static_cast<float>(static_cast<double>(tree.getProperty("voxcraft_ag_in_db", 0.0)));
        const float agOut = static_cast<float>(static_cast<double>(tree.getProperty("voxcraft_ag_out_db", 0.0)));
        vocalChain.setLockedAutoGainCalibration(agIn, agOut, agCal);

        apvts.replaceState(tree);

        for (const auto& s : voxcraft::params::getAllSpecs())
        {
            if (auto* param = apvts.getParameter(s.id))
            {
                if (auto* raw = apvts.getRawParameterValue(s.id))
                {
                    const float norm = param->convertTo0to1(raw->load(std::memory_order_relaxed));
                    if (std::abs(param->getValue() - norm) > 1.0e-6f)
                        param->setValue(norm);
                }
            }
        }
    }
}

juce::AudioProcessorEditor* VoxCraftAudioProcessor::createEditor()
{
    return new VoxCraftAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VoxCraftAudioProcessor();
}
