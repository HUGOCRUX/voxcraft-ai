#include "Parameters.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <iostream>
#include <random>
#include <stdexcept>
#include <vector>

namespace
{

int gPassed = 0;
int gFailed = 0;

void check(bool cond, const juce::String& name)
{
    if (cond)
    {
        ++gPassed;
    }
    else
    {
        ++gFailed;
        std::cerr << "[FAIL] " << name << std::endl;
    }
}

bool bufferIsClean(const juce::AudioBuffer<float>& buf, float maxAbs = 1.0001f)
{
    for (int ch = 0; ch < buf.getNumChannels(); ++ch)
    {
        const float* ptr = buf.getReadPointer(ch);
        for (int i = 0; i < buf.getNumSamples(); ++i)
        {
            if (! std::isfinite(ptr[i]) || std::abs(ptr[i]) > maxAbs)
                return false;
        }
    }
    return true;
}

float computeRms(const juce::AudioBuffer<float>& buf, int ch = 0, int start = 0, int len = -1)
{
    if (len < 0) len = buf.getNumSamples() - start;
    const float* p = buf.getReadPointer(ch);
    double sum = 0.0;
    for (int i = start; i < start + len; ++i)
        sum += static_cast<double>(p[i]) * static_cast<double>(p[i]);
    return static_cast<float>(std::sqrt(sum / std::max(1, len)));
}

void generateSyntheticVocal(juce::AudioBuffer<float>& buf, double sr, float f0Hz, float amp, float sibilanceAmp = 0.0f)
{
    const int n = buf.getNumSamples();
    std::mt19937 rng(42);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);

    float lpPrev = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float t = static_cast<float>(i) / static_cast<float>(sr);
        // Harmonic-rich glottal pulse approximation (first 5 harmonics)
        float v = 0.0f;
        for (int h = 1; h <= 5; ++h)
            v += (1.0f / static_cast<float>(h)) * std::sin(2.0f * 3.14159265f * f0Hz * static_cast<float>(h) * t);
        v *= 0.45f * amp;

        // Optional sibilance burst around 6.8 kHz
        if (sibilanceAmp > 0.0f)
        {
            const float n0 = dist(rng);
            const float sib = std::sin(2.0f * 3.14159265f * 6800.0f * t) * (0.65f + 0.35f * n0);
            lpPrev = 0.3f * lpPrev + 0.7f * sib;
            v += lpPrev * sibilanceAmp;
        }

        for (int ch = 0; ch < buf.getNumChannels(); ++ch)
            buf.setSample(ch, i, v);
    }
}

void testParameters()
{
    const auto& specs = voxcraft::params::getAllSpecs();
    check(specs.size() == 51, "Expected exactly 51 parameters");

    VoxCraftAudioProcessor proc;
    for (const auto& s : specs)
        check(proc.getAPVTS().getRawParameterValue(s.id) != nullptr, juce::String("APVTS param exists: ") + s.id);
}

void testPitchDetectorAndTune()
{
    voxcraft::dsp::PitchDetector det;
    det.prepare(48000.0);

    juce::AudioBuffer<float> buf(1, 4096);
    generateSyntheticVocal(buf, 48000.0, 220.0f, 0.35f); // A3 = 220 Hz
    det.pushSamples(buf.getReadPointer(0), buf.getNumSamples());

    const auto est = det.getEstimate();
    check(est.voiced, "PitchDetector detects voiced 220 Hz tone");
    check(std::abs(est.frequencyHz - 220.0f) < 3.0f, "PitchDetector frequency within 3 Hz of 220 Hz");

    // Scale snapping: C Major has no C# (61); 61.2 -> 62 (D4) or 60 (C4)
    const float snapped = voxcraft::dsp::PitchDetector::snapMidiToScale(61.1f, 0, 1);
    check(std::abs(snapped - 60.0f) < 0.01f || std::abs(snapped - 62.0f) < 0.01f, "Scale snapping avoids non-scale note");

    // TuneModule Live + Studio + Octave Bend
    voxcraft::dsp::TuneModule tune;
    tune.prepare(48000.0, 512);
    check(tune.getLatencySamples(false, 0) == 0, "Bypassed Tune latency is 0");
    check(tune.getLatencySamples(true, 0) > 0, "Live Tune latency > 0");
    check(tune.getLatencySamples(true, 1) > tune.getLatencySamples(true, 0), "Studio latency > Live latency");

    voxcraft::dsp::TuneParams tp;
    tp.active = true;
    tp.mode = 0; // Live
    tp.retuneSpeed = 90.0f;
    tp.bendOctave = 0; // -1 Oct
    tp.bendMix = 35.0f;

    juce::AudioBuffer<float> stereo(2, 512);
    float totalOutRms = 0.0f;
    for (int b = 0; b < 12; ++b)
    {
        generateSyntheticVocal(stereo, 48000.0, 233.0f, 0.3f);
        tune.process(stereo, 512, tp);
        check(bufferIsClean(stereo, 4.0f), "TuneModule Live + Bend buffer clean");
        totalOutRms += computeRms(stereo, 0);
    }
    check(totalOutRms > 0.2f, "TuneModule produces non-zero output");

    tp.mode = 1; // Studio
    for (int b = 0; b < 16; ++b)
    {
        generateSyntheticVocal(stereo, 48000.0, 233.0f, 0.3f);
        tune.process(stereo, 512, tp);
        check(bufferIsClean(stereo, 4.0f), "TuneModule Studio buffer clean");
    }
}

