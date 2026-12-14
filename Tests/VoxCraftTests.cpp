#include "Parameters.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <iostream>
#include <limits>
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

bool hasNoMojibake(const juce::String& s)
{
    const char* raw = s.toRawUTF8();
    if (! juce::CharPointer_UTF8::isValidString(raw, std::numeric_limits<int>::max()))
        return false;
    // Detect U+FFFD replacement character or common double-encoded UTF-8 mojibake sequences
    if (s.contains(juce::String::fromUTF8("\xef\xbf\xbd"))) return false;
    if (s.contains(juce::String::fromUTF8("\xc3\xa2\xe2\x82\xac"))) return false; // â€” / â€¢
    if (s.contains(juce::String::fromUTF8("\xc3\x83\xc2"))) return false;         // Ã§ / Ã£ / Ã© / Ã³
    if (s.contains(juce::String::fromUTF8("\xc3\x83\xe2\x80"))) return false;     // Ã‡ / Ãƒ uppercase mojibake
    if (s.contains(juce::String::fromUTF8("\xc3\x83\xc5"))) return false;
    return true;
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

void generateSyntheticVocal(juce::AudioBuffer<float>& buf, double sr, float f0Hz, float amp, float sibilanceAmp = 0.0f, float phaseOffsetSec = 0.0f)
{
    const int n = buf.getNumSamples();
    std::mt19937 rng(42);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);

    float lpPrev = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float t = phaseOffsetSec + static_cast<float>(i) / static_cast<float>(sr);
        float v = 0.0f;
        for (int h = 1; h <= 5; ++h)
            v += (1.0f / static_cast<float>(h)) * std::sin(2.0f * 3.14159265f * f0Hz * static_cast<float>(h) * t);
        v *= 0.45f * amp;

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
    check(specs.size() == 54, "Expected exactly 54 parameters");

    VoxCraftAudioProcessor proc;
    for (const auto& s : specs)
        check(proc.getAPVTS().getRawParameterValue(s.id) != nullptr, juce::String("APVTS param exists: ") + s.id);
}

void testPitchDetectorAndTune()
{
    // Test 75 Hz (low male voice), 220 Hz, and 440 Hz
    for (float testHz : { 75.0f, 220.0f, 440.0f })
    {
        voxcraft::dsp::PitchDetector det;
        det.prepare(48000.0);
        juce::AudioBuffer<float> buf(1, 8192);
        generateSyntheticVocal(buf, 48000.0, testHz, 0.35f);
        det.pushSamples(buf.getReadPointer(0), buf.getNumSamples());
        const auto est = det.getEstimate();
        check(est.voiced, juce::String("PitchDetector detects voiced ") + juce::String(testHz, 0) + " Hz tone");
        check(std::abs(est.frequencyHz - testHz) < 3.0f,
              juce::String("PitchDetector accuracy within 3 Hz at ") + juce::String(testHz, 0) + " Hz");
    }

    // Scale hysteresis
    float lastSnapped = 60.0f;
    const float h1 = voxcraft::dsp::PitchDetector::snapMidiToScaleWithHysteresis(60.55f, 0, 1, lastSnapped, 0.18f);
    check(std::abs(h1 - 60.0f) < 0.01f, "Scale hysteresis resists slight midpoint chatter");
    const float h2 = voxcraft::dsp::PitchDetector::snapMidiToScaleWithHysteresis(61.50f, 0, 1, lastSnapped, 0.18f);
    check(std::abs(h2 - 62.0f) < 0.01f, "Scale hysteresis snaps cleanly to next scale note");

    // TuneModule Live Pitch-Sync & Studio accuracy: pull slightly flat 214 Hz vocal toward A3 (220 Hz)
    voxcraft::dsp::TuneModule tune;
    tune.prepare(48000.0, 512);
    check(tune.getLatencySamples(false, 0) == 0, "Bypassed Tune latency is 0");
    check(tune.getLatencySamples(true, 0) > 0, "Live Tune latency > 0");
    check(tune.getLatencySamples(true, 1) > tune.getLatencySamples(true, 0), "Studio latency > Live latency");

    for (int mode : { 0, 1 })
    {
        tune.reset();
        voxcraft::dsp::TuneParams tp;
        tp.active = true;
        tp.mode = mode;
        tp.keyIndex = 9;   // A
        tp.scaleIndex = 1; // Major (A3 = 220 Hz exact target!)
        tp.retuneSpeed = 100.0f;

        voxcraft::dsp::PitchDetector outDet;
        outDet.prepare(48000.0);

        juce::AudioBuffer<float> stereo(2, 512);
        for (int b = 0; b < 45; ++b)
        {
            generateSyntheticVocal(stereo, 48000.0, 214.0f, 0.35f, 0.0f, static_cast<float>(b * 512) / 48000.0f);
            tune.process(stereo, 512, tp);
            check(bufferIsClean(stereo, 4.0f), juce::String("TuneModule clean mode=") + juce::String(mode));
            if (b >= 20)
                outDet.pushSamples(stereo.getReadPointer(0), 512);
        }

        const auto outEst = outDet.getEstimate();
        check(outEst.voiced && outEst.frequencyHz > 217.5f && outEst.frequencyHz < 222.5f,
              juce::String("TuneModule pulls 214Hz toward 220Hz cleanly in mode=") + juce::String(mode)
              + " (got " + juce::String(outEst.frequencyHz, 1) + "Hz)");
    }

    // Octave bend stability
    voxcraft::dsp::TuneParams bp;
    bp.active = true;
    bp.mode = 0;
    bp.retuneSpeed = 90.0f;
    bp.bendOctave = 0;
    bp.bendMix = 35.0f;
    juce::AudioBuffer<float> bendBuf(2, 512);
    generateSyntheticVocal(bendBuf, 48000.0, 233.0f, 0.3f);
    tune.process(bendBuf, 512, bp);
    check(bufferIsClean(bendBuf, 4.0f), "TuneModule Live + Bend buffer clean");
}

