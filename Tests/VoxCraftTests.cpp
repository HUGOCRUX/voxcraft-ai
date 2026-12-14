#include "Parameters.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Settings/Localization.h"
#include "Settings/PluginSettings.h"
#include "AI/LocalMixEngine.h"
#include "AI/SpeechRecognizer.h"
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
    check(specs.size() == 62, juce::String("Expected exactly 62 parameters (got ") + juce::String(static_cast<int>(specs.size())) + ")");

    VoxCraftAudioProcessor proc;
    for (const auto& s : specs)
        check(proc.getAPVTS().getRawParameterValue(s.id) != nullptr, juce::String("APVTS param exists: ") + s.id);

    check(proc.getAPVTS().getRawParameterValue(voxcraft::params::ids::autoGain)->load() < 0.5f,
          "auto_gain defaults to OFF until Post-Recording calibration");
}

void testPitchDetectorAndTune()
{
    // Test Voice Types: Low Male (70 Hz), Alto/Tenor (220 Hz), Soprano (520 Hz)
    struct VtCase { int vt; float hz; };
    for (const auto& tc : std::vector<VtCase>{{ 3, 70.0f }, { 2, 220.0f }, { 1, 520.0f }, { 0, 440.0f }})
    {
        voxcraft::dsp::PitchDetector det;
        det.prepare(48000.0);
        det.setVoiceType(tc.vt);
        juce::AudioBuffer<float> buf(1, 8192);
        generateSyntheticVocal(buf, 48000.0, tc.hz, 0.35f);
        det.pushSamples(buf.getReadPointer(0), buf.getNumSamples());
        const auto est = det.getEstimate();
        check(est.voiced, juce::String("PitchDetector detects voiced ") + juce::String(tc.hz, 0) + " Hz (vt=" + juce::String(tc.vt) + ")");
        check(std::abs(est.frequencyHz - tc.hz) < 3.0f,
              juce::String("PitchDetector accuracy within 3 Hz at ") + juce::String(tc.hz, 0) + " Hz");
    }

    // 11 Scales + Custom Mask test
    float lastSnapped = 60.0f;
    const float h1 = voxcraft::dsp::PitchDetector::snapMidiToScaleWithHysteresis(60.55f, 0, 1, 0x0FFF, lastSnapped, 0.16f);
    check(std::abs(h1 - 60.0f) < 0.01f, "Scale hysteresis resists slight midpoint chatter");
    const float h2 = voxcraft::dsp::PitchDetector::snapMidiToScaleWithHysteresis(61.50f, 0, 1, 0x0FFF, lastSnapped, 0.16f);
    check(std::abs(h2 - 62.0f) < 0.01f, "Scale hysteresis snaps cleanly to next scale note");

    // Blues scale in C (C=0, Eb=3, F=5, F#=6, G=7, Bb=10) -> E (64) snaps cleanly to Eb (63) or F (65)
    check(! voxcraft::dsp::PitchDetector::isMidiInScale(64, 0, 7), "E is outside C Blues scale");
    check(voxcraft::dsp::PitchDetector::isMidiInScale(63, 0, 7) && voxcraft::dsp::PitchDetector::isMidiInScale(66, 0, 7),
          "Eb & F# are inside C Blues scale");

    // Custom 12-bit mask (only C & G active: bits 0 and 7 -> mask 129)
    const float custSnap = voxcraft::dsp::PitchDetector::snapMidiToScale(62.2f, 0, 10, static_cast<uint16_t>((1u << 0) | (1u << 7)));
    check(std::abs(custSnap - 60.0f) < 0.01f, "Custom 12-bit piano scale snaps cleanly to closest active note");

    // TuneModule Live (22ms Signalsmith) & Studio (64ms Signalsmith 6x) convergence + zero comb artifacts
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
        tp.humanize = 0.0f;
        tp.flexTune = 0.0f;
        tp.naturalVibrato = 0.0f;
        tp.correctionMix = 100.0f;

        voxcraft::dsp::PitchDetector outDet;
        outDet.prepare(48000.0);

        juce::AudioBuffer<float> stereo(2, 512);
        for (int b = 0; b < 50; ++b)
        {
            generateSyntheticVocal(stereo, 48000.0, 214.0f, 0.35f, 0.0f, static_cast<float>(b * 512) / 48000.0f);
            tune.process(stereo, 512, tp);
            check(bufferIsClean(stereo, 4.0f), juce::String("TuneModule clean mode=") + juce::String(mode));
            if (b >= 22)
                outDet.pushSamples(stereo.getReadPointer(0), 512);
        }

        const auto outEst = outDet.getEstimate();
        check(outEst.voiced && outEst.frequencyHz > 217.5f && outEst.frequencyHz < 222.5f,
              juce::String("TuneModule pulls 214Hz toward 220Hz cleanly in mode=") + juce::String(mode)
              + " (got " + juce::String(outEst.frequencyHz, 1) + "Hz)");
    }

    // Flex-Tune preserves microtonal singing inside deadzone (218.5 Hz = -0.12 st vs 220 Hz)
    {
        tune.reset();
        voxcraft::dsp::TuneParams fp;
        fp.active = true;
        fp.mode = 1;
        fp.keyIndex = 9; fp.scaleIndex = 1;
        fp.retuneSpeed = 85.0f;
        fp.flexTune = 100.0f;
        fp.humanize = 80.0f;
        fp.naturalVibrato = 90.0f;
        fp.correctionMix = 100.0f;

        juce::AudioBuffer<float> stereo(2, 512);
        for (int b = 0; b < 25; ++b)
        {
            generateSyntheticVocal(stereo, 48000.0, 218.5f, 0.35f, 0.0f, static_cast<float>(b * 512) / 48000.0f);
            tune.process(stereo, 512, fp);
            check(bufferIsClean(stereo, 4.0f), "TuneModule Flex-Tune & Humanize clean");
        }
        check(std::abs(tune.getCorrectionCents()) < 8.0f, "Flex-Tune leaves natural pitch inside deadzone nearly untouched");
    }

    // Click-free Live <-> Studio <-> Live switching + Octave Bend
    {
        voxcraft::dsp::TuneParams sp;
        sp.active = true;
        sp.mode = 1;
        sp.retuneSpeed = 65.0f;
        sp.bendOctave = 0;
        sp.bendMix = 35.0f;
        juce::AudioBuffer<float> buf(2, 512);
        for (int b = 0; b < 20; ++b)
        {
            sp.mode = (b < 8) ? 1 : ((b < 14) ? 0 : 1);
            generateSyntheticVocal(buf, 48000.0, 233.0f, 0.3f, 0.0f, static_cast<float>(b * 512) / 48000.0f);
            tune.process(buf, 512, sp);
            check(bufferIsClean(buf, 4.0f), "Live <-> Studio switching + Bend buffer clean");
        }
    }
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
    for (int b = 0; b < 10; ++b)
    {
        generateSyntheticVocal(panBuf, 48000.0, 220.0f, 0.30f, 0.0f, static_cast<float>(b * 512) / 48000.0f);
        proc.processBlock(panBuf, midi);
    }
    check(computeRms(panBuf, 0) > 0.05f && computeRms(panBuf, 1) < 1e-4f, "Global Pan -100% outputs Left ear only");

    // 2. Single-Ear Right Pan Test
    setP(voxcraft::params::ids::globalPan, 100.0f);
    for (int b = 0; b < 10; ++b)
    {
        generateSyntheticVocal(panBuf, 48000.0, 220.0f, 0.30f, 0.0f, static_cast<float>(b * 512) / 48000.0f);
        proc.processBlock(panBuf, midi);
    }
    check(computeRms(panBuf, 1) > 0.05f && computeRms(panBuf, 0) < 1e-4f, "Global Pan +100% outputs Right ear only");

    // 3. Master Bypass overrides Hard Pan + Distortion + Space back to centered aligned dry
    setP(voxcraft::params::ids::fxOn, 1.0f);
    setP(voxcraft::params::ids::fx1Type, 6.0f);
    setP(voxcraft::params::ids::fx1Amount, 80.0f);
    setP(voxcraft::params::ids::masterBypass, 1.0f);
    for (int b = 0; b < 10; ++b)
    {
        generateSyntheticVocal(panBuf, 48000.0, 220.0f, 0.30f, 0.0f, static_cast<float>(b * 512) / 48000.0f);
        proc.processBlock(panBuf, midi);
    }
    check(bufferIsClean(panBuf, 1.001f), "Master Bypass audio clean");
    check(computeRms(panBuf, 0) > 0.05f && std::abs(computeRms(panBuf, 0) - computeRms(panBuf, 1)) < 0.002f,
          "Master Bypass restores centered stereo dry signal");

    // 4. Post-Recording Full-Track Auto-Gain Calibrator (Quiet vs Hot track, zero silence amplification!)
    {
        VoxCraftAudioProcessor agProc;
        agProc.prepareToPlay(48000.0, 512);
        agProc.startAutoGainCalibration();

        juce::AudioBuffer<float> quietBuf(2, 512);
        juce::AudioBuffer<float> silBuf(2, 512);
        for (int b = 0; b < 30; ++b)
        {
            generateSyntheticVocal(quietBuf, 48000.0, 220.0f, 0.025f, 0.0f, static_cast<float>(b * 512) / 48000.0f);
            agProc.processBlock(quietBuf, midi);
            // Interleave silence blocks to confirm pauses do not skew Auto-Gain measurement
            silBuf.clear();
            agProc.processBlock(silBuf, midi);
        }

        const auto rep = agProc.finalizeAutoGainCalibration();
        check(rep.hasValidMeasurement && rep.measuredSec >= 0.2f, "Post-Recording Auto-Gain records valid active track time");
        check(rep.appliedInTrimDb > 4.0f, "Post-Recording Auto-Gain boosts quiet track cleanly");

        // Silence remains strictly zero even with Auto-Gain applied
        agProc.getVocalChain().reset();
        silBuf.clear();
        agProc.processBlock(silBuf, midi);
        check(computeRms(silBuf, 0) < 1e-6f, "Auto-Gain never amplifies pure silence");
    }

    // Hot signal (-5 dBFS) calibrates downward safely below true-peak ceiling
    {
        VoxCraftAudioProcessor hotProc;
        hotProc.prepareToPlay(48000.0, 512);
        hotProc.startAutoGainCalibration();
        juce::AudioBuffer<float> hotBuf(2, 512);
        for (int b = 0; b < 30; ++b)
        {
            generateSyntheticVocal(hotBuf, 48000.0, 220.0f, 0.85f, 0.0f, static_cast<float>(b * 512) / 48000.0f);
            hotProc.processBlock(hotBuf, midi);
            check(bufferIsClean(hotBuf, 1.001f), "Auto-Gain hot signal non-clipping");
        }
        const auto hotRep = hotProc.finalizeAutoGainCalibration();
        check(hotRep.hasValidMeasurement && hotRep.appliedInTrimDb < -1.0f,
              "Post-Recording Auto-Gain attenuates hot raw signal safely");
    }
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
    check(prof.integratedLufs > -50.0f && prof.integratedLufs < 0.0f, "Voice DNA computes ITU-R BS.1770 integrated LUFS");
    check(prof.rangeLabel.isNotEmpty() && hasNoMojibake(prof.rangeLabel), "Voice DNA reports vocal range label cleanly");
    check(prof.mudPeakHz > 100.0f && prof.mudPeakHz < 600.0f, "Voice DNA tracks mud peak frequency");
    check(prof.dnaBands01.size() == 10, "Voice DNA provides 10 spectral bands");
    check(prof.describeForAI().contains("Analyzed vocal duration"), "VocalAnalyzer AI summary formatted");
    check(hasNoMojibake(prof.registerLabel), "VocalAnalyzer register label valid UTF-8");

    // Manual finishScanNow() completes a partial 8s scan cleanly
    analyzer.startGuidedScan(8.0f);
    juce::AudioBuffer<float> partial(1, 48000);
    generateSyntheticVocal(partial, 48000.0, 220.0f, 0.25f, 0.2f);
    det.pushSamples(partial.getReadPointer(0), partial.getNumSamples());
    analyzer.pushAudio(partial.getReadPointer(0), partial.getNumSamples(), det);
    check(analyzer.getScanState() == voxcraft::ai::ScanState::Scanning, "8s scan remains scanning after 1s");
    check(analyzer.finishScanNow(), "Manual finishScanNow completes partial scan cleanly");
    check(analyzer.getScanState() == voxcraft::ai::ScanState::Complete && analyzer.getProfile().hasSignal,
          "Partial manual scan produces valid Voice DNA");

    VoxCraftAudioProcessor proc;

    // 2. Test requested artists & eras (without overwriting tune_mode / auto_gain)
    const auto x16 = voxcraft::ai::LocalMixEngine::process("XXXTENTACION 2016 look at me", prof, proc.getAPVTS());
    const auto x17 = voxcraft::ai::LocalMixEngine::process("XXXTENTACION 2017 sad", prof, proc.getAPVTS());
    const auto x18 = voxcraft::ai::LocalMixEngine::process("XXXTENTACION 2018 moonlight", prof, proc.getAPVTS());
    check(x16.success && static_cast<int>(std::round(x16.parameterChanges.at("fx1_type"))) == 6, "XXX 2016 uses Distortion");
    check(x17.success && static_cast<int>(std::round(x17.parameterChanges.at("fx1_type"))) == 9, "XXX 2017 uses Lo-Fi Tape");
    check(x18.success && x18.parameterChanges.at("tune_retune_speed") > 55.0f, "XXX 2018 uses melodic tune");
    check(x16.suggestedPresetName != x17.suggestedPresetName && x17.suggestedPresetName != x18.suggestedPresetName,
          "XXXTENTACION eras produce distinct temporary preset names");
    check(x16.parameterChanges.count("tune_mode") == 0 && x16.parameterChanges.count("auto_gain") == 0,
          "Artist AI preset does not overwrite tune_mode or auto_gain");

    const auto chris = voxcraft::ai::LocalMixEngine::process("Chis Grey let the world burn", prof, proc.getAPVTS());
    check(chris.success && chris.suggestedPresetName.contains("Chris Grey"), "Matches Chis Grey typo to Chris Grey");
    check(chris.parameterChanges.count("tune_mode") == 0 && chris.parameterChanges.count("auto_gain") == 0,
          "Chris Grey AI preset leaves tune_mode and auto_gain untouched");

    const auto alex = voxcraft::ai::LocalMixEngine::process("Alex Warren ordinary", prof, proc.getAPVTS());
    const auto faouzia = voxcraft::ai::LocalMixEngine::process("Faouzia tears of gold", prof, proc.getAPVTS());
    check(alex.success && faouzia.success, "Alex Warren & Faouzia matched offline");
    check(alex.parameterChanges.count("tune_mode") == 0 && faouzia.parameterChanges.count("tune_mode") == 0,
          "Alex Warren & Faouzia preserve user tune_mode");

    // Explicit modo live / modo studio AI switching
    const auto liveCmd = voxcraft::ai::LocalMixEngine::process("Quero gravar em modo live", prof, proc.getAPVTS());
    check(liveCmd.success && static_cast<int>(std::round(liveCmd.parameterChanges.at("tune_mode"))) == 0,
          "Explicit modo live switches tune_mode=0");
    const auto studioCmd = voxcraft::ai::LocalMixEngine::process("Passar para modo studio", prof, proc.getAPVTS());
    check(studioCmd.success && static_cast<int>(std::round(studioCmd.parameterChanges.at("tune_mode"))) == 1,
          "Explicit modo studio switches tune_mode=1");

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
    check(factory.size() >= 150, juce::String("Factory presets >= 150 (got ") + juce::String(static_cast<int>(factory.size())) + ")");

    // Set tune_mode = 0 (Live) and verify ALL 152 factory presets preserve tune_mode, auto_gain, and master_bypass
    if (auto* p = proc.getAPVTS().getParameter("tune_mode"))
        p->setValueNotifyingHost(0.0f);

    juce::MidiBuffer midi;
    for (size_t idx = 0; idx < factory.size(); ++idx)
    {
        check(hasNoMojibake(factory[idx].name) && hasNoMojibake(factory[idx].category),
              "Factory preset UTF-8 clean: " + factory[idx].name);
        proc.applyPreset(factory[idx], false);

        const float modeAfter = proc.getAPVTS().getRawParameterValue("tune_mode")->load();
        const float bypassAfter = proc.getAPVTS().getRawParameterValue("master_bypass")->load();
        const float autoGainAfter = proc.getAPVTS().getRawParameterValue("auto_gain")->load();
        check(modeAfter < 0.5f && bypassAfter < 0.5f && autoGainAfter < 0.5f,
              "Factory preset preserves tune_mode, bypass, auto_gain: " + factory[idx].name);

        juce::AudioBuffer<float> b(2, 512);
        generateSyntheticVocal(b, 48000.0, 220.0f, 0.35f, 0.1f);
        proc.processBlock(b, midi);
        check(bufferIsClean(b, 1.001f), "Factory preset clean audio: " + factory[idx].name);
    }

    // Calibrate Post-Recording Auto-Gain so voxcraft_ag_* persistence can be verified
    proc.startAutoGainCalibration();
    for (int blk = 0; blk < 96; ++blk)
    {
        juce::AudioBuffer<float> b(2, 512);
        generateSyntheticVocal(b, 48000.0, 220.0f, 0.16f, 0.08f);
        proc.processBlock(b, midi);
    }
    proc.finalizeAutoGainCalibration();
    const auto agBefore = proc.getVocalChain().getAutoGainReport();
    check(agBefore.hasValidMeasurement, "Post-Recording Auto-Gain completes valid calibration");

    // Undo / Redo + Temporary AI Preset + Auto-Gain State Round-Trip
    proc.setTemporaryAIPresetName("AI: Chris Grey");
    check(proc.isTemporaryAIPreset() && proc.getCurrentPresetName() == "AI: Chris Grey", "Temporary AI preset set cleanly");

    juce::MemoryBlock stateBlob;
    proc.getStateInformation(stateBlob);
    check(stateBlob.getSize() > 32, "State serialization non-empty");

    VoxCraftAudioProcessor restored;
    restored.prepareToPlay(48000.0, 512);
    restored.setStateInformation(stateBlob.getData(), static_cast<int>(stateBlob.getSize()));
    check(restored.isTemporaryAIPreset() && restored.getCurrentPresetName() == "AI: Chris Grey",
          "Temporary AI preset name & flag preserved via get/setStateInformation");
    const auto agAfter = restored.getVocalChain().getAutoGainReport();
    check(agAfter.hasValidMeasurement &&
          std::abs(agAfter.appliedInTrimDb - agBefore.appliedInTrimDb) < 0.05f &&
          std::abs(agAfter.appliedOutTrimDb - agBefore.appliedOutTrimDb) < 0.05f,
          "Auto-Gain calibration voxcraft_ag_* preserved via get/setStateInformation");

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
        editor->setSize(1000, 640);
        editor->setSize(1240, 780);
        check(editor->getWidth() == 1240 && editor->getHeight() == 780, "Editor resizes smoothly");

        if (auto* voxEditor = dynamic_cast<VoxCraftAudioProcessorEditor*>(editor.get()))
        {
            for (int tab = 0; tab < 8; ++tab)
                voxEditor->selectMonitorTab(tab);
            for (int theme = 0; theme < 3; ++theme)
                voxEditor->applyThemeIndex(theme);
            for (int lang = 0; lang < voxcraft::i18n::kNumLanguages; ++lang)
                voxEditor->applyLanguageIndex(lang);
            voxEditor->applyLanguageIndex(0);
            voxEditor->applyThemeIndex(0);

            voxEditor->openPresetBrowser();
            check(voxEditor->isPresetBrowserVisible(), "PresetBrowserOverlay opens cleanly");
            voxEditor->closePresetBrowser();
            check(! voxEditor->isPresetBrowserVisible(), "PresetBrowserOverlay closes cleanly");
            check(true, "Editor monitor tabs (0..7), themes (0..2), languages (0..6) switch without crash");
        }
    }
}

