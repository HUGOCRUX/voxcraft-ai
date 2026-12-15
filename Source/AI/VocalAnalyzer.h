#pragma once

#include "../DSP/PitchDetector.h"
#include "../Parameters.h"
#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace voxcraft::ai
{

enum class ScanState
{
    Idle = 0,
    Scanning = 1,
    Complete = 2
};

enum class AutoKeyState
{
    Idle = 0,
    Scanning = 1,
    Complete = 2
};

struct AutoKeyCandidate
{
    int   key        = 0;
    int   scale      = 2; // 1=Major, 2=Minor
    float confidence = 0.0f;
};

struct AutoKeyResult
{
    AutoKeyState state      = AutoKeyState::Idle;
    float progress01        = 0.0f;
    float elapsedSec        = 0.0f;
    float targetSec         = 5.0f;
    bool  hasResult         = false;
    int   bestKey           = 0;
    int   bestScale         = 2;
    float confidence        = 0.0f;
    std::array<AutoKeyCandidate, 3> top3 {};
};

struct VocalProfile
{
    bool      hasSignal              = false;
    ScanState scanState              = ScanState::Idle;
    float     scanProgress01         = 0.0f;
    float     scanTargetSeconds      = 8.0f;
    bool      isManualScan           = false;
    bool      voiceCurrentlyActive   = false;
    float     recommendedInputTrimDb = 0.0f;

    float analyzedSeconds   = 0.0f;
    float integratedLufs    = -60.0f;
    float avgRmsDb          = -60.0f;
    float peakDb            = -60.0f;
    float crestFactorDb     = 10.0f;
    float dynamicSpreadDb   = 6.0f;
    float noiseFloorDb      = -72.0f;
    float snrDb             = 30.0f;

    float subRumbleDb       = -12.0f; // 20-80 Hz
    float lowBoomDb         = 0.0f;   // 80-220 Hz
    float mudDb             = 0.0f;   // 220-500 Hz
    float lowMidDb          = 0.0f;   // 500-800 Hz
    float nasalDb           = -2.0f;  // 800-1400 Hz
    float upperMidDb        = 0.0f;   // 1400-2500 Hz
    float presenceDb        = 0.0f;   // 2500-4500 Hz
    float harshDb           = -4.0f;  // 3000-5500 Hz
    float sibilanceDb       = -6.0f;  // 5000-10500 Hz
    float airDb             = -10.0f; // 10500-18000 Hz

    std::array<float, 10> dnaBands01 {};

    float mudPeakHz          = 340.0f;
    float nasalPeakHz        = 1050.0f;
    float harshPeakHz        = 3800.0f;
    float sibilancePeakHz    = 6800.0f;
    float spectralCentroidHz = 1850.0f;
    float breathinessPct     = 18.0f;

    float medianF0Hz           = 0.0f;
    float minF0Hz              = 0.0f;
    float maxF0Hz              = 0.0f;
    float pitchStabilityPct    = 0.0f;
    float vibratoDepthCents    = 0.0f;
    int   recommendedVoiceType = 0;

    int   detectedKey          = 0; // 0..11 (C..B)
    int   detectedScale        = 2; // 1=Major, 2=Minor
    float keyConfidence        = 0.0f;

    juce::String registerLabel;
    juce::String rangeLabel;
    juce::String timbreLabel;
    std::vector<juce::String> tags;

    juce::String describeForAI() const
    {
        if (! hasSignal)
            return "No vocal audio has played through the plugin yet. Use clean, balanced baseline assumptions and inform the user they can click 'Analisar Voz' and press Play for deep Voice DNA compensation.";

        juce::String s;
        s << "Analyzed vocal duration: " << juce::String(analyzedSeconds, 1) << "s\n";
        s << "Loudness & Dynamics: Integrated " << juce::String(integratedLufs, 1) << " LUFS, Active RMS "
          << juce::String(avgRmsDb, 1) << " dBFS, Peak " << juce::String(peakDb, 1)
          << " dBFS, Crest " << juce::String(crestFactorDb, 1) << " dB, Dynamic Spread "
          << juce::String(dynamicSpreadDb, 1) << " dB, Noise Floor " << juce::String(noiseFloorDb, 1)
          << " dBFS (SNR " << juce::String(snrDb, 1) << " dB), Recommended Trim "
          << juce::String(recommendedInputTrimDb, 1) << " dB\n";

        s << "10-Band Voice DNA vs Mid (dB): Sub(20-80Hz)=" << juce::String(subRumbleDb, 1)
          << ", Chest(80-220Hz)=" << juce::String(lowBoomDb, 1)
          << ", Mud(220-500Hz)=" << juce::String(mudDb, 1) << " (@" << juce::String(static_cast<int>(mudPeakHz)) << "Hz)"
          << ", LowMid(500-800Hz)=" << juce::String(lowMidDb, 1)
          << ", Nasal(800-1.4k)=" << juce::String(nasalDb, 1) << " (@" << juce::String(static_cast<int>(nasalPeakHz)) << "Hz)"
          << ", Presence(2.5-4.5k)=" << juce::String(presenceDb, 1)
          << ", Harsh(3-5.5k)=" << juce::String(harshDb, 1) << " (@" << juce::String(static_cast<int>(harshPeakHz)) << "Hz)"
          << ", Sibilance(5-10.5k)=" << juce::String(sibilanceDb, 1) << " (@" << juce::String(static_cast<int>(sibilancePeakHz)) << "Hz)"
          << ", Air(10.5-18k)=" << juce::String(airDb, 1) << "\n";

        s << "Timbre Centroid: " << juce::String(static_cast<int>(spectralCentroidHz)) << " Hz (" << timbreLabel
          << "), Breathiness ~" << juce::String(static_cast<int>(breathinessPct)) << "%\n";

        if (medianF0Hz > 55.0f)
        {
            s << "Pitch DNA: Median F0 " << juce::String(medianF0Hz, 1) << " Hz (" << registerLabel
              << "), Range " << rangeLabel
              << ", Stability " << juce::String(static_cast<int>(pitchStabilityPct))
              << "%, Natural Vibrato ~" << juce::String(static_cast<int>(vibratoDepthCents)) << " cents\n";
        }

        if (keyConfidence > 0.25f)
        {
            const auto& keys = voxcraft::params::keyChoices();
            const char* keyName = keys[static_cast<size_t>(std::clamp(detectedKey, 0, 11))];
            const char* scaleName = (detectedScale == 1) ? "Major" : "Minor";
            s << "Detected Key Center: ~" << keyName << " " << scaleName
              << " (confidence " << juce::String(keyConfidence, 2) << ")\n";
        }

        if (! tags.empty())
        {
            s << "Detected Traits: ";
            for (size_t i = 0; i < tags.size(); ++i)
            {
                if (i > 0) s << ", ";
                s << tags[i];
            }
        }
        return s;
    }
};

struct KWeightFilter
{
    void prepare(double sr) noexcept
    {
        const double fs = std::max(8000.0, sr);
        constexpr double kPi = 3.14159265358979323846;

        {
            const double f0 = 1681.974450955533;
            const double G = 3.999843853973347;
            const double K = std::tan(kPi * f0 / fs);
            const double Vh = std::pow(10.0, G / 20.0);
            const double Vb = std::pow(Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / 0.7071752369554196 + K * K;
            s1b0 = static_cast<float>((Vh + Vb * K / 0.7071752369554196 + K * K) / a0);
            s1b1 = static_cast<float>(2.0 * (K * K - Vh) / a0);
            s1b2 = static_cast<float>((Vh - Vb * K / 0.7071752369554196 + K * K) / a0);
            s1a1 = static_cast<float>(2.0 * (K * K - 1.0) / a0);
            s1a2 = static_cast<float>((1.0 - K / 0.7071752369554196 + K * K) / a0);
        }

        {
            const double f0 = 38.13547087602444;
            const double Q  = 0.5003270373238773;
            const double K  = std::tan(kPi * f0 / fs);
            const double a0 = 1.0 + K / Q + K * K;
            s2b0 = static_cast<float>(1.0 / a0);
            s2b1 = static_cast<float>(-2.0 / a0);
            s2b2 = static_cast<float>(1.0 / a0);
            s2a1 = static_cast<float>(2.0 * (K * K - 1.0) / a0);
            s2a2 = static_cast<float>((1.0 - K / Q + K * K) / a0);
        }
        reset();
    }

    void reset() noexcept
    {
        s1z1 = s1z2 = s2z1 = s2z2 = 0.0f;
    }

    inline float processSample(float x) noexcept
    {
        const float y1 = s1b0 * x + s1z1;
        s1z1 = s1b1 * x - s1a1 * y1 + s1z2;
        s1z2 = s1b2 * x - s1a2 * y1;

        const float y2 = s2b0 * y1 + s2z1;
        s2z1 = s2b1 * y1 - s2a1 * y2 + s2z2;
        s2z2 = s2b2 * y1 - s2a2 * y2;
        return y2;
    }

    float s1b0 = 1.0f, s1b1 = 0.0f, s1b2 = 0.0f, s1a1 = 0.0f, s1a2 = 0.0f;
    float s2b0 = 1.0f, s2b1 = 0.0f, s2b2 = 0.0f, s2a1 = 0.0f, s2a2 = 0.0f;
    float s1z1 = 0.0f, s1z2 = 0.0f, s2z1 = 0.0f, s2z2 = 0.0f;
};

class VocalAnalyzer
{
public:
    static constexpr int kFftOrder  = 11;
    static constexpr int kFftSize   = 1 << kFftOrder;
    static constexpr int kFftHop    = kFftSize / 2;
    static constexpr int kWaveCap   = 256;
    static constexpr int kF0MinMidi = 33;
    static constexpr int kF0Bins    = 72;

    VocalAnalyzer() : fft(kFftOrder) {}

    void prepare(double newSampleRate)
    {
        sampleRate = std::max(8000.0, newSampleRate);
        fftRing.assign(static_cast<size_t>(kFftSize), 0.0f);
        fftBuf.assign(static_cast<size_t>(kFftSize * 2), 0.0f);
        window.assign(static_cast<size_t>(kFftSize), 0.0f);
        for (int i = 0; i < kFftSize; ++i)
            window[static_cast<size_t>(i)] = 0.5f - 0.5f * std::cos(2.0f * 3.1415926535f * static_cast<float>(i) / static_cast<float>(kFftSize - 1));

        kWeight.prepare(sampleRate);
        reset();
    }

    void reset()
    {
        resetMeasurementAccumulators();
        aScanState.store(static_cast<int>(ScanState::Idle), std::memory_order_relaxed);
        aScanLocked.store(false, std::memory_order_relaxed);
        aScanTargetSec.store(8.0f, std::memory_order_relaxed);
        aManualScan.store(false, std::memory_order_relaxed);
        aVoiceActive.store(false, std::memory_order_relaxed);
        cancelAutoKeyScan();
        waveBuffer.fill(0.0f);
        waveWritePos.store(0, std::memory_order_relaxed);
    }

    // ---------------- VOICE DNA SCAN ----------------
    void startGuidedScan(float durationSec = 8.0f)
    {
        aScanLocked.store(false, std::memory_order_relaxed);
        aScanState.store(static_cast<int>(ScanState::Idle), std::memory_order_relaxed);
        resetMeasurementAccumulators();
        const bool manual = (durationSec <= 0.1f);
        aManualScan.store(manual, std::memory_order_relaxed);
        aScanTargetSec.store(manual ? 0.0f : std::clamp(durationSec, 1.5f, 30.0f), std::memory_order_relaxed);
        resetRequested.store(true, std::memory_order_release);
        aScanState.store(static_cast<int>(ScanState::Scanning), std::memory_order_release);
    }

    bool finishScanNow()
    {
        if (getScanState() != ScanState::Scanning)
            return false;
        if (! aHasSignal.load(std::memory_order_relaxed) || aAnalyzedSec.load(std::memory_order_relaxed) < 1.0f)
            return false;
        aScanLocked.store(true, std::memory_order_relaxed);
        aScanState.store(static_cast<int>(ScanState::Complete), std::memory_order_release);
        return true;
    }

    void cancelGuidedScan()
    {
        aScanLocked.store(false, std::memory_order_relaxed);
        aScanState.store(static_cast<int>(ScanState::Idle), std::memory_order_relaxed);
    }

    // ---------------- DEDICATED 5s AUTO-KEY SCAN ----------------
    void startAutoKeyScan(float durationSec = 5.0f)
    {
        aKeyScanState.store(static_cast<int>(AutoKeyState::Idle), std::memory_order_relaxed);
        aKeyScanTargetSec.store(std::clamp(durationSec, 1.5f, 15.0f), std::memory_order_relaxed);
        aKeyScanElapsedSec.store(0.0f, std::memory_order_relaxed);
        aKeyHasResult.store(false, std::memory_order_relaxed);
        aAkResetReq.store(true, std::memory_order_release);
        aKeyScanState.store(static_cast<int>(AutoKeyState::Scanning), std::memory_order_release);
    }

    void cancelAutoKeyScan()
    {
        aKeyScanState.store(static_cast<int>(AutoKeyState::Idle), std::memory_order_relaxed);
        aKeyScanElapsedSec.store(0.0f, std::memory_order_relaxed);
    }

    AutoKeyResult getAutoKeyResult() const
    {
        AutoKeyResult r;
        r.state      = static_cast<AutoKeyState>(aKeyScanState.load(std::memory_order_relaxed));
        r.elapsedSec = aKeyScanElapsedSec.load(std::memory_order_relaxed);
        r.targetSec  = std::max(0.5f, aKeyScanTargetSec.load(std::memory_order_relaxed));
        r.progress01 = (r.state == AutoKeyState::Complete)
            ? 1.0f
            : ((r.state == AutoKeyState::Scanning) ? std::clamp(r.elapsedSec / r.targetSec, 0.0f, 1.0f) : 0.0f);
        r.hasResult  = aKeyHasResult.load(std::memory_order_relaxed);
        r.bestKey    = aKeyTopKey[0].load(std::memory_order_relaxed);
        r.bestScale  = aKeyTopScale[0].load(std::memory_order_relaxed);
        r.confidence = aKeyTopConf[0].load(std::memory_order_relaxed);
        for (size_t i = 0; i < 3; ++i)
        {
            r.top3[i].key        = aKeyTopKey[i].load(std::memory_order_relaxed);
            r.top3[i].scale      = aKeyTopScale[i].load(std::memory_order_relaxed);
            r.top3[i].confidence = aKeyTopConf[i].load(std::memory_order_relaxed);
        }
        return r;
    }

    ScanState getScanState() const noexcept
    {
        return static_cast<ScanState>(aScanState.load(std::memory_order_relaxed));
    }

    float getScanProgress01() const noexcept
    {
        const auto st = getScanState();
        if (st == ScanState::Complete) return 1.0f;
        if (st == ScanState::Idle)     return 0.0f;
        if (aManualScan.load(std::memory_order_relaxed))
            return std::clamp(aAnalyzedSec.load(std::memory_order_relaxed) / 10.0f, 0.05f, 0.98f);
        const float target = std::max(0.5f, aScanTargetSec.load(std::memory_order_relaxed));
        return std::clamp(aAnalyzedSec.load(std::memory_order_relaxed) / target, 0.0f, 1.0f);
    }

    bool isVoiceCurrentlyActive() const noexcept
    {
        return aVoiceActive.load(std::memory_order_relaxed);
    }

    void readLiveWaveform(float* dest, int count) const noexcept
    {
        const int n = std::min(count, kWaveCap);
        const uint32_t endIdx = waveWritePos.load(std::memory_order_acquire);
        const uint32_t start = endIdx - static_cast<uint32_t>(n);
        for (int i = 0; i < n; ++i)
            dest[i] = waveBuffer[(start + static_cast<uint32_t>(i)) & (kWaveCap - 1)];
    }

    void pushAudio(const float* mono, int numSamples, dsp::PitchDetector& pitchDet)
    {
        if (numSamples <= 0 || window.empty())
            return;

        if (resetRequested.exchange(false, std::memory_order_acquire))
        {
            clearLocalAccumulators();
            kWeight.reset();
            pitchDet.resetChromaHistogram();
        }
        if (aAkResetReq.exchange(false, std::memory_order_acquire))
        {
            akActiveBlocks = 0;
            pitchDet.resetChromaHistogram();
        }

        uint32_t wIdx = waveWritePos.load(std::memory_order_relaxed);
        for (int i = 0; i < numSamples; i += 2)
        {
            waveBuffer[wIdx & (kWaveCap - 1)] = mono[i];
            ++wIdx;
        }
        waveWritePos.store(wIdx, std::memory_order_release);

        const int stateInt = aScanState.load(std::memory_order_relaxed);
        const bool locked  = aScanLocked.load(std::memory_order_relaxed);
        const bool akScanning = (aKeyScanState.load(std::memory_order_relaxed) == static_cast<int>(AutoKeyState::Scanning));
        const int rmsWinLen = std::max(256, static_cast<int>(sampleRate * 0.05)); // 50 ms RMS frames

        for (int i = 0; i < numSamples; ++i)
        {
            const float s = mono[i];
            const float ks = kWeight.processSample(s);
            const float absS = std::abs(s);

            if (! locked && absS > maxPeak)
                maxPeak = absS;

            rmsBlockSumSq += static_cast<double>(s) * static_cast<double>(s);
            kBlockSumSq   += static_cast<double>(ks) * static_cast<double>(ks);
            ++rmsBlockSamples;

            if (rmsBlockSamples >= rmsWinLen)
            {
                const float blockRms  = static_cast<float>(std::sqrt(rmsBlockSumSq / static_cast<double>(rmsBlockSamples)));
                const float blockKRms = static_cast<float>(std::sqrt(kBlockSumSq / static_cast<double>(rmsBlockSamples)));
                const float blockDb   = 20.0f * std::log10(std::max(1e-5f, blockRms));
                rmsBlockSumSq = 0.0;
                kBlockSumSq = 0.0;
                rmsBlockSamples = 0;

                const bool activeNow = (blockRms > 0.004f);
                aVoiceActive.store(activeNow, std::memory_order_relaxed);

                if (akScanning && activeNow)
                {
                    ++akActiveBlocks;
                    const float akSec = static_cast<float>(akActiveBlocks) * 0.05f;
                    aKeyScanElapsedSec.store(akSec, std::memory_order_relaxed);
                    updateKeyEstimation(pitchDet);

                    if (akSec >= aKeyScanTargetSec.load(std::memory_order_relaxed) && aKeyHasResult.load(std::memory_order_relaxed))
                        aKeyScanState.store(static_cast<int>(AutoKeyState::Complete), std::memory_order_release);
                }

                if (! locked)
                {
                    if (blockRms > 0.00005f && blockRms < 0.04f && blockRms < noiseFloorMin)
                        noiseFloorMin = 0.65f * noiseFloorMin + 0.35f * blockRms;

                    if (activeNow)
                    {
                        ++voicedBlockCount;
                        sumVoicedRmsSq += static_cast<double>(blockRms) * static_cast<double>(blockRms);
                        sumVoicedKSq   += static_cast<double>(blockKRms) * static_cast<double>(blockKRms);
                        rmsDbSum += static_cast<double>(blockDb);
                        rmsDbSqSum += static_cast<double>(blockDb) * static_cast<double>(blockDb);
                        ++rmsWindowCount;

                        const float sec = static_cast<float>(voicedBlockCount) * 0.05f;
                        aHasSignal.store(true, std::memory_order_relaxed);
                        aAnalyzedSec.store(sec, std::memory_order_relaxed);

                        const float avgRms = static_cast<float>(std::sqrt(sumVoicedRmsSq / static_cast<double>(voicedBlockCount)));
                        const float avgDb  = 20.0f * std::log10(std::max(1e-5f, avgRms));
                        const float meanK  = static_cast<float>(sumVoicedKSq / static_cast<double>(voicedBlockCount));
                        const float lufs   = -0.691f + 10.0f * std::log10(std::max(1e-10f, meanK));
                        aAvgRmsDb.store(avgDb, std::memory_order_relaxed);
                        aIntLufs.store(lufs, std::memory_order_relaxed);
                        aRecInputTrimDb.store(std::clamp(-18.0f - avgDb, -12.0f, 16.0f), std::memory_order_relaxed);

                        const float target = aScanTargetSec.load(std::memory_order_relaxed);
                        if (stateInt == static_cast<int>(ScanState::Scanning)
                            && ! aManualScan.load(std::memory_order_relaxed)
                            && target > 0.1f
                            && sec >= target)
                        {
                            aScanLocked.store(true, std::memory_order_relaxed);
                            aScanState.store(static_cast<int>(ScanState::Complete), std::memory_order_release);
                        }
                    }
                }
            }

            if (locked && ! akScanning)
                continue;

            fftRing[static_cast<size_t>(fftRingWrite)] = s;
            fftRingWrite = (fftRingWrite + 1) % kFftSize;
            ++fftSamplesSinceHop;

            if (fftSamplesSinceHop >= kFftHop)
            {
                fftSamplesSinceHop = 0;
                if (! locked)
                    processFftFrame(pitchDet);
                else if (akScanning)
                    updateKeyEstimation(pitchDet);
            }
        }
    }

    void pushAudio(const float* mono, int numSamples, const dsp::PitchDetector& pitchDet)
    {
        pushAudio(mono, numSamples, const_cast<dsp::PitchDetector&>(pitchDet));
    }

    VocalProfile getProfile() const
    {
        VocalProfile p;
        p.hasSignal              = aHasSignal.load(std::memory_order_relaxed);
        p.scanState              = getScanState();
        p.scanTargetSeconds      = aScanTargetSec.load(std::memory_order_relaxed);
        p.isManualScan           = aManualScan.load(std::memory_order_relaxed);
        p.scanProgress01         = getScanProgress01();
        p.voiceCurrentlyActive   = aVoiceActive.load(std::memory_order_relaxed);
        p.recommendedInputTrimDb = aRecInputTrimDb.load(std::memory_order_relaxed);

        p.analyzedSeconds   = aAnalyzedSec.load(std::memory_order_relaxed);
        p.integratedLufs    = aIntLufs.load(std::memory_order_relaxed);
        p.avgRmsDb          = aAvgRmsDb.load(std::memory_order_relaxed);
        p.peakDb            = aPeakDb.load(std::memory_order_relaxed);
        p.crestFactorDb     = aCrestDb.load(std::memory_order_relaxed);
        p.dynamicSpreadDb   = aDynSpreadDb.load(std::memory_order_relaxed);
        p.noiseFloorDb      = aNoiseFloorDb.load(std::memory_order_relaxed);
        p.snrDb             = std::max(0.0f, p.avgRmsDb - p.noiseFloorDb);

        p.subRumbleDb       = aBandDb[0].load(std::memory_order_relaxed);
        p.lowBoomDb         = aBandDb[1].load(std::memory_order_relaxed);
        p.mudDb             = aBandDb[2].load(std::memory_order_relaxed);
        p.lowMidDb          = aBandDb[3].load(std::memory_order_relaxed);
        p.nasalDb           = aBandDb[4].load(std::memory_order_relaxed);
        p.upperMidDb        = aBandDb[5].load(std::memory_order_relaxed);
        p.presenceDb        = aBandDb[6].load(std::memory_order_relaxed);
        p.harshDb           = aBandDb[7].load(std::memory_order_relaxed);
        p.sibilanceDb       = aBandDb[8].load(std::memory_order_relaxed);
        p.airDb             = aBandDb[9].load(std::memory_order_relaxed);

        for (size_t i = 0; i < 10; ++i)
        {
            const float v = aBandDb[i].load(std::memory_order_relaxed);
            p.dnaBands01[i] = std::clamp((v + 24.0f) / 34.0f, 0.06f, 1.0f);
        }

        p.mudPeakHz          = aMudPeakHz.load(std::memory_order_relaxed);
        p.nasalPeakHz        = aNasalPeakHz.load(std::memory_order_relaxed);
        p.harshPeakHz        = aHarshPeakHz.load(std::memory_order_relaxed);
        p.sibilancePeakHz    = aSibPeakHz.load(std::memory_order_relaxed);
        p.spectralCentroidHz = aCentroidHz.load(std::memory_order_relaxed);
        p.breathinessPct     = aBreathPct.load(std::memory_order_relaxed);

        p.medianF0Hz           = aMedianF0.load(std::memory_order_relaxed);
        p.minF0Hz              = aMinF0.load(std::memory_order_relaxed);
        p.maxF0Hz              = aMaxF0.load(std::memory_order_relaxed);
        p.pitchStabilityPct    = aPitchStabPct.load(std::memory_order_relaxed);
        p.vibratoDepthCents    = aVibDepthCents.load(std::memory_order_relaxed);
        p.recommendedVoiceType = aRecVoiceType.load(std::memory_order_relaxed);

        p.detectedKey        = aKey.load(std::memory_order_relaxed);
        p.detectedScale      = aScale.load(std::memory_order_relaxed);
        p.keyConfidence      = aKeyConf.load(std::memory_order_relaxed);

        if (p.hasSignal)
        {
            if (p.medianF0Hz > 55.0f)
            {
                if (p.medianF0Hz < 135.0f)
                    p.registerLabel = voxcraft::u8("Grave / Bar\xc3\xad" "tono");
                else if (p.medianF0Hz < 195.0f)
                    p.registerLabel = voxcraft::u8("M\xc3\xa9" "dio / Tenor");
                else if (p.medianF0Hz < 270.0f)
                    p.registerLabel = voxcraft::u8("M\xc3\xa9" "dio-Agudo / Contralto");
                else
                    p.registerLabel = "Agudo / Soprano";

                if (p.minF0Hz > 50.0f && p.maxF0Hz >= p.minF0Hz)
                    p.rangeLabel = midiToNoteName(dsp::PitchDetector::hzToMidi(p.minF0Hz))
                                 + " - " + midiToNoteName(dsp::PitchDetector::hzToMidi(p.maxF0Hz));
                else
                    p.rangeLabel = midiToNoteName(dsp::PitchDetector::hzToMidi(p.medianF0Hz));
            }
            else
            {
                p.registerLabel = voxcraft::u8("Registo M\xc3\xa9" "dio");
                p.rangeLabel = "--";
            }

            if (p.lowBoomDb > 4.5f && p.presenceDb < -2.0f)
                p.timbreLabel = "Quente & Cheio";
            else if (p.nasalDb > 2.2f)
                p.timbreLabel = "Nasal / Focado";
            else if (p.presenceDb > 1.5f || p.airDb > -3.0f)
                p.timbreLabel = voxcraft::u8("Brilhante & A\xc3\xa9" "reo");
            else if (p.presenceDb < -6.0f && p.airDb < -11.0f)
                p.timbreLabel = "Escuro / Abafado";
            else
                p.timbreLabel = "Equilibrado";

            if (p.sibilanceDb > -4.5f)
                p.tags.push_back("Sibilant @ " + juce::String(p.sibilancePeakHz / 1000.0f, 1) + "kHz");
            if (p.lowBoomDb > 4.5f || p.subRumbleDb > -3.0f)
                p.tags.push_back("Boomy low-end");
            else if (p.lowBoomDb < -4.5f)
                p.tags.push_back("Thin low-end");
            if (p.mudDb > 2.8f)
                p.tags.push_back("Mud @ " + juce::String(static_cast<int>(p.mudPeakHz)) + "Hz");
            if (p.nasalDb > 2.2f)
                p.tags.push_back("Nasal @ " + juce::String(static_cast<int>(p.nasalPeakHz)) + "Hz");
            if (p.harshDb > 1.8f)
                p.tags.push_back("Harsh @ " + juce::String(p.harshPeakHz / 1000.0f, 1) + "kHz");
            if (p.presenceDb > 1.5f || p.airDb > -3.0f)
                p.tags.push_back("Bright voice");
            else if (p.presenceDb < -6.0f && p.airDb < -11.0f)
                p.tags.push_back("Dark / muffled");
            if (p.dynamicSpreadDb > 6.5f || p.crestFactorDb > 14.0f)
                p.tags.push_back("Big dynamics");
            if (p.noiseFloorDb > -52.0f && p.noiseFloorDb < -15.0f)
                p.tags.push_back("Room noise");
            if (p.keyConfidence > 0.30f)
            {
                const auto& keys = voxcraft::params::keyChoices();
                const char* k = keys[static_cast<size_t>(std::clamp(p.detectedKey, 0, 11))];
                p.tags.push_back(juce::String("Tom ~ ") + k + (p.detectedScale == 1 ? " Maj" : " Min"));
            }
            if (p.tags.empty())
                p.tags.push_back("Balanced vocal");
        }
        return p;
    }

private:
    static juce::String midiToNoteName(float midi)
    {
        if (midi < 20.0f) return "--";
        static constexpr std::array<const char*, 12> names { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const int rounded = static_cast<int>(std::round(midi));
        const int pc = ((rounded % 12) + 12) % 12;
        const int oct = (rounded / 12) - 1;
        return juce::String(names[static_cast<size_t>(pc)]) + juce::String(oct);
    }

    // Pop-Vocal Hybrid Key Estimation (Temperley Vocal Profiles + Diatonic Purity + Phrase-End Cadences)
    void updateKeyEstimation(const dsp::PitchDetector& pitchDet) noexcept
    {
        const auto chroma    = pitchDet.getChromaHistogram();
        const auto cadence   = pitchDet.getPhraseEndChromaHistogram();
        double chromaSum     = 0.0;
        double cadenceSum    = 0.0;
        for (size_t i = 0; i < 12; ++i)
        {
            chromaSum  += static_cast<double>(chroma[i]);
            cadenceSum += static_cast<double>(cadence[i]);
        }
        if (chromaSum <= 3.0)
            return;

        static constexpr std::array<double, 12> kTempMajor { 5.0, 2.0, 3.5, 2.0, 4.5, 4.0, 2.0, 4.5, 2.0, 3.5, 1.5, 4.0 };
        static constexpr std::array<double, 12> kTempMinor { 5.0, 2.0, 3.5, 4.5, 2.0, 4.0, 2.0, 4.5, 3.5, 2.0, 3.0, 2.5 };
        static constexpr std::array<uint16_t, 2> kScaleMask { 0b101010110101u, 0b010110101101u }; // Major, Natural Minor

        std::array<AutoKeyCandidate, 24> allCands {};
        int cIdx = 0;

        for (int k = 0; k < 12; ++k)
        {
            for (int mode = 1; mode <= 2; ++mode)
            {
                const auto& tmpl = (mode == 1) ? kTempMajor : kTempMinor;
                const double meanC = chromaSum / 12.0;
                double meanT = 0.0;
                for (double t : tmpl) meanT += t / 12.0;

                double num = 0.0, denC = 0.0, denT = 0.0;
                for (int i = 0; i < 12; ++i)
                {
                    const double dc = static_cast<double>(chroma[static_cast<size_t>((k + i) % 12)]) - meanC;
                    const double dt = tmpl[static_cast<size_t>(i)] - meanT;
                    num += dc * dt;
                    denC += dc * dc;
                    denT += dt * dt;
                }
                const double corr = (denC > 1e-9 && denT > 1e-9) ? (num / std::sqrt(denC * denT)) : 0.0;

                // Diatonic In-Scale Purity (strongly rejects chromatic accidental mismatches)
                const uint16_t mask = kScaleMask[static_cast<size_t>(mode - 1)];
                double inScaleE = 0.0, outScaleE = 0.0;
                for (int i = 0; i < 12; ++i)
                {
                    const double val = static_cast<double>(chroma[static_cast<size_t>((k + i) % 12)]);
                    if ((mask & static_cast<uint16_t>(1u << i)) != 0u)
                        inScaleE += val;
                    else
                        outScaleE += val;
                }
                const double purity = (inScaleE - 1.35 * outScaleE) / chromaSum;

                // Cadential / Sustained-Tonic Bonus (separates Major vs Relative Minor!)
                double tonicDomBonus = 0.0;
                if (cadenceSum > 0.5)
                {
                    const double cadTonic = static_cast<double>(cadence[static_cast<size_t>(k % 12)]);
                    const double cadDom   = static_cast<double>(cadence[static_cast<size_t>((k + 7) % 12)]);
                    tonicDomBonus = (cadTonic + 0.45 * cadDom) / cadenceSum;
                }
                else
                {
                    // Fallback weak tonic/fifth cue when phrase breaks haven't happened yet (e.g. continuous sine test)
                    const double c0 = static_cast<double>(chroma[static_cast<size_t>(k % 12)]);
                    const double c7 = static_cast<double>(chroma[static_cast<size_t>((k + 7) % 12)]);
                    tonicDomBonus = (c0 + 0.4 * c7) / chromaSum * 0.45;
                }

                const float score = static_cast<float>(std::clamp(0.45 * corr + 0.35 * purity + 0.25 * tonicDomBonus, 0.0, 1.0));
                allCands[static_cast<size_t>(cIdx++)] = { k, mode, score };
            }
        }

        std::sort(allCands.begin(), allCands.end(), [](const AutoKeyCandidate& a, const AutoKeyCandidate& b) {
            return a.confidence > b.confidence;
        });

        aKey.store(allCands[0].key, std::memory_order_relaxed);
        aScale.store(allCands[0].scale, std::memory_order_relaxed);
        aKeyConf.store(allCands[0].confidence, std::memory_order_relaxed);

        for (size_t i = 0; i < 3; ++i)
        {
            aKeyTopKey[i].store(allCands[i].key, std::memory_order_relaxed);
            aKeyTopScale[i].store(allCands[i].scale, std::memory_order_relaxed);
            aKeyTopConf[i].store(allCands[i].confidence, std::memory_order_relaxed);
        }
        aKeyHasResult.store(allCands[0].confidence > 0.16f, std::memory_order_relaxed);
    }

    void clearLocalAccumulators() noexcept
    {
        std::fill(fftRing.begin(), fftRing.end(), 0.0f);
        fftRingWrite = 0;
        fftSamplesSinceHop = 0;
        frameCount = 0;
        rmsWindowCount = 0;
        rmsBlockSamples = 0;
        rmsBlockSumSq = 0.0;
        kBlockSumSq = 0.0;
        sumVoicedRmsSq = 0.0;
        sumVoicedKSq = 0.0;
        voicedBlockCount = 0;
        maxPeak = 0.0f;
        noiseFloorMin = 1.0f;
        rmsDbSum = 0.0;
        rmsDbSqSum = 0.0;
        bandAccum.fill(0.0);

        mudPeakHzAccum = 0.0; mudWeightSum = 0.0;
        nasalPeakHzAccum = 0.0; nasalWeightSum = 0.0;
        harshPeakHzAccum = 0.0; harshWeightSum = 0.0;
        sibPeakHzAccum = 0.0; sibPeakWeightSum = 0.0;
        centroidAccum = 0.0; centroidWeight = 0.0;
        breathRatioAccum = 0.0; breathFrames = 0;

        f0Hist.fill(0.0);
        f0TotalWeight = 0.0;
        prevF0Midi = 0.0f;
        vibDeltaAccum = 0.0;
        vibCount = 0;
        stabInBandCount = 0;
        stabTotalCount = 0;
    }

    void resetMeasurementAccumulators() noexcept
    {
        clearLocalAccumulators();

        aHasSignal.store(false, std::memory_order_relaxed);
        aAnalyzedSec.store(0.0f, std::memory_order_relaxed);
        aRecInputTrimDb.store(0.0f, std::memory_order_relaxed);
        aIntLufs.store(-60.0f, std::memory_order_relaxed);
        aAvgRmsDb.store(-60.0f, std::memory_order_relaxed);
        aPeakDb.store(-60.0f, std::memory_order_relaxed);
        aCrestDb.store(10.0f, std::memory_order_relaxed);
        aDynSpreadDb.store(6.0f, std::memory_order_relaxed);
        aNoiseFloorDb.store(-72.0f, std::memory_order_relaxed);

        static constexpr std::array<float, 10> defBands { -12.f, 0.f, 0.f, 0.f, -2.f, 0.f, 0.f, -4.f, -6.f, -10.f };
        for (size_t i = 0; i < 10; ++i)
            aBandDb[i].store(defBands[i], std::memory_order_relaxed);

        aMudPeakHz.store(340.0f, std::memory_order_relaxed);
        aNasalPeakHz.store(1050.0f, std::memory_order_relaxed);
        aHarshPeakHz.store(3800.0f, std::memory_order_relaxed);
        aSibPeakHz.store(6800.0f, std::memory_order_relaxed);
        aCentroidHz.store(1850.0f, std::memory_order_relaxed);
        aBreathPct.store(18.0f, std::memory_order_relaxed);
        aMedianF0.store(0.0f, std::memory_order_relaxed);
        aMinF0.store(0.0f, std::memory_order_relaxed);
        aMaxF0.store(0.0f, std::memory_order_relaxed);
        aPitchStabPct.store(0.0f, std::memory_order_relaxed);
        aVibDepthCents.store(0.0f, std::memory_order_relaxed);
        aRecVoiceType.store(0, std::memory_order_relaxed);
        aKey.store(0, std::memory_order_relaxed);
        aScale.store(2, std::memory_order_relaxed);
        aKeyConf.store(0.0f, std::memory_order_relaxed);
    }

    void processFftFrame(const dsp::PitchDetector& pitchDet)
    {
        double sq = 0.0;
        for (int i = 0; i < kFftSize; ++i)
        {
            const float s = fftRing[static_cast<size_t>((fftRingWrite + i) % kFftSize)] * window[static_cast<size_t>(i)];
            fftBuf[static_cast<size_t>(i)] = s;
            sq += static_cast<double>(s) * static_cast<double>(s);
        }
        const float frameRms = static_cast<float>(std::sqrt(sq / static_cast<double>(kFftSize)));
        if (frameRms < 0.004f)
            return;

        std::fill(fftBuf.begin() + kFftSize, fftBuf.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform(fftBuf.data());

        const float binHz = static_cast<float>(sampleRate / static_cast<double>(kFftSize));
        const int maxBin = kFftSize / 2;

        std::array<double, 10> bEnergy {};
        std::array<int, 10> bCount {};

        float bestMudMag = 0.0f, bestMudHz = 340.0f;
        float bestNasalMag = 0.0f, bestNasalHz = 1050.0f;
        float bestHarshMag = 0.0f, bestHarshHz = 3800.0f;
        float bestSibMag = 0.0f, bestSibHz = 6800.0f;
        double frameMagSum = 0.0, frameWeightedFreq = 0.0;

        for (int b = 1; b < maxBin; ++b)
        {
            const float freq = static_cast<float>(b) * binHz;
            const float mag  = fftBuf[static_cast<size_t>(b)];
            const double e   = static_cast<double>(mag) * static_cast<double>(mag);

            if (freq >= 60.0f && freq <= 16000.0f)
            {
                frameMagSum += static_cast<double>(mag);
                frameWeightedFreq += static_cast<double>(freq) * static_cast<double>(mag);
            }

            if      (freq >= 20.0f    && freq < 80.0f)    { bEnergy[0] += e; ++bCount[0]; }
            else if (freq >= 80.0f    && freq < 220.0f)   { bEnergy[1] += e; ++bCount[1]; }
            else if (freq >= 220.0f   && freq < 500.0f)   { bEnergy[2] += e; ++bCount[2]; }
            else if (freq >= 500.0f   && freq < 800.0f)   { bEnergy[3] += e; ++bCount[3]; }
            else if (freq >= 800.0f   && freq < 1400.0f)  { bEnergy[4] += e; ++bCount[4]; }
            else if (freq >= 1400.0f  && freq < 2500.0f)  { bEnergy[5] += e; ++bCount[5]; }
            else if (freq >= 2500.0f  && freq < 4500.0f)  { bEnergy[6] += e; ++bCount[6]; }
            else if (freq >= 5000.0f  && freq < 10500.0f) { bEnergy[8] += e; ++bCount[8]; }
            else if (freq >= 10500.0f && freq < 18000.0f) { bEnergy[9] += e; ++bCount[9]; }

            if (freq >= 3000.0f && freq < 5500.0f)        { bEnergy[7] += e; ++bCount[7]; }

            if (freq >= 220.0f && freq <= 520.0f && mag > bestMudMag)     { bestMudMag = mag;   bestMudHz = freq; }
            if (freq >= 750.0f && freq <= 1450.0f && mag > bestNasalMag)  { bestNasalMag = mag; bestNasalHz = freq; }
            if (freq >= 2800.0f && freq <= 5200.0f && mag > bestHarshMag) { bestHarshMag = mag; bestHarshHz = freq; }
            if (freq >= 4600.0f && freq <= 10200.0f && mag > bestSibMag)  { bestSibMag = mag;   bestSibHz = freq; }
        }

        ++frameCount;
        for (int i = 0; i < 10; ++i)
        {
            if (bCount[static_cast<size_t>(i)] > 0)
                bandAccum[static_cast<size_t>(i)] += bEnergy[static_cast<size_t>(i)] / static_cast<double>(bCount[static_cast<size_t>(i)]);
        }

        if (bestMudMag > 0.01f)   { mudPeakHzAccum += bestMudHz * bestMudMag; mudWeightSum += bestMudMag; }
        if (bestNasalMag > 0.01f) { nasalPeakHzAccum += bestNasalHz * bestNasalMag; nasalWeightSum += bestNasalMag; }
        if (bestHarshMag > 0.01f) { harshPeakHzAccum += bestHarshHz * bestHarshMag; harshWeightSum += bestHarshMag; }
        if (bestSibMag > 0.01f)   { sibPeakHzAccum += bestSibHz * bestSibMag; sibPeakWeightSum += bestSibMag; }

        if (frameMagSum > 1e-6)
        {
            centroidAccum += frameWeightedFreq;
            centroidWeight += frameMagSum;
        }

        const double totalHighE = bEnergy[8] + bEnergy[9];
        const double totalLowE  = std::max(1e-9, bEnergy[1] + bEnergy[2] + bEnergy[5]);
        breathRatioAccum += std::clamp(totalHighE / totalLowE, 0.0, 2.0);
        ++breathFrames;

        const auto est = pitchDet.getEstimate();
        if (est.voiced && est.frequencyHz > 52.0f)
        {
            const int mBin = std::clamp(static_cast<int>(std::round(est.midiNote)) - kF0MinMidi, 0, kF0Bins - 1);
            f0Hist[static_cast<size_t>(mBin)] += static_cast<double>(est.confidence);
            f0TotalWeight += static_cast<double>(est.confidence);

            if (prevF0Midi > 20.0f && std::abs(est.midiNote - prevF0Midi) < 1.5f)
            {
                const float diffCents = std::abs(est.midiNote - prevF0Midi) * 100.0f;
                vibDeltaAccum += static_cast<double>(diffCents);
                ++vibCount;
                if (diffCents < 35.0f)
                    ++stabInBandCount;
                ++stabTotalCount;
            }
            prevF0Midi = est.midiNote;
        }

        const float avgRms = (voicedBlockCount > 0)
            ? static_cast<float>(std::sqrt(sumVoicedRmsSq / static_cast<double>(voicedBlockCount)))
            : frameRms;
        const float avgRmsDb = 20.0f * std::log10(std::max(1e-5f, avgRms));
        const float peakDb   = 20.0f * std::log10(std::max(1e-5f, maxPeak));
        const float crestDb  = std::max(0.0f, peakDb - avgRmsDb);

        float spreadDb = 5.0f;
        if (rmsWindowCount > 2)
        {
            const double mean = rmsDbSum / static_cast<double>(rmsWindowCount);
            const double var  = std::max(0.0, (rmsDbSqSum / static_cast<double>(rmsWindowCount)) - mean * mean);
            spreadDb = static_cast<float>(2.0 * std::sqrt(var));
        }

        const float noiseDb = (noiseFloorMin < 0.9f)
            ? 20.0f * std::log10(std::max(1e-5f, noiseFloorMin))
            : -72.0f;

        const double midRef = std::max(1e-9, bandAccum[5]);
        for (size_t i = 0; i < 10; ++i)
        {
            const double ratio = std::max(1e-9, bandAccum[i]) / midRef;
            aBandDb[i].store(static_cast<float>(10.0 * std::log10(ratio)), std::memory_order_relaxed);
        }

        aHasSignal.store(true, std::memory_order_relaxed);
        aPeakDb.store(peakDb, std::memory_order_relaxed);
        aCrestDb.store(crestDb, std::memory_order_relaxed);
        aDynSpreadDb.store(spreadDb, std::memory_order_relaxed);
        aNoiseFloorDb.store(noiseDb, std::memory_order_relaxed);
        aRecInputTrimDb.store(std::clamp(-18.0f - avgRmsDb, -12.0f, 16.0f), std::memory_order_relaxed);

        if (mudWeightSum > 0.0)     aMudPeakHz.store(static_cast<float>(mudPeakHzAccum / mudWeightSum), std::memory_order_relaxed);
        if (nasalWeightSum > 0.0)   aNasalPeakHz.store(static_cast<float>(nasalPeakHzAccum / nasalWeightSum), std::memory_order_relaxed);
        if (harshWeightSum > 0.0)   aHarshPeakHz.store(static_cast<float>(harshPeakHzAccum / harshWeightSum), std::memory_order_relaxed);
        if (sibPeakWeightSum > 0.0) aSibPeakHz.store(static_cast<float>(sibPeakHzAccum / sibPeakWeightSum), std::memory_order_relaxed);
        if (centroidWeight > 0.0)   aCentroidHz.store(static_cast<float>(centroidAccum / centroidWeight), std::memory_order_relaxed);
        if (breathFrames > 0)       aBreathPct.store(static_cast<float>(std::clamp((breathRatioAccum / breathFrames) * 52.0, 4.0, 95.0)), std::memory_order_relaxed);

        if (f0TotalWeight > 1.0)
        {
            auto percentileMidi = [&](double frac) -> float
            {
                const double tgt = f0TotalWeight * frac;
                double acc = 0.0;
                for (int b = 0; b < kF0Bins; ++b)
                {
                    acc += f0Hist[static_cast<size_t>(b)];
                    if (acc >= tgt)
                        return static_cast<float>(kF0MinMidi + b);
                }
                return static_cast<float>(kF0MinMidi + kF0Bins / 2);
            };

            const float medMidi = percentileMidi(0.50);
            const float lowMidi = percentileMidi(0.10);
            const float highMidi = percentileMidi(0.90);
            const float medHz = dsp::PitchDetector::midiToHz(medMidi);

            aMedianF0.store(medHz, std::memory_order_relaxed);
            aMinF0.store(dsp::PitchDetector::midiToHz(lowMidi), std::memory_order_relaxed);
            aMaxF0.store(dsp::PitchDetector::midiToHz(highMidi), std::memory_order_relaxed);

            const int recVt = (medHz >= 255.0f) ? 1 : ((medHz >= 145.0f) ? 2 : 3);
            aRecVoiceType.store(recVt, std::memory_order_relaxed);

            if (vibCount > 0)
                aVibDepthCents.store(static_cast<float>(std::clamp((vibDeltaAccum / vibCount) * 2.2, 5.0, 140.0)), std::memory_order_relaxed);
            if (stabTotalCount > 0)
                aPitchStabPct.store(static_cast<float>(std::clamp(100.0 * static_cast<double>(stabInBandCount) / static_cast<double>(stabTotalCount), 20.0, 99.0)), std::memory_order_relaxed);
        }

        updateKeyEstimation(pitchDet);
    }

    double sampleRate = 48000.0;
    juce::dsp::FFT fft;
    KWeightFilter kWeight;

    std::vector<float> fftRing;
    std::vector<float> fftBuf;
    std::vector<float> window;
    int fftRingWrite = 0;
    int fftSamplesSinceHop = 0;
    int frameCount = 0;

    int rmsBlockSamples = 0;
    double rmsBlockSumSq = 0.0;
    double kBlockSumSq = 0.0;
    double sumVoicedRmsSq = 0.0;
    double sumVoicedKSq = 0.0;
    int voicedBlockCount = 0;
    int rmsWindowCount = 0;
    double rmsDbSum = 0.0;
    double rmsDbSqSum = 0.0;
    float maxPeak = 0.0f;
    float noiseFloorMin = 1.0f;

    std::array<double, 10> bandAccum {};
    double mudPeakHzAccum = 0.0, mudWeightSum = 0.0;
    double nasalPeakHzAccum = 0.0, nasalWeightSum = 0.0;
    double harshPeakHzAccum = 0.0, harshWeightSum = 0.0;
    double sibPeakHzAccum = 0.0, sibPeakWeightSum = 0.0;
    double centroidAccum = 0.0, centroidWeight = 0.0;
    double breathRatioAccum = 0.0;
    int breathFrames = 0;

    std::array<double, kF0Bins> f0Hist {};
    double f0TotalWeight = 0.0;
    float prevF0Midi = 0.0f;
    double vibDeltaAccum = 0.0;
    int vibCount = 0;
    int stabInBandCount = 0;
    int stabTotalCount = 0;
    int akActiveBlocks = 0;

    std::array<float, kWaveCap> waveBuffer {};
    std::atomic<uint32_t> waveWritePos { 0 };

    std::atomic<bool>  resetRequested  { false };
    std::atomic<bool>  aAkResetReq     { false };
    std::atomic<int>   aScanState      { 0 };
    std::atomic<bool>  aScanLocked     { false };
    std::atomic<float> aScanTargetSec  { 8.0f };
    std::atomic<bool>  aManualScan     { false };
    std::atomic<bool>  aVoiceActive    { false };
    std::atomic<float> aRecInputTrimDb { 0.0f };

    std::atomic<int>   aKeyScanState      { 0 };
    std::atomic<float> aKeyScanTargetSec  { 5.0f };
    std::atomic<float> aKeyScanElapsedSec { 0.0f };
    std::atomic<bool>  aKeyHasResult      { false };
    std::array<std::atomic<int>, 3>   aKeyTopKey {};
    std::array<std::atomic<int>, 3>   aKeyTopScale { { { 2 }, { 1 }, { 2 } } };
    std::array<std::atomic<float>, 3> aKeyTopConf {};

    std::atomic<bool>  aHasSignal      { false };
    std::atomic<float> aAnalyzedSec    { 0.0f };
    std::atomic<float> aIntLufs        { -60.0f };
    std::atomic<float> aAvgRmsDb       { -60.0f };
    std::atomic<float> aPeakDb         { -60.0f };
    std::atomic<float> aCrestDb        { 10.0f };
    std::atomic<float> aDynSpreadDb    { 6.0f };
    std::atomic<float> aNoiseFloorDb   { -72.0f };
    std::array<std::atomic<float>, 10> aBandDb {};

    std::atomic<float> aMudPeakHz      { 340.0f };
    std::atomic<float> aNasalPeakHz    { 1050.0f };
    std::atomic<float> aHarshPeakHz    { 3800.0f };
    std::atomic<float> aSibPeakHz      { 6800.0f };
    std::atomic<float> aCentroidHz     { 1850.0f };
    std::atomic<float> aBreathPct      { 18.0f };

    std::atomic<float> aMedianF0       { 0.0f };
    std::atomic<float> aMinF0          { 0.0f };
    std::atomic<float> aMaxF0          { 0.0f };
    std::atomic<float> aPitchStabPct   { 0.0f };
    std::atomic<float> aVibDepthCents  { 0.0f };
    std::atomic<int>   aRecVoiceType   { 0 };
    std::atomic<int>   aKey            { 0 };
    std::atomic<int>   aScale          { 2 };
    std::atomic<float> aKeyConf        { 0.0f };
};

} // namespace voxcraft::ai