void testMasterBypassAutoGainAndPan()
{
    VoxCraftAudioProcessor proc;
    proc.prepareToPlay(48000.0, 512);
    auto& apvts = proc.getAPVTS();

    auto setP = [&](const char* id, float val)
    {
        if (auto* p = apvts.getParameter(id))
            p->setValueNotifyingHost(p->convertTo0to1(val));
    };

    // 1. Single-Ear Left Pan Test
    setP(voxcraft::params::ids::autoGain, 0.0f);
    setP(voxcraft::params::ids::spaceOn, 0.0f);
    setP(voxcraft::params::ids::fxOn, 0.0f);
    setP(voxcraft::params::ids::globalPan, -100.0f);

    juce::MidiBuffer midi;
    juce::AudioBuffer<float> panBuf(2, 512);
    for (int b = 0; b < 6; ++b)
    {
        generateSyntheticVocal(panBuf, 48000.0, 220.0f, 0.30f);
        proc.processBlock(panBuf, midi);
    }
    check(computeRms(panBuf, 0) > 0.05f && computeRms(panBuf, 1) < 1e-4f, "Global Pan -100% outputs Left ear only");

    // 2. Single-Ear Right Pan Test
    setP(voxcraft::params::ids::globalPan, 100.0f);
    for (int b = 0; b < 6; ++b)
    {
        generateSyntheticVocal(panBuf, 48000.0, 220.0f, 0.30f);
        proc.processBlock(panBuf, midi);
    }
    check(computeRms(panBuf, 1) > 0.05f && computeRms(panBuf, 0) < 1e-4f, "Global Pan +100% outputs Right ear only");

    // 3. Master Bypass overrides Hard Pan + Distortion + Space back to centered aligned dry
    setP(voxcraft::params::ids::fxOn, 1.0f);
    setP(voxcraft::params::ids::fx1Type, 6.0f);
    setP(voxcraft::params::ids::fx1Amount, 80.0f);
    setP(voxcraft::params::ids::masterBypass, 1.0f);
    for (int b = 0; b < 6; ++b)
    {
        generateSyntheticVocal(panBuf, 48000.0, 220.0f, 0.30f);
        proc.processBlock(panBuf, midi);
    }
    check(bufferIsClean(panBuf, 1.001f), "Master Bypass audio clean");
    check(computeRms(panBuf, 0) > 0.05f && std::abs(computeRms(panBuf, 0) - computeRms(panBuf, 1)) < 0.002f,
          "Master Bypass restores centered stereo dry signal");

    // 4. Smart Auto-Gain raises quiet vocal (-32 dBFS) AND keeps pure silence strictly 0.0f
    VoxCraftAudioProcessor agProc;
    agProc.prepareToPlay(48000.0, 512);
    if (auto* p = agProc.getAPVTS().getParameter(voxcraft::params::ids::autoGain))
        p->setValueNotifyingHost(1.0f);

    juce::AudioBuffer<float> quietBuf(2, 512);
    for (int b = 0; b < 30; ++b)
    {
        generateSyntheticVocal(quietBuf, 48000.0, 220.0f, 0.025f); // quiet mic
        agProc.processBlock(quietBuf, midi);
    }
    check(agProc.getVocalChain().getAutoInGainDb() > 2.0f, "Auto-Gain boosts quiet active vocal toward -18 dBFS");

    juce::AudioBuffer<float> silBuf(2, 512);
    silBuf.clear();
    agProc.getVocalChain().reset();
    agProc.processBlock(silBuf, midi);
    check(computeRms(silBuf, 0) < 1e-6f, "Auto-Gain never amplifies pure silence / digital noise floor");
}