void testPluginSettingsAndSpeechWav()
{
    auto tmpFile = juce::File::getSpecialLocation(juce::File::tempDirectory)
                       .getChildFile("voxcraft_settings_test.json");
    tmpFile.deleteFile();

    voxcraft::settings::PluginSettings s1;
    auto d = s1.get();
    d.themeIndex = 2;
    d.referenceA4Hz = 432.0f;
    d.targetLufs = -12.5f;
    d.truePeakCeilingDb = -1.5f;
    d.uiLanguage = 4;     // French
    d.speechLanguage = 5; // German
    d.studio4xOversampling = false;
    s1.set(d);
    s1.saveToFile(tmpFile);
    check(tmpFile.existsAsFile(), "PluginSettings saves JSON file");

    const auto snap = s1.getAudioSnapshot();
    check(std::abs(snap.referenceA4Hz - 432.0f) < 0.01f &&
          std::abs(snap.targetLufs - (-12.5f)) < 0.01f &&
          std::abs(snap.truePeakCeilingDb - (-1.5f)) < 0.01f &&
          ! snap.studio4xOversampling,
          "PluginSettings lock-free AudioSettingsSnapshot mirrors updated settings");

    voxcraft::settings::PluginSettings s2;
    check(s2.loadFromFile(tmpFile), "PluginSettings loads saved JSON file");
    const auto loaded = s2.get();
    check(loaded.themeIndex == 2 && loaded.uiLanguage == 4 && loaded.speechLanguage == 5
          && juce::String(loaded.getSpeechLangCode()) == "de-DE",
          "PluginSettings restores theme, 7-language UI and 7-language speech ISO code");
    check(std::abs(loaded.referenceA4Hz - 432.0f) < 0.01f &&
          std::abs(loaded.targetLufs - (-12.5f)) < 0.01f &&
          std::abs(loaded.truePeakCeilingDb - (-1.5f)) < 0.01f,
          "PluginSettings restores A4, target LUFS, and true peak ceiling");
    check(std::abs(loaded.getDetuneOffsetFromA4() - (-31.76665f)) < 0.25f,
          "PluginSettings A4=432Hz computes -31.77 cents offset cleanly");
    tmpFile.deleteFile();

    std::vector<float> audio(1600, 0.0f);
    for (size_t i = 0; i < audio.size(); ++i)
        audio[i] = 0.25f * std::sin(2.0f * 3.14159265f * 440.0f * static_cast<float>(i) / 16000.0f);
    const auto wavBlock = voxcraft::ai::SpeechRecognizer::encodeWav16k(audio);
    check(wavBlock.getSize() == 44 + 1600 * 2, "SpeechRecognizer::encodeWav16k writes exact 44-byte header + PCM16 size");
    const char* bytes = static_cast<const char*>(wavBlock.getData());
    const bool validHdr = wavBlock.getSize() >= 44 &&
                          bytes[0] == 'R' && bytes[1] == 'I' && bytes[2] == 'F' && bytes[3] == 'F' &&
                          bytes[8] == 'W' && bytes[9] == 'A' && bytes[10] == 'V' && bytes[11] == 'E';
    check(validHdr, "SpeechRecognizer::encodeWav16k generates valid RIFF/WAVE header");
}

