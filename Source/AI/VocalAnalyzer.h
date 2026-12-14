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

struct VocalProfile
{
    bool      hasSignal              = false;
    ScanState scanState              = ScanState::Idle;
    float     scanProgress01         = 0.0f;
    float     scanTargetSeconds      = 5.0f;
    bool      voiceCurrentlyActive   = false;
    float     recommendedInputTrimDb = 0.0f;

    float analyzedSeconds  = 0.0f;
    float avgRmsDb         = -60.0f;
    float peakDb           = -60.0f;
    float crestFactorDb    = 10.0f;
    float dynamicSpreadDb  = 6.0f;
    float noiseFloorDb     = -72.0f;

    // Spectral balance relative to midrange (550-2000 Hz) in dB
    float subRumbleDb      = -12.0f; // 20-95 Hz
    float lowBoomDb        = 0.0f;   // 95-260 Hz
    float mudDb            = 0.0f;   // 260-550 Hz
    float presenceDb       = 0.0f;   // 2000-4500 Hz
    float sibilanceDb      = -6.0f;  // 4500-10500 Hz
    float airDb            = -10.0f; // 10500-17500 Hz
    float sibilancePeakHz  = 6800.0f;

    float medianF0Hz       = 0.0f;
    int   detectedKey      = 0;      // 0..11 (C..B)
    int   detectedScale    = 2;      // 1=Major, 2=Minor
    float keyConfidence    = 0.0f;

    juce::String registerLabel;
    std::vector<juce::String> tags;