void testCleanupModule()
{
    voxcraft::dsp::CleanupModule clean;
    clean.prepare(48000.0);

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

    clean.reset();
    cp.deesserAmount = 0.0f;
    cp.gateThreshold = -35.0f;
    cp.gateAmount = 95.0f;
    cp.gateRelease = 40.0f;

    juce::AudioBuffer<float> quiet(2, 8192);
    generateSyntheticVocal(quiet, 48000.0, 220.0f, 0.002f);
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

    juce::AudioBuffer<float> rumble(2, 4096);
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

        juce::AudioBuffer<float> silence(2, 512);
        for (int k = 0; k < 20; ++k)
        {
            silence.clear();
            space.process(silence, 512, sp);
            check(bufferIsClean(silence, 4.0f), "Space tail finite during decay");
        }

        voxcraft::dsp::FxModule fx;
        fx.prepare(sr);
        voxcraft::dsp::FxParams fp;
        fp.active = true;
        fp.fx1Amount = 80.0f;
        fp.fx2Amount = 50.0f;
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

    VoxCraftAudioProcessor monoProc;
    monoProc.setPlayConfigDetails(1, 1, 44100.0, 512);
    monoProc.prepareToPlay(44100.0, 512);
    juce::AudioBuffer<float> monoBuf(1, 333);
    generateSyntheticVocal(monoBuf, 44100.0, 196.0f, 0.35f);
    monoProc.processBlock(monoBuf, midi);
    check(bufferIsClean(monoBuf, 1.001f), "Mono layout variable block clean");
}

