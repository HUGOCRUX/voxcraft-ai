#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace pid = voxcraft::params::ids;

VoxCraftAudioProcessor::VoxCraftAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "VOXCRAFT_PARAMS", voxcraft::params::createParameterLayout())
{
    slotAState = voxcraft::presets::PresetManager::captureState(apvts);
    slotBState = slotAState;
}

VoxCraftAudioProcessor::~VoxCraftAudioProcessor()
{
    stopTimer();
    aiClient.cancelPending();
}

void VoxCraftAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    vocalChain.prepare(sampleRate, samplesPerBlock);
    vocalAnalyzer.prepare(sampleRate);

    const auto p = readChainParams();
    updateReportedLatency(p.tune.active, p.tune.mode);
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

    voxcraft::dsp::ChainParams p;
    p.masterBypass = getB(pid::masterBypass);
    p.autoGain     = getB(pid::autoGain);
    p.globalPanPct = getF(pid::globalPan);
    p.inputGainDb  = getF(pid::inputGain);
    p.outputGainDb = getF(pid::outputGain);
    p.globalMixPct = getF(pid::globalMix);

    p.tune.active      = getB(pid::tuneOn);
    p.tune.mode        = getI(pid::tuneMode);
    p.tune.keyIndex    = getI(pid::tuneKey);
    p.tune.scaleIndex  = getI(pid::tuneScale);
    p.tune.retuneSpeed = getF(pid::tuneRetuneSpeed);
    p.tune.bendOctave  = getI(pid::tuneBendOctave);
    p.tune.bendFormant = getF(pid::tuneBendFormant);
    p.tune.bendMix     = getF(pid::tuneBendMix);

    p.cleanup.active        = getB(pid::cleanupOn);
    p.cleanup.deesserAmount = getF(pid::deesserAmount);
    p.cleanup.deesserFocus  = getF(pid::deesserFocus);
    p.cleanup.gateThreshold = getF(pid::gateThreshold);
    p.cleanup.gateAmount    = getF(pid::gateAmount);
    p.cleanup.gateRelease   = getF(pid::gateRelease);

    p.tone.active      = getB(pid::toneOn);
    p.tone.eqCharacter = getI(pid::eqCharacter);
    p.tone.lowCutHz    = getF(pid::eqLowCut);
    p.tone.highCutHz   = getF(pid::eqHighCut);
    p.tone.lowGainDb   = getF(pid::eqLowGain);
    p.tone.midFreqHz   = getF(pid::eqMidFreq);
    p.tone.midGainDb   = getF(pid::eqMidGain);
    p.tone.midQ        = getF(pid::eqMidQ);
    p.tone.highGainDb  = getF(pid::eqHighGain);
    p.tone.airPct      = getF(pid::eqAir);

    p.dynamics.active        = getB(pid::dynamicsOn);
    p.dynamics.compCharacter = getI(pid::compCharacter);
    p.dynamics.compAmount    = getF(pid::compAmount);
    p.dynamics.glueAmount    = getF(pid::glueAmount);
    p.dynamics.tapeAmount    = getF(pid::tapeAmount);
    p.dynamics.exciterAmount = getF(pid::exciterAmount);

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
    p.space.hostBpm       = lastHostBpm.load(std::memory_order_relaxed);

    p.fx.active       = getB(pid::fxOn);
    p.fx.fx1Type      = getI(pid::fx1Type);
    p.fx.fx1Amount    = getF(pid::fx1Amount);
    p.fx.fx1PostSpace = getB(pid::fx1PostSpace);
    p.fx.fx2Type      = getI(pid::fx2Type);
    p.fx.fx2Amount    = getF(pid::fx2Amount);
    p.fx.fx2PostSpace = getB(pid::fx2PostSpace);

    return p;
}

void VoxCraftAudioProcessor::updateReportedLatency(bool tuneOn, int tuneMode)
{
    const int lat = vocalChain.getTuneModule().getLatencySamples(tuneOn, tuneMode);
    if (lat != lastLatencySamples.load(std::memory_order_relaxed))
    {
        lastLatencySamples.store(lat, std::memory_order_relaxed);
        setLatencySamples(lat);
    }
}

void VoxCraftAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused(midiMessages);
    juce::ScopedNoDenormals noDenormals;

    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto bpmOpt = pos->getBpm())
            {
                if (*bpmOpt > 20.0 && *bpmOpt < 350.0)
                    lastHostBpm.store(*bpmOpt, std::memory_order_relaxed);
            }
        }
    }

    auto params = readChainParams();
    updateReportedLatency(params.tune.active, params.tune.mode);
    vocalChain.process(buffer, params, &vocalAnalyzer);
}

void VoxCraftAudioProcessor::applyParameterChangesSmoothly(const std::map<juce::String, float>& changes,
                                                           const juce::String& undoDesc)
{
    stopTimer();
    const auto beforeState = voxcraft::presets::PresetManager::captureState(apvts);
    auto afterState = beforeState;

    activeGlides.clear();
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
            // Discrete Bool/Choice parameters apply immediately at start of transition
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
    // Smoothstep easing for natural knob movement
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
        stopTimer();
    }
}

void VoxCraftAudioProcessor::applyPreset(const voxcraft::presets::Preset& preset, bool recordUndo)
{
    stopTimer();
    activeGlides.clear();

    const auto before = voxcraft::presets::PresetManager::captureState(apvts);
    voxcraft::presets::PresetManager::applyStateImmediate(apvts, preset.values);
    if (recordUndo)
        presetManager.pushUndo("Preset: " + preset.name, before, preset.values);

    setCurrentPresetName(preset.name);
}

bool VoxCraftAudioProcessor::undoLastChange(juce::String& outDesc)
{
    stopTimer();
    activeGlides.clear();
    return presetManager.undo(apvts, outDesc);
}

bool VoxCraftAudioProcessor::redoLastChange(juce::String& outDesc)
{
    stopTimer();
    activeGlides.clear();
    return presetManager.redo(apvts, outDesc);
}

void VoxCraftAudioProcessor::toggleAB()
{
    stopTimer();
    activeGlides.clear();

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

void VoxCraftAudioProcessor::applyScannedVoiceGainLock()
{
    if (auto* raw = apvts.getRawParameterValue(pid::autoGain))
    {
        if (raw->load(std::memory_order_relaxed) < 0.5f)
            return;
    }
    const auto prof = vocalAnalyzer.getProfile();
    if (prof.hasSignal)
        vocalChain.applyMeasuredInputTrimDb(prof.recommendedInputTrimDb);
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