void testCleanupModule()
{
    voxcraft::dsp::CleanupModule clean;
    clean.prepare(48000.0);

    // 1. De-Esser test on strong 6.8 kHz sibilant burst
    voxcraft::dsp::CleanupParams cp;
    cp.active = true;
    cp.deesserAmount = 90.0f;
    cp.deesserFocus = 6800.0f;
    cp.gateThreshold = -75.0f;
    cp.gateAmount = 0.0f;

    juce::AudioBuffer<float> sib(2, 4096);
    generateSyntheticVocal(sib, 48000.0, 200.0f, 0.08f, 0.35f);
    const float preRms = computeRms(sib, 0, 2048, 2048);
    clean.process(sib, 4096, cp);
    const float postRms = computeRms(sib, 0, 2048, 2048);
    check(bufferIsClean(sib, 4.0f), "CleanupModule de-esser clean");
    check(postRms < preRms * 0.90f, "De-esser reduces strong 6.8 kHz sibilant signal");
    check(clean.getDeesserGrDb() > 1.0f, "De-esser reports positive GR dB");

    // 2. Gate test on quiet floor (-60 dBFS) vs loud signal (-12 dBFS)
    clean.reset();
    cp.deesserAmount = 0.0f;
    cp.gateThreshold = -35.0f;
    cp.gateAmount = 95.0f;
    cp.gateRelease = 40.0f;

    juce::AudioBuffer<float> quiet(2, 8192);
    generateSyntheticVocal(quiet, 48000.0, 220.0f, 0.002f); // ~ -54 dBFS
    clean.process(quiet, 8192, cp);
    const float quietTailRms = computeRms(quiet, 0, 6144, 2048);
    check(quietTailRms < 0.001f, "Gate attenuates quiet signal below threshold");
    check(clean.getGateGrDb() > 6.0f, "Gate reports attenuation GR dB");
}

void testToneModule()
{
    voxcraft::dsp::ToneModule tone;
    tone.prepare(48000.0);

    voxcraft::dsp::ToneParams tp;
    tp.active = true;
    tp.lowCutHz = 140.0f;
    tp.highCutHz = 16000.0f;
    tp.lowGainDb = -3.0f;
    tp.highGainDb = 4.0f;
    tp.airPct = 60.0f;

    // 50 Hz rumble should be heavily attenuated
    juce::AudioBuffer<float> rumble(2, 4096);
    generateSyntheticVocal(rumble, 48000.0, 50.0f, 0.3f);
    // Pure 50 Hz sine
    for (int i = 0; i < 4096; ++i)
    {
        const float s = 0.3f * std::sin(2.0f * 3.14159265f * 50.0f * static_cast<float>(i) / 48000.0f);
        rumble.setSample(0, i, s);
        rumble.setSample(1, i, s);
    }
    const float pre50 = computeRms(rumble, 0, 2048, 2048);
    tone.process(rumble, 4096, tp);
    const float post50 = computeRms(rumble, 0, 2048, 2048);
    check(post50 < pre50 * 0.25f, "ToneModule LowCut attenuates 50 Hz rumble");

    for (int ch = 0; ch < 8; ++ch)
    {
        tp.eqCharacter = ch;
        juce::AudioBuffer<float> b(2, 1024);
        generateSyntheticVocal(b, 48000.0, 260.0f, 0.3f);
        tone.process(b, 1024, tp);
        check(bufferIsClean(b, 4.0f), juce::String("ToneModule character clean #") + juce::String(ch));
    }

    const float mag50 = tone.getMagnitudeDb(50.0f);
    const float mag10k = tone.getMagnitudeDb(10000.0f);
    check(mag50 < -10.0f && mag10k > 2.0f, "ToneModule getMagnitudeDb reflects HPF & high shelf");
}