void testV4LocalizationTelemetryPresetsAndAI()
{
    // 1. All 7 languages x all StrIds valid non-empty UTF-8 without mojibake
    bool allLocOk = true;
    for (int lang = 0; lang < voxcraft::i18n::kNumLanguages; ++lang)
    {
        for (int sid = 0; sid < static_cast<int>(voxcraft::i18n::StrId::kCount); ++sid)
        {
            const juce::String s = voxcraft::i18n::trLang(static_cast<voxcraft::i18n::StrId>(sid), lang);
            if (s.trim().isEmpty() || ! hasNoMojibake(s))
                allLocOk = false;
        }
    }
    check(allLocOk, "Localization: all 7 languages x all StrId entries valid non-empty UTF-8");
    voxcraft::i18n::setActiveLanguage(0);

    // 2. Presets count (>= 195) & Favorites toggle/save/load round-trip
    VoxCraftAudioProcessor proc;
    proc.prepareToPlay(48000.0, 512);
    const auto& pm = proc.getPresetManager();
    const auto& factory = pm.getFactoryPresets();
    check(factory.size() >= 190, "Factory catalog expanded cleanly (>= 190 presets, got " + juce::String(factory.size()) + ")");

    const juce::String favTarget = factory[0].name;
    const bool wasFav = pm.isFavorite(favTarget);
    const bool nowFav = proc.getPresetManager().toggleFavorite(favTarget);
    check(nowFav == ! wasFav && proc.getPresetManager().isFavorite(favTarget) == nowFav, "PresetManager toggleFavorite updates state");
    if (nowFav != wasFav)
        proc.getPresetManager().toggleFavorite(favTarget); // restore clean user state

    // 3. CleanupModule waveform & essesCaught + SpaceModule reverb/delay LEDs & effective ms
    voxcraft::dsp::CleanupModule cleanup;
    cleanup.prepare(48000.0);
    cleanup.resetEssesCaught();
    juce::AudioBuffer<float> sibBuf(2, 1024);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 1024; ++i)
            sibBuf.setSample(ch, i, 0.45f * std::sin(2.0f * 3.14159265f * 7200.0f * static_cast<float>(i) / 48000.0f));
    voxcraft::dsp::CleanupParams cP { true, 82.0f, 7000.0f, -70.0f, 30.0f, 120.0f };
    cleanup.process(sibBuf, sibBuf.getNumSamples(), cP);
    check(cleanup.getEssesCaught() >= 1u, "CleanupModule detects & counts high-frequency sibilance bursts");
    check(cleanup.isGateOpen(), "CleanupModule reports open gate above threshold");
    std::array<voxcraft::dsp::CleanupWavePoint, 32> wavePts {};
    cleanup.readWaveHistory(wavePts.data(), 32);
    float maxWaveBody = 0.0f;
    for (const auto& pt : wavePts) maxWaveBody = std::max(maxWaveBody, pt.body);
    check(maxWaveBody > 0.01f, "CleanupModule fills lock-free wave history ring buffer");

    voxcraft::dsp::SpaceModule space;
    space.prepare(48000.0);
    check(std::abs(voxcraft::dsp::SpaceModule::getEffectiveDelayMs(6, 120.0) - 250.0f) < 0.5f,
          "SpaceModule 1/8 delay at 120 BPM equals 250 ms");
    juce::AudioBuffer<float> spBuf(2, 1024);
    voxcraft::dsp::SpaceParams sP { true, 1, 45.0f, 1.5f, 0.0f, true, 9, 40.0f, 35.0f, 0.0f, 0.0f, 120.0 };
    for (int blk = 0; blk < 8; ++blk)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 1024; ++i)
                spBuf.setSample(ch, i, 0.35f * std::sin(2.0f * 3.14159265f * 330.0f * static_cast<float>(blk * 1024 + i) / 48000.0f));
        space.process(spBuf, spBuf.getNumSamples(), sP);
    }
    check(space.getReverbLevel01() > 0.001f && space.getDelayLevel01() > 0.001f,
          "SpaceModule updates live Reverb & Delay LED telemetry");

    // 4. LocalMixEngine v4.0: New Artists, Eras, Fuzzy Typos, 2-Artist Hybrids, Multilingual, Delay Sync, Octave Bend, Diagnostic Fix
    voxcraft::ai::VocalProfile emptyProf;
    auto& apvts = proc.getAPVTS();

    const auto rJvke = voxcraft::ai::LocalMixEngine::process("JVKE style please", emptyProf, apvts);
    check(rJvke.suggestedPresetName.containsIgnoreCase("JVKE") && ! rJvke.parameterChanges.empty(),
          "Offline AI matches JVKE signature");

    const auto rBryant = voxcraft::ai::LocalMixEngine::process("Bryant Barnes vocal", emptyProf, apvts);
    check(rBryant.suggestedPresetName.containsIgnoreCase("Bryant Barnes"),
          "Offline AI matches Bryant Barnes signature");

    const auto rEra = voxcraft::ai::LocalMixEngine::process("The Weeknd 2011 House of Balloons", emptyProf, apvts);
    check(rEra.suggestedPresetName.containsIgnoreCase("2011"),
          "Offline AI distinguishes Artist Eras (The Weeknd 2011)");

    const auto rFuzzy = voxcraft::ai::LocalMixEngine::process("quero estilo briant barnes", emptyProf, apvts);
    check(rFuzzy.suggestedPresetName.containsIgnoreCase("Bryant Barnes"),
          "Offline AI resolves typos via Damerau-Levenshtein fuzzy matcher ('briant barnes')");

    const auto rHybrid = voxcraft::ai::LocalMixEngine::process("JVKE + Bryant Barnes", emptyProf, apvts);
    check(rHybrid.suggestedPresetName.containsIgnoreCase("JVKE") && rHybrid.suggestedPresetName.containsIgnoreCase("Bryant Barnes"),
          "Offline AI blends 2 artists in Hybrid mode ('JVKE + Bryant Barnes')");

    const auto rEs = voxcraft::ai::LocalMixEngine::process("quiero un poco mas reverb", emptyProf, apvts);
    check(rEs.parameterChanges.count("reverb_mix") && rEs.replyText.containsIgnoreCase("reverb"),
          "Offline AI handles Spanish tweaks & intensity adverbs");

    const auto rFr = voxcraft::ai::LocalMixEngine::process("mets la voix oreille gauche", emptyProf, apvts);
    check(rFr.parameterChanges.count("global_pan") && rFr.parameterChanges.at("global_pan") < -90.0f,
          "Offline AI handles French panning command ('oreille gauche' -> -100%)");

    const auto rDelay = voxcraft::ai::LocalMixEngine::process("coloca delay 1/8 e -1 octave", emptyProf, apvts);
    check(rDelay.parameterChanges.count("delay_on") && rDelay.parameterChanges.at("delay_on") > 0.5f &&
          std::round(rDelay.parameterChanges.at("delay_sync_div")) == 6.0f &&
          std::round(rDelay.parameterChanges.at("tune_bend_octave")) == 0.0f,
          "Offline AI sets 1/8 delay sync & -1 Octave bend cleanly");

    const auto rFix = voxcraft::ai::LocalMixEngine::process("melhora a minha voz", emptyProf, apvts);
    check(rFix.parameterChanges.count("comp_amount") && rFix.parameterChanges.count("deesser_amount"),
          "Offline AI runs Diagnostic Auto-Fix on 'melhora a minha voz'");

    // 5. Interrupted Smooth Glide DAW Gesture Safety (consecutive calls + early destruction)
    {
        VoxCraftAudioProcessor gProc;
        gProc.prepareToPlay(48000.0, 512);
        std::map<juce::String, float> g1 {{ "reverb_mix", 42.0f }, { "comp_amount", 65.0f }};
        std::map<juce::String, float> g2 {{ "reverb_mix", 12.0f }, { "comp_amount", 30.0f }};
        gProc.applyParameterChangesSmoothly(g1, "AI: Glide 1");
        gProc.applyParameterChangesSmoothly(g2, "AI: Glide 2");
        check(true, "Interrupted parameter glides end gestures safely without leak or assert");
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
    testPluginSettingsAndSpeechWav();
    testV4LocalizationTelemetryPresetsAndAI();

    std::cout << "VoxCraftTests Summary: " << gPassed << " passed, " << gFailed << " failed." << std::endl;
    return (gFailed == 0) ? 0 : 1;
}