void testGuidedScanAndOfflineAI()
{
    voxcraft::dsp::PitchDetector det;
    det.prepare(48000.0);
    voxcraft::ai::VocalAnalyzer analyzer;
    analyzer.prepare(48000.0);

    // 1. Guided Scan ignores silence, completes strictly after target active seconds
    analyzer.startGuidedScan(1.5f);
    juce::AudioBuffer<float> silence(1, 48000);
    silence.clear();
    analyzer.pushAudio(silence.getReadPointer(0), 48000, det);
    check(analyzer.getScanState() == voxcraft::ai::ScanState::Scanning && analyzer.getScanProgress01() < 0.05f,
          "Guided Scan pauses timer during silence");

    juce::AudioBuffer<float> phrase(1, 48000 * 2);
    generateSyntheticVocal(phrase, 48000.0, 220.0f, 0.28f, 0.25f);
    det.pushSamples(phrase.getReadPointer(0), phrase.getNumSamples());
    analyzer.pushAudio(phrase.getReadPointer(0), phrase.getNumSamples(), det);

    const auto prof = analyzer.getProfile();
    check(prof.hasSignal, "VocalAnalyzer detects signal");
    check(prof.scanState == voxcraft::ai::ScanState::Complete, "Guided Scan transitions cleanly to Complete");
    check(prof.scanProgress01 >= 0.99f, "Guided Scan progress == 1.0f");
    check(prof.sibilancePeakHz > 4000.0f, "VocalAnalyzer detects sibilance peak frequency");
    check(prof.describeForAI().contains("Analyzed vocal duration"), "VocalAnalyzer AI summary formatted");
    check(hasNoMojibake(prof.registerLabel), "VocalAnalyzer register label valid UTF-8");

    VoxCraftAudioProcessor proc;

    // 2. Test requested artists & eras
    const auto x16 = voxcraft::ai::LocalMixEngine::process("XXXTENTACION 2016 look at me", prof, proc.getAPVTS());
    const auto x17 = voxcraft::ai::LocalMixEngine::process("XXXTENTACION 2017 sad", prof, proc.getAPVTS());
    const auto x18 = voxcraft::ai::LocalMixEngine::process("XXXTENTACION 2018 moonlight", prof, proc.getAPVTS());
    check(x16.success && static_cast<int>(std::round(x16.parameterChanges.at("fx1_type"))) == 6, "XXX 2016 uses Distortion");
    check(x17.success && static_cast<int>(std::round(x17.parameterChanges.at("fx1_type"))) == 9, "XXX 2017 uses Lo-Fi Tape");
    check(x18.success && x18.parameterChanges.at("tune_retune_speed") > 55.0f, "XXX 2018 uses melodic tune");
    check(x16.suggestedPresetName != x17.suggestedPresetName && x17.suggestedPresetName != x18.suggestedPresetName,
          "XXXTENTACION eras produce distinct temporary preset names");

    const auto chris = voxcraft::ai::LocalMixEngine::process("Chis Grey let the world burn", prof, proc.getAPVTS());
    check(chris.success && chris.suggestedPresetName.contains("Chris Grey"), "Matches Chis Grey typo to Chris Grey");

    const auto alex = voxcraft::ai::LocalMixEngine::process("Alex Warren ordinary", prof, proc.getAPVTS());
    const auto faouzia = voxcraft::ai::LocalMixEngine::process("Faouzia tears of gold", prof, proc.getAPVTS());
    check(alex.success && faouzia.success, "Alex Warren & Faouzia matched offline");

    // 3. Test Spatial Single-Ear & Portuguese requests + zero mojibake
    const auto leftEar = voxcraft::ai::LocalMixEngine::process(voxcraft::u8("S\xc3\xb3 no ouvido esquerdo"), prof, proc.getAPVTS());
    check(leftEar.success && leftEar.parameterChanges.at("global_pan") < -95.0f && hasNoMojibake(leftEar.replyText),
          "Left ear only panned -100% with valid UTF-8");

    const auto rightEar = voxcraft::ai::LocalMixEngine::process(voxcraft::u8("S\xc3\xb3 no ouvido direito"), prof, proc.getAPVTS());
    check(rightEar.success && rightEar.parameterChanges.at("global_pan") > 95.0f && hasNoMojibake(rightEar.replyText),
          "Right ear only panned +100% with valid UTF-8");

    const auto bgv = voxcraft::ai::LocalMixEngine::process("Background vocals cama larga e harmonia", prof, proc.getAPVTS());
    check(bgv.success && bgv.parameterChanges.at("eq_mid_gain") < -2.0f, "Background vocals scoops lead presence pocket");

    // 4. Key/Scale + artist + modifier stacking
    const auto stacked = voxcraft::ai::LocalMixEngine::process("Quero estilo Don Toliver em F# menor mais brilhante menos reverb", prof, proc.getAPVTS());
    check(stacked.success && stacked.parameterChanges.count("tune_key") > 0, "LocalMixEngine parses stacked Don Toliver + F# minor + modifiers");
    check(static_cast<int>(std::round(stacked.parameterChanges.at("tune_key"))) == 6, "F# key index == 6");
    check(static_cast<int>(std::round(stacked.parameterChanges.at("tune_scale"))) == 2, "Minor scale index == 2");
    check(hasNoMojibake(stacked.replyText), "Offline Portuguese reply has zero mojibake");

    const auto resPhone = voxcraft::ai::LocalMixEngine::process("phone effect and less reverb", prof, proc.getAPVTS());
    check(resPhone.success && static_cast<int>(std::round(resPhone.parameterChanges.at("fx1_type"))) == 10, "LocalMixEngine activates Phone FX");

    // 5. MixPromptBuilder strict schema + parser sanitization
    const auto schema = voxcraft::ai::MixPromptBuilder::buildRootSchema(true);
    const auto schemaStr = juce::JSON::toString(schema, true);
    check(schemaStr.removeCharacters(" \r\n\t").contains("\"additionalProperties\":false"),
          "OpenAI strict schema includes additionalProperties:false");
    check(hasNoMojibake(voxcraft::ai::MixPromptBuilder::buildSystemPrompt()), "System prompt clean UTF-8");

    const juce::String mockCloudJson = R"json(```json
{
  "preset_name": "AI: Travis Utopia",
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
    check(parsed.suggestedPresetName == "AI: Travis Utopia", "MixPromptBuilder reads preset_name");
    check(parsed.parameterChanges.count("unknown_bad_key") == 0, "MixPromptBuilder drops invalid parameter keys");
    check(std::abs(parsed.parameterChanges.at("tune_retune_speed") - 100.0f) < 0.01f, "MixPromptBuilder clamps out-of-range values");
    check(static_cast<int>(std::round(parsed.parameterChanges.at("reverb_type"))) == 2, "MixPromptBuilder resolves Dark Hall enum");
}

void testAllPresetsTempNameStateAndWavRender()
{
    VoxCraftAudioProcessor proc;
    proc.prepareToPlay(48000.0, 512);

    const auto& factory = proc.getPresetManager().getFactoryPresets();
    check(factory.size() >= 140, juce::String("Factory presets >= 140 (got ") + juce::String(static_cast<int>(factory.size())) + ")");

    juce::MidiBuffer midi;
    for (size_t idx = 0; idx < factory.size(); ++idx)
    {
        check(hasNoMojibake(factory[idx].name) && hasNoMojibake(factory[idx].category),
              "Factory preset UTF-8 clean: " + factory[idx].name);
        proc.applyPreset(factory[idx], false);
        juce::AudioBuffer<float> b(2, 512);
        generateSyntheticVocal(b, 48000.0, 220.0f, 0.35f, 0.1f);
        proc.processBlock(b, midi);
        check(bufferIsClean(b, 1.001f), "Factory preset clean audio: " + factory[idx].name);
    }

    // Undo / Redo + Temporary AI Preset State Round-Trip
    proc.setTemporaryAIPresetName("AI: Chris Grey");
    check(proc.isTemporaryAIPreset() && proc.getCurrentPresetName() == "AI: Chris Grey", "Temporary AI preset set cleanly");

    juce::MemoryBlock stateBlob;
    proc.getStateInformation(stateBlob);
    check(stateBlob.getSize() > 32, "State serialization non-empty");

    VoxCraftAudioProcessor restored;
    restored.setStateInformation(stateBlob.getData(), static_cast<int>(stateBlob.getSize()));
    check(restored.isTemporaryAIPreset() && restored.getCurrentPresetName() == "AI: Chris Grey",
          "Temporary AI preset name & flag preserved via get/setStateInformation");

    restored.applyPreset(factory[0], true);
    check(! restored.isTemporaryAIPreset() && restored.getCurrentPresetName() == factory[0].name,
          "Applying factory preset clears temporary AI preset flag");

    check(restored.getPresetManager().canUndo(), "Undo stack populated after applyPreset");
    juce::String desc;
    check(restored.undoLastChange(desc), "Undo succeeds");
    check(restored.redoLastChange(desc), "Redo succeeds");

    // User Preset save/load/delete roundtrip
    const juce::String tmpPresetName = "__VoxCraftUnitTestTmpPreset__";
    check(proc.getPresetManager().saveUserPreset(tmpPresetName, proc.getAPVTS()), "Save user preset succeeds");
    auto userList = proc.getPresetManager().getUserPresets();
    bool foundTmp = false;
    for (const auto& up : userList)
        if (up.name == tmpPresetName) foundTmp = true;
    check(foundTmp, "User preset appears in list");
    check(proc.getPresetManager().deleteUserPreset(tmpPresetName), "Delete user preset cleans up");

    // Real WAV render verification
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
        editor->setSize(1240, 780);
        check(editor->getWidth() == 1240 && editor->getHeight() == 780, "Editor resizes smoothly");
    }
}

} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    testParameters();
    testPitchDetectorAndTune();
    testMasterBypassAutoGainAndPan();
    testCleanupModule();
    testToneModule();
    testDynamicsSpaceAndFxAcrossRates();
    testFLStudioVariableBlockSizes();
    testGuidedScanAndOfflineAI();
    testAllPresetsTempNameStateAndWavRender();
    testEditorLifecycle();

    std::cout << "VoxCraftTests Summary: " << gPassed << " passed, " << gFailed << " failed." << std::endl;
    return (gFailed == 0) ? 0 : 1;
}