void testDynamicsSpaceAndFxAcrossRates()
{
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        voxcraft::dsp::DynamicsModule dyn;
        dyn.prepare(sr, 512);
        voxcraft::dsp::DynamicsParams dp;
        dp.active = true;
        dp.compAmount = 65.0f;
        dp.glueAmount = 45.0f;
        dp.tapeAmount = 50.0f;
        dp.exciterAmount = 40.0f;

        for (int c = 0; c < 6; ++c)
        {
            dp.compCharacter = c;
            juce::AudioBuffer<float> b(2, 512);
            generateSyntheticVocal(b, sr, 240.0f, 0.65f);
            dyn.process(b, 512, dp);
            check(bufferIsClean(b, 4.0f), "Dynamics clean at SR/char");
        }
        check(dyn.getCompGrDb() > 0.5f, "Dynamics compressor reports GR");

        // All 14 Reverbs + Delay + Ducking
        voxcraft::dsp::SpaceModule space;
        space.prepare(sr);
        voxcraft::dsp::SpaceParams sp;
        sp.active = true;
        sp.reverbMix = 40.0f;
        sp.reverbTime = 2.5f;
        sp.delayOn = true;
        sp.delayMix = 25.0f;
        sp.delayFeedback = 45.0f;
        sp.spaceDuck = 50.0f;

        for (int r = 0; r < 14; ++r)
        {
            sp.reverbType = r;
            sp.delaySyncDiv = r % 12;
            juce::AudioBuffer<float> b(2, 512);
            generateSyntheticVocal(b, sr, 220.0f, 0.35f);
            space.process(b, 512, sp);
            check(bufferIsClean(b, 4.0f), juce::String("Space reverb clean #") + juce::String(r));
        }

        // Verify tail decays cleanly and never explodes on silence
        juce::AudioBuffer<float> silence(2, 512);
        for (int k = 0; k < 20; ++k)
        {
            silence.clear();
            space.process(silence, 512, sp);
            check(bufferIsClean(silence, 4.0f), "Space tail finite during decay");
        }

        // All 10 FX types pre and post space
        voxcraft::dsp::FxModule fx;
        fx.prepare(sr);
        voxcraft::dsp::FxParams fp;
        fp.active = true;
        fp.fx1Amount = 60.0f;
        fp.fx2Amount = 45.0f;
        for (int f = 1; f <= 10; ++f)
        {
            fp.fx1Type = f;
            fp.fx2Type = 11 - f;
            fp.fx1PostSpace = (f % 2 == 0);
            fp.fx2PostSpace = ! fp.fx1PostSpace;
            juce::AudioBuffer<float> b(2, 512);
            generateSyntheticVocal(b, sr, 220.0f, 0.35f);
            fx.processPreSpace(b, 512, fp);
            fx.processPostSpace(b, 512, fp);
            check(bufferIsClean(b, 4.0f), juce::String("FX slot clean #") + juce::String(f));
        }
    }
}

void testFLStudioVariableBlockSizes()
{
    VoxCraftAudioProcessor proc;
    proc.prepareToPlay(48000.0, 512);

    const std::vector<int> weirdSizes { 1, 3, 17, 64, 128, 256, 333, 512, 777, 1024, 2048, 7, 513 };
    juce::MidiBuffer midi;
    for (int n : weirdSizes)
    {
        juce::AudioBuffer<float> buf(2, n);
        generateSyntheticVocal(buf, 48000.0, 261.63f, 0.4f, 0.08f);
        proc.processBlock(buf, midi);
        check(bufferIsClean(buf, 1.001f), juce::String("FL Studio variable block size clean: ") + juce::String(n));
    }

    // Also test mono-in / mono-out safety
    VoxCraftAudioProcessor monoProc;
    monoProc.setPlayConfigDetails(1, 1, 44100.0, 512);
    monoProc.prepareToPlay(44100.0, 512);
    juce::AudioBuffer<float> monoBuf(1, 333);
    generateSyntheticVocal(monoBuf, 44100.0, 196.0f, 0.35f);
    monoProc.processBlock(monoBuf, midi);
    check(bufferIsClean(monoBuf, 1.001f), "Mono layout variable block clean");
}