    juce::String describeForAI() const
    {
        if (! hasSignal)
            return "No vocal audio has played through the plugin yet. Use clean, balanced baseline assumptions and inform the user they can click 'Analisar Voz (5s)' and press Play for voice-tailored compensation.";

        juce::String s;
        s << "Analyzed vocal duration: " << juce::String(analyzedSeconds, 1) << "s\n";
        s << "Levels: Avg RMS " << juce::String(avgRmsDb, 1) << " dBFS, Peak " << juce::String(peakDb, 1)
          << " dBFS, Crest/Transients " << juce::String(crestFactorDb, 1) << " dB, Dynamic Jumps "
          << juce::String(dynamicSpreadDb, 1) << " dB, Noise Floor " << juce::String(noiseFloorDb, 1) << " dBFS"
          << ", Recommended Input Trim " << juce::String(recommendedInputTrimDb, 1) << " dB\n";
        s << "Spectral Balance vs Midrange (dB): Rumble(20-95Hz)=" << juce::String(subRumbleDb, 1)
          << ", LowBoom(95-260Hz)=" << juce::String(lowBoomDb, 1)
          << ", Mud(260-550Hz)=" << juce::String(mudDb, 1)
          << ", Presence(2-4.5kHz)=" << juce::String(presenceDb, 1)
          << ", Sibilance(4.5-10.5kHz)=" << juce::String(sibilanceDb, 1)
          << " (peak @ " << juce::String(static_cast<int>(sibilancePeakHz)) << " Hz)"
          << ", Air(10.5-17.5kHz)=" << juce::String(airDb, 1) << "\n";

        if (medianF0Hz > 58.0f)
            s << "Vocal Register Median F0: " << juce::String(medianF0Hz, 1) << " Hz (" << registerLabel << ")\n";
        if (keyConfidence > 0.25f)
        {
            const auto& keys = voxcraft::params::keyChoices();
            const char* keyName = keys[static_cast<size_t>(std::clamp(detectedKey, 0, 11))];
            const char* scaleName = (detectedScale == 1) ? "Major" : "Minor";
            s << "Detected Pitch Center: ~" << keyName << " " << scaleName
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

class VocalAnalyzer
{
public:
    static constexpr int kFftOrder = 10;
    static constexpr int kFftSize  = 1 << kFftOrder; // 1024
    static constexpr int kWaveCap  = 256;

    VocalAnalyzer() : fft(kFftOrder) {}

    void prepare(double newSampleRate)
    {
        sampleRate = std::max(8000.0, newSampleRate);
        fftBuf.assign(static_cast<size_t>(kFftSize * 2), 0.0f);
        window.assign(static_cast<size_t>(kFftSize), 0.0f);
        for (int i = 0; i < kFftSize; ++i)
            window[static_cast<size_t>(i)] = 0.5f - 0.5f * std::cos(2.0f * 3.1415926535f * static_cast<float>(i) / static_cast<float>(kFftSize - 1));

        reset();
    }

    void reset()
    {
        resetMeasurementAccumulators();
        aScanState.store(static_cast<int>(ScanState::Idle), std::memory_order_relaxed);
        aScanLocked.store(false, std::memory_order_relaxed);
        aScanTargetSec.store(5.0f, std::memory_order_relaxed);
        aVoiceActive.store(false, std::memory_order_relaxed);
        waveBuffer.fill(0.0f);
        waveWritePos.store(0, std::memory_order_relaxed);
    }

    void startGuidedScan(float durationSec = 5.0f)
    {
        aScanLocked.store(false, std::memory_order_relaxed);
        aScanState.store(static_cast<int>(ScanState::Idle), std::memory_order_relaxed);
        resetMeasurementAccumulators();
        aScanTargetSec.store(std::clamp(durationSec, 0.5f, 15.0f), std::memory_order_relaxed);
        resetRequested.store(true, std::memory_order_release);
        aScanState.store(static_cast<int>(ScanState::Scanning), std::memory_order_release);
    }

    void cancelGuidedScan()
    {
        aScanLocked.store(false, std::memory_order_relaxed);
        aScanState.store(static_cast<int>(ScanState::Idle), std::memory_order_relaxed);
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

    // Audio-thread lock-free entry point
    void pushAudio(const float* mono, int numSamples, dsp::PitchDetector& pitchDet)
    {
        if (numSamples <= 0 || window.empty())
            return;

        // Clear audio-thread accumulators cleanly if a new Guided Scan started
        if (resetRequested.exchange(false, std::memory_order_acquire))
        {
            clearLocalAccumulators();
            pitchDet.resetChromaHistogram();
        }

        // Always update oscilloscope ring buffer (every 4th sample keeps ~21ms visible at 256 pts)
        uint32_t wIdx = waveWritePos.load(std::memory_order_relaxed);
        for (int i = 0; i < numSamples; i += 2)
        {
            waveBuffer[wIdx & (kWaveCap - 1)] = mono[i];
            ++wIdx;
        }
        waveWritePos.store(wIdx, std::memory_order_release);

        const int stateInt = aScanState.load(std::memory_order_relaxed);
        const bool locked  = aScanLocked.load(std::memory_order_relaxed);
        const int rmsWinLen = std::max(256, static_cast<int>(sampleRate * 0.05)); // 50 ms RMS frames

        for (int i = 0; i < numSamples; ++i)
        {
            const float s = mono[i];
            const float absS = std::abs(s);

            if (! locked && absS > maxPeak)
                maxPeak = absS;

            rmsBlockSumSq += static_cast<double>(s) * static_cast<double>(s);
            ++rmsBlockSamples;

            if (rmsBlockSamples >= rmsWinLen)
            {
                const float blockRms = static_cast<float>(std::sqrt(rmsBlockSumSq / static_cast<double>(rmsBlockSamples)));
                const float blockDb  = 20.0f * std::log10(std::max(1e-5f, blockRms));
                rmsBlockSumSq = 0.0;
                rmsBlockSamples = 0;

                const bool activeNow = (blockRms > 0.004f); // > -48 dBFS active singing/speech
                aVoiceActive.store(activeNow, std::memory_order_relaxed);

                if (locked)
                    continue;

                if (blockRms > 0.0001f && blockRms < 0.05f && blockRms < noiseFloorMin)
                    noiseFloorMin = 0.7f * noiseFloorMin + 0.3f * blockRms;

                if (activeNow)
                {
                    ++voicedBlockCount;
                    sumVoicedRmsSq += static_cast<double>(blockRms) * static_cast<double>(blockRms);
                    rmsDbSum += static_cast<double>(blockDb);
                    rmsDbSqSum += static_cast<double>(blockDb) * static_cast<double>(blockDb);
                    ++rmsWindowCount;

                    const float sec = static_cast<float>(voicedBlockCount) * 0.05f;
                    aHasSignal.store(true, std::memory_order_relaxed);
                    aAnalyzedSec.store(sec, std::memory_order_relaxed);

                    const float avgRms = static_cast<float>(std::sqrt(sumVoicedRmsSq / static_cast<double>(voicedBlockCount)));
                    const float avgDb  = 20.0f * std::log10(std::max(1e-5f, avgRms));
                    aAvgRmsDb.store(avgDb, std::memory_order_relaxed);
                    aRecInputTrimDb.store(std::clamp(-18.0f - avgDb, -12.0f, 16.0f), std::memory_order_relaxed);

                    if (stateInt == static_cast<int>(ScanState::Scanning)
                        && sec >= aScanTargetSec.load(std::memory_order_relaxed))
                    {
                        aScanLocked.store(true, std::memory_order_relaxed);
                        aScanState.store(static_cast<int>(ScanState::Complete), std::memory_order_release);
                    }
                }
            }

            if (locked)
                continue;

            fftBuf[static_cast<size_t>(fftWritePos)] = s * window[static_cast<size_t>(fftWritePos)];
            ++fftWritePos;

            if (fftWritePos >= kFftSize)
            {
                fftWritePos = 0;
                processFftFrame(pitchDet);
            }
        }
    }

    // Overload taking const PitchDetector& for compatibility
    void pushAudio(const float* mono, int numSamples, const dsp::PitchDetector& pitchDet)
    {
        pushAudio(mono, numSamples, const_cast<dsp::PitchDetector&>(pitchDet));
    }

    // UI/Background-thread lock-free read
    VocalProfile getProfile() const
    {
        VocalProfile p;
        p.hasSignal              = aHasSignal.load(std::memory_order_relaxed);
        p.scanState              = getScanState();
        p.scanTargetSeconds      = aScanTargetSec.load(std::memory_order_relaxed);
        p.scanProgress01         = getScanProgress01();
        p.voiceCurrentlyActive   = aVoiceActive.load(std::memory_order_relaxed);
        p.recommendedInputTrimDb = aRecInputTrimDb.load(std::memory_order_relaxed);

        p.analyzedSeconds = aAnalyzedSec.load(std::memory_order_relaxed);
        p.avgRmsDb        = aAvgRmsDb.load(std::memory_order_relaxed);
        p.peakDb          = aPeakDb.load(std::memory_order_relaxed);
        p.crestFactorDb   = aCrestDb.load(std::memory_order_relaxed);
        p.dynamicSpreadDb = aDynSpreadDb.load(std::memory_order_relaxed);
        p.noiseFloorDb    = aNoiseFloorDb.load(std::memory_order_relaxed);
        p.subRumbleDb     = aSubDb.load(std::memory_order_relaxed);
        p.lowBoomDb       = aLowDb.load(std::memory_order_relaxed);
        p.mudDb           = aMudDb.load(std::memory_order_relaxed);
        p.presenceDb      = aPresDb.load(std::memory_order_relaxed);
        p.sibilanceDb     = aSibDb.load(std::memory_order_relaxed);
        p.airDb           = aAirDb.load(std::memory_order_relaxed);
        p.sibilancePeakHz = aSibPeakHz.load(std::memory_order_relaxed);
        p.medianF0Hz      = aMedianF0.load(std::memory_order_relaxed);
        p.detectedKey     = aKey.load(std::memory_order_relaxed);
        p.detectedScale   = aScale.load(std::memory_order_relaxed);
        p.keyConfidence   = aKeyConf.load(std::memory_order_relaxed);

        if (p.hasSignal)
        {
            if (p.medianF0Hz > 58.0f)
            {
                if (p.medianF0Hz < 135.0f)
                    p.registerLabel = voxcraft::u8("Grave / Bar\xc3\xadtono");
                else if (p.medianF0Hz < 195.0f)
                    p.registerLabel = voxcraft::u8("M\xc3\xa9""dio / Tenor");
                else if (p.medianF0Hz < 270.0f)
                    p.registerLabel = voxcraft::u8("M\xc3\xa9""dio-Agudo / Contralto");
                else
                    p.registerLabel = "Agudo / Soprano";
            }
            else
            {
                p.registerLabel = voxcraft::u8("Registo M\xc3\xa9""dio");
            }

            if (p.sibilanceDb > -4.5f)
                p.tags.push_back("Sibilant @ " + juce::String(p.sibilancePeakHz / 1000.0f, 1) + "kHz");

            if (p.lowBoomDb > 4.5f || p.subRumbleDb > -3.0f)
                p.tags.push_back("Boomy low-end");
            else if (p.lowBoomDb < -4.5f)
                p.tags.push_back("Thin low-end");

            if (p.mudDb > 3.0f)
                p.tags.push_back("Boxy mids");

            if (p.presenceDb > 1.5f || p.airDb > -3.0f)
                p.tags.push_back("Bright voice");
            else if (p.presenceDb < -6.5f && p.airDb < -12.0f)
                p.tags.push_back("Dark / muffled");

            if (p.dynamicSpreadDb > 6.5f || p.crestFactorDb > 14.0f)
                p.tags.push_back("Big dynamics");

            if (p.noiseFloorDb > -52.0f && p.noiseFloorDb < -15.0f)
                p.tags.push_back("Room noise");

            if (p.keyConfidence > 0.35f)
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
    void clearLocalAccumulators() noexcept
    {
        fftWritePos = 0;
        frameCount = 0;
        rmsWindowCount = 0;
        rmsBlockSamples = 0;
        rmsBlockSumSq = 0.0;
        sumVoicedRmsSq = 0.0;
        voicedBlockCount = 0;
        maxPeak = 0.0f;
        noiseFloorMin = 1.0f;
        rmsDbSum = 0.0;
        rmsDbSqSum = 0.0;
        bandAccum.fill(0.0);
        sibPeakHzAccum = 0.0;
        sibPeakWeightSum = 0.0;
        f0Accum = 0.0;
        f0Count = 0;
    }

    void resetMeasurementAccumulators() noexcept
    {
        clearLocalAccumulators();

        aHasSignal.store(false, std::memory_order_relaxed);
        aAnalyzedSec.store(0.0f, std::memory_order_relaxed);
        aRecInputTrimDb.store(0.0f, std::memory_order_relaxed);
        aAvgRmsDb.store(-60.0f, std::memory_order_relaxed);
        aPeakDb.store(-60.0f, std::memory_order_relaxed);
        aCrestDb.store(10.0f, std::memory_order_relaxed);
        aDynSpreadDb.store(6.0f, std::memory_order_relaxed);
        aNoiseFloorDb.store(-72.0f, std::memory_order_relaxed);
        aSubDb.store(-12.0f, std::memory_order_relaxed);
        aLowDb.store(0.0f, std::memory_order_relaxed);
        aMudDb.store(0.0f, std::memory_order_relaxed);
        aPresDb.store(0.0f, std::memory_order_relaxed);
        aSibDb.store(-6.0f, std::memory_order_relaxed);
        aAirDb.store(-10.0f, std::memory_order_relaxed);
        aSibPeakHz.store(6800.0f, std::memory_order_relaxed);
        aMedianF0.store(0.0f, std::memory_order_relaxed);
        aKey.store(0, std::memory_order_relaxed);
        aScale.store(2, std::memory_order_relaxed);
        aKeyConf.store(0.0f, std::memory_order_relaxed);
    }

    void processFftFrame(const dsp::PitchDetector& pitchDet)
    {
        double sq = 0.0;
        for (int i = 0; i < kFftSize; ++i)
            sq += static_cast<double>(fftBuf[static_cast<size_t>(i)]) * static_cast<double>(fftBuf[static_cast<size_t>(i)]);
        const float frameRms = static_cast<float>(std::sqrt(sq / static_cast<double>(kFftSize)));
        if (frameRms < 0.004f)
            return;

        std::fill(fftBuf.begin() + kFftSize, fftBuf.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform(fftBuf.data());

        const float binHz = static_cast<float>(sampleRate / static_cast<double>(kFftSize));
        const int maxBin = kFftSize / 2;

        std::array<double, 7> bEnergy {};
        std::array<int, 7> bCount {};
        float bestSibMag = 0.0f;
        float bestSibHz  = 6800.0f;

        for (int b = 1; b < maxBin; ++b)
        {
            const float freq = static_cast<float>(b) * binHz;
            const float mag  = fftBuf[static_cast<size_t>(b)];
            const double e   = static_cast<double>(mag) * static_cast<double>(mag);

            int bandIdx = -1;
            if      (freq >= 20.0f    && freq < 95.0f)    bandIdx = 0;
            else if (freq >= 95.0f    && freq < 260.0f)   bandIdx = 1;
            else if (freq >= 260.0f   && freq < 550.0f)   bandIdx = 2;
            else if (freq >= 550.0f   && freq < 2000.0f)  bandIdx = 3;
            else if (freq >= 2000.0f  && freq < 4500.0f)  bandIdx = 4;
            else if (freq >= 4500.0f  && freq < 10500.0f) bandIdx = 5;
            else if (freq >= 10500.0f && freq < 17500.0f) bandIdx = 6;

            if (bandIdx >= 0)
            {
                bEnergy[static_cast<size_t>(bandIdx)] += e;
                ++bCount[static_cast<size_t>(bandIdx)];
            }

            if (freq >= 4200.0f && freq <= 10200.0f && mag > bestSibMag)
            {
                bestSibMag = mag;
                bestSibHz  = freq;
            }
        }

        ++frameCount;
        for (int i = 0; i < 7; ++i)
        {
            if (bCount[static_cast<size_t>(i)] > 0)
                bandAccum[static_cast<size_t>(i)] += bEnergy[static_cast<size_t>(i)] / static_cast<double>(bCount[static_cast<size_t>(i)]);
        }

        if (bestSibMag > 0.01f)
        {
            sibPeakHzAccum += static_cast<double>(bestSibHz) * static_cast<double>(bestSibMag);
            sibPeakWeightSum += static_cast<double>(bestSibMag);
        }

        const auto est = pitchDet.getEstimate();
        if (est.voiced && est.frequencyHz > 58.0f)
        {
            f0Accum += static_cast<double>(est.frequencyHz);
            ++f0Count;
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

        const double midRef = std::max(1e-9, bandAccum[3]);
        auto relDb = [&](int idx) -> float
        {
            const double ratio = std::max(1e-9, bandAccum[static_cast<size_t>(idx)]) / midRef;
            return static_cast<float>(10.0 * std::log10(ratio));
        };

        aHasSignal.store(true, std::memory_order_relaxed);
        aPeakDb.store(peakDb, std::memory_order_relaxed);
        aCrestDb.store(crestDb, std::memory_order_relaxed);
        aDynSpreadDb.store(spreadDb, std::memory_order_relaxed);
        aNoiseFloorDb.store(noiseDb, std::memory_order_relaxed);
        aRecInputTrimDb.store(std::clamp(-18.0f - avgRmsDb, -12.0f, 16.0f), std::memory_order_relaxed);

        aSubDb.store(relDb(0), std::memory_order_relaxed);
        aLowDb.store(relDb(1), std::memory_order_relaxed);
        aMudDb.store(relDb(2), std::memory_order_relaxed);
        aPresDb.store(relDb(4), std::memory_order_relaxed);
        aSibDb.store(relDb(5), std::memory_order_relaxed);
        aAirDb.store(relDb(6), std::memory_order_relaxed);

        if (sibPeakWeightSum > 0.0)
            aSibPeakHz.store(static_cast<float>(sibPeakHzAccum / sibPeakWeightSum), std::memory_order_relaxed);
        if (f0Count > 0)
            aMedianF0.store(static_cast<float>(f0Accum / static_cast<double>(f0Count)), std::memory_order_relaxed);

        // Krumhansl-Schmuckler key estimation
        const auto chroma = pitchDet.getChromaHistogram();
        double chromaSum = 0.0;
        for (float v : chroma) chromaSum += static_cast<double>(v);
        if (chromaSum > 4.0)
        {
            static constexpr std::array<double, 12> kMajor { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
            static constexpr std::array<double, 12> kMinor { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };

            double bestCorr = -1.0;
            int bestKey = 0;
            int bestScale = 2;

            for (int k = 0; k < 12; ++k)
            {
                for (int mode = 1; mode <= 2; ++mode)
                {
                    const auto& tmpl = (mode == 1) ? kMajor : kMinor;
                    double meanC = chromaSum / 12.0;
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
                    if (corr > bestCorr)
                    {
                        bestCorr = corr;
                        bestKey = k;
                        bestScale = mode;
                    }
                }
            }
            aKey.store(bestKey, std::memory_order_relaxed);
            aScale.store(bestScale, std::memory_order_relaxed);
            aKeyConf.store(static_cast<float>(std::clamp(bestCorr, 0.0, 1.0)), std::memory_order_relaxed);
        }
    }

    double sampleRate = 48000.0;
    juce::dsp::FFT fft;
    std::vector<float> fftBuf;
    std::vector<float> window;
    int fftWritePos = 0;
    int frameCount = 0;

    int rmsBlockSamples = 0;
    double rmsBlockSumSq = 0.0;
    double sumVoicedRmsSq = 0.0;
    int voicedBlockCount = 0;
    int rmsWindowCount = 0;
    double rmsDbSum = 0.0;
    double rmsDbSqSum = 0.0;
    float maxPeak = 0.0f;
    float noiseFloorMin = 1.0f;

    std::array<double, 7> bandAccum {};
    double sibPeakHzAccum = 0.0;
    double sibPeakWeightSum = 0.0;
    double f0Accum = 0.0;
    int f0Count = 0;

    std::array<float, kWaveCap> waveBuffer {};
    std::atomic<uint32_t> waveWritePos { 0 };

    std::atomic<bool>  resetRequested  { false };
    std::atomic<int>   aScanState      { 0 };
    std::atomic<bool>  aScanLocked     { false };
    std::atomic<float> aScanTargetSec  { 5.0f };
    std::atomic<bool>  aVoiceActive    { false };
    std::atomic<float> aRecInputTrimDb { 0.0f };

    std::atomic<bool>  aHasSignal    { false };
    std::atomic<float> aAnalyzedSec  { 0.0f };
    std::atomic<float> aAvgRmsDb     { -60.0f };
    std::atomic<float> aPeakDb       { -60.0f };
    std::atomic<float> aCrestDb      { 10.0f };
    std::atomic<float> aDynSpreadDb  { 6.0f };
    std::atomic<float> aNoiseFloorDb { -72.0f };
    std::atomic<float> aSubDb        { -12.0f };
    std::atomic<float> aLowDb        { 0.0f };
    std::atomic<float> aMudDb        { 0.0f };
    std::atomic<float> aPresDb       { 0.0f };
    std::atomic<float> aSibDb        { -6.0f };
    std::atomic<float> aAirDb        { -10.0f };
    std::atomic<float> aSibPeakHz    { 6800.0f };
    std::atomic<float> aMedianF0     { 0.0f };
    std::atomic<int>   aKey          { 0 };
    std::atomic<int>   aScale        { 2 };
    std::atomic<float> aKeyConf      { 0.0f };
};

} // namespace voxcraft::ai