void testVocalAnalyzerAndAI()
{
    voxcraft::dsp::PitchDetector det;
    det.prepare(48000.0);
    voxcraft::ai::VocalAnalyzer analyzer;
    analyzer.prepare(48000.0);

    // Push 1.5s of bright/sibilant A minor-ish vocal
    juce::AudioBuffer<float> phrase(1, 48000);
    generateSyntheticVocal(phrase, 48000.0, 220.0f, 0.28f, 0.25f);
    det.pushSamples(phrase.getReadPointer(0), phrase.getNumSamples());
    analyzer.pushAudio(phrase.getReadPointer(0), phrase.getNumSamples(), det);

    const auto prof = analyzer.getProfile();
    check(prof.hasSignal, "VocalAnalyzer detects signal");
    check(prof.sibilancePeakHz > 4000.0f, "VocalAnalyzer detects sibilance peak frequency");
    check(prof.describeForAI().contains("Analyzed vocal duration"), "VocalAnalyzer AI summary formatted");

    VoxCraftAudioProcessor proc;

    // LocalMixEngine Portuguese & English tests
    const auto resDon = voxcraft::ai::LocalMixEngine::process("Quero estilo Don Toliver em F# menor", prof, proc.getAPVTS());
    check(resDon.success && resDon.parameterChanges.count("tune_key") > 0, "LocalMixEngine parses Don Toliver + F# minor");
    check(static_cast<int>(std::round(resDon.parameterChanges.at("tune_key"))) == 6, "F# key index == 6");
    check(static_cast<int>(std::round(resDon.parameterChanges.at("tune_scale"))) == 2, "Minor scale index == 2");

    const auto resPhone = voxcraft::ai::LocalMixEngine::process("phone effect and less reverb", prof, proc.getAPVTS());
    check(resPhone.success && static_cast<int>(std::round(resPhone.parameterChanges.at("fx1_type"))) == 10, "LocalMixEngine activates Phone FX");

    const auto resSib = voxcraft::ai::LocalMixEngine::process("my S's hurt, I hear my breaths", prof, proc.getAPVTS());
    check(resSib.success && resSib.parameterChanges.count("deesser_amount") && resSib.parameterChanges.count("gate_threshold"),
          "LocalMixEngine handles incremental sibilance & breaths fixes");

    // MixPromptBuilder strict schema + parser sanitization
    const auto schema = voxcraft::ai::MixPromptBuilder::buildRootSchema(true);
    const auto schemaStr = juce::JSON::toString(schema, true);
    check(schemaStr.removeCharacters(" \r\n\t").contains("\"additionalProperties\":false"),
          "OpenAI strict schema includes additionalProperties:false");

    const juce::String mockCloudJson = R"json(```json
{
  "reply": "Applied warm Travis Scott mix.",
  "parameters": {
    "tune_retune_speed": 145.0,
    "reverb_type": "Dark Hall",
    "fx1_type": "Widener",
    "fx_on": true,
    "unknown_bad_key": 999
  }
}
```)json";
    const auto parsed = voxcraft::ai::MixPromptBuilder::parseAndSanitizeJson(mockCloudJson, "TestMock");
    check(parsed.success, "MixPromptBuilder parses fenced JSON");
    check(parsed.parameterChanges.count("unknown_bad_key") == 0, "MixPromptBuilder drops invalid parameter keys");
    check(std::abs(parsed.parameterChanges.at("tune_retune_speed") - 100.0f) < 0.01f, "MixPromptBuilder clamps out-of-range values");
    check(static_cast<int>(std::round(parsed.parameterChanges.at("reverb_type"))) == 2, "MixPromptBuilder resolves Dark Hall enum");
}

void testAllPresetsUndoStateAndWavRender()
{
    VoxCraftAudioProcessor proc;
    proc.prepareToPlay(48000.0, 512);

    const auto& factory = proc.getPresetManager().getFactoryPresets();
    check(factory.size() >= 105, juce::String("Factory presets >= 105 (got ") + juce::String(static_cast<int>(factory.size())) + ")");

    juce::MidiBuffer midi;
    for (size_t idx = 0; idx < factory.size(); ++idx)
    {
        proc.applyPreset(factory[idx], false);
        juce::AudioBuffer<float> b(2, 512);
        generateSyntheticVocal(b, 48000.0, 220.0f, 0.35f, 0.1f);
        proc.processBlock(b, midi);
        check(bufferIsClean(b, 1.001f), "Factory preset clean audio: " + factory[idx].name);
    }

    // Undo / Redo + A/B + State Save/Restore
    const auto initialState = voxcraft::presets::PresetManager::captureState(proc.getAPVTS());
    proc.applyPreset(factory[0], true);
    check(proc.getPresetManager().canUndo(), "Undo stack populated after applyPreset");
    juce::String desc;
    check(proc.undoLastChange(desc), "Undo succeeds");
    check(proc.redoLastChange(desc), "Redo succeeds");

    // User Preset save/load/delete roundtrip
    const juce::String tmpPresetName = "__VoxCraftUnitTestTmpPreset__";
    check(proc.getPresetManager().saveUserPreset(tmpPresetName, proc.getAPVTS()), "Save user preset succeeds");
    auto userList = proc.getPresetManager().getUserPresets();
    bool foundTmp = false;
    for (const auto& up : userList)
        if (up.name == tmpPresetName) foundTmp = true;
    check(foundTmp, "User preset appears in list");
    check(proc.getPresetManager().deleteUserPreset(tmpPresetName), "Delete user preset cleans up");

    // State save/restore roundtrip
    juce::MemoryBlock stateBlob;
    proc.getStateInformation(stateBlob);
    check(stateBlob.getSize() > 32, "State serialization non-empty");

    VoxCraftAudioProcessor restored;
    restored.setStateInformation(stateBlob.getData(), static_cast<int>(stateBlob.getSize()));
    check(restored.getCurrentPresetName() == factory[0].name, "Preset name restored via get/setStateInformation");

    // Real WAV render verification (dry vs Don Toliver preset)
    proc.applyPreset(factory[0], false);
    juce::AudioBuffer<float> renderBuf(2, 48000);
    generateSyntheticVocal(renderBuf, 48000.0, 233.08f, 0.38f, 0.15f);
    proc.processBlock(renderBuf, midi);
    check(bufferIsClean(renderBuf, 1.001f), "Full 1-second render non-clipping");
    check(computeRms(renderBuf, 0) > 0.02f, "Full 1-second render has audible vocal signal");

    auto tmpWav = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("voxcraft_test_render.wav");
    tmpWav.deleteFile();
    {
        juce::WavAudioFormat wav;
        if (auto outStream = std::unique_ptr<juce::FileOutputStream>(tmpWav.createOutputStream()))
        {
            if (auto writer = std::unique_ptr<juce::AudioFormatWriter>(
                    wav.createWriterFor(outStream.get(), 48000.0, 2, 24, {}, 0)))
            {
                outStream.release();
                writer->writeFromAudioSampleBuffer(renderBuf, 0, renderBuf.getNumSamples());
            }
        }
    }
    check(tmpWav.existsAsFile() && tmpWav.getSize() > 44, "WAV file rendered cleanly to disk");
    tmpWav.deleteFile();
    juce::ignoreUnused(initialState);
}

void testEditorLifecycle()
{
    VoxCraftAudioProcessor proc;
    proc.prepareToPlay(48000.0, 512);

    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    check(editor != nullptr, "Editor created successfully");
    if (editor)
    {
        editor->setSize(960, 620);
        editor->setSize(1200, 760);
        check(editor->getWidth() == 1200 && editor->getHeight() == 760, "Editor resizes smoothly");
    }
}

} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    testParameters();
    testPitchDetectorAndTune();
    testCleanupModule();
    testToneModule();
    testDynamicsSpaceAndFxAcrossRates();
    testFLStudioVariableBlockSizes();
    testVocalAnalyzerAndAI();
    testAllPresetsUndoStateAndWavRender();
    testEditorLifecycle();

    std::cout << "VoxCraftTests Summary: " << gPassed << " passed, " << gFailed << " failed." << std::endl;
    return (gFailed == 0) ? 0 : 1;
}
