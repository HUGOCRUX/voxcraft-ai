#pragma once

#include "TuneModule.h"
#include "CleanupModule.h"
#include "ToneModule.h"
#include "DynamicsModule.h"
#include "SpaceModule.h"
#include "FxModule.h"
#include "../AI/VocalAnalyzer.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <mutex>
#include <vector>

namespace voxcraft::dsp
{

enum class AutoGainScanState
{
    Idle = 0,
    Measuring = 1,
    Applied = 2
};

struct AutoGainReport
{
    AutoGainScanState state = AutoGainScanState::Idle;
    float measuredSec        = 0.0f;
    float rawLufs            = -60.0f;
    float rawRmsDb           = -60.0f;
    float rawPeakDb          = -60.0f;
    float postLufs           = -60.0f;
    float postPeakDb         = -60.0f;
    float appliedInTrimDb    = 0.0f;
    float appliedOutTrimDb   = 0.0f;
    float targetLufs         = -14.0f;
    float ceilingDb          = -1.0f;
    bool  hasValidMeasurement = false;
};

struct ChainParams
{
    bool  masterBypass        = false;
    bool  autoGain            = false;
    bool  bypassLoudnessMatch = false;
    float globalPanPct        = 0.0f; // -100 (Left Ear) .. 0 (Center) .. +100 (Right Ear)

    float inputGainDb         = 0.0f;
    float outputGainDb        = 0.0f;
    float globalMixPct        = 100.0f;
    float limiterCeilingDb    = -1.0f;

    TuneParams     tune;
    CleanupParams  cleanup;
    ToneParams     tone;
    DynamicsParams dynamics;
    SpaceParams    space;
    FxParams       fx;
};

// Lock-free SPSC circular sample collector for 60fps UI FFT Spectrum
struct SpectrumTap
{
    static constexpr int kCapacity = 4096;

    void reset() noexcept
    {
        samples.fill(0.0f);
        writeIndex.store(0, std::memory_order_relaxed);
    }

    void push(const float* mono, int numSamples) noexcept
    {
        uint32_t idx = writeIndex.load(std::memory_order_relaxed);
        for (int i = 0; i < numSamples; ++i)
        {
            samples[idx & (kCapacity - 1)] = mono[i];
            ++idx;
        }
        writeIndex.store(idx, std::memory_order_release);
    }

    void readLatest(float* dest, int count) const noexcept
    {
        const int n = std::min(count, kCapacity);
        const uint32_t endIdx = writeIndex.load(std::memory_order_acquire);
        const uint32_t start = endIdx - static_cast<uint32_t>(n);
        for (int i = 0; i < n; ++i)
            dest[i] = samples[(start + static_cast<uint32_t>(i)) & (kCapacity - 1)];
    }

    std::array<float, kCapacity> samples {};
    std::atomic<uint32_t> writeIndex { 0 };
};

class VocalChain
{
public:
    static constexpr int kMaxChunkSize = 512;
    static constexpr int kTalkSampleRate = 16000;
    static constexpr int kTalkMaxSeconds = 14;
    static constexpr int kTalkCapacity   = kTalkSampleRate * kTalkMaxSeconds;

    void prepare(double newSampleRate, int maxHostBlockSize)
    {
        sampleRate = std::max(8000.0, newSampleRate);
        const int chunkMax = kMaxChunkSize;

        tuneModule.prepare(sampleRate, chunkMax);
        cleanupModule.prepare(sampleRate);
        toneModule.prepare(sampleRate);
        dynamicsModule.prepare(sampleRate, chunkMax);
        spaceModule.prepare(sampleRate);
        fxModule.prepare(sampleRate);

        rawKFilter.prepare(sampleRate);
        postKFilter.prepare(sampleRate);

        chunkBuffer.setSize(2, chunkMax, false, true, true);
        dryDelayBuffer.setSize(2, chunkMax, false, true, true);
        rawDryDelayBuffer.setSize(2, chunkMax, false, true, true);
        monoScratch.assign(static_cast<size_t>(chunkMax), 0.0f);
        rawMonoScratch.assign(static_cast<size_t>(chunkMax), 0.0f);

        // Pre-allocate alignment delay lines large enough for Studio Tune latency
        const int maxLat = std::max(4096, tuneModule.getLatencySamples(true, 1) + 512);
        latencyLineMax = maxLat;
        latencyDelay[0].assign(static_cast<size_t>(latencyLineMax), 0.0f);
        latencyDelay[1].assign(static_cast<size_t>(latencyLineMax), 0.0f);
        rawLatencyDelay[0].assign(static_cast<size_t>(latencyLineMax), 0.0f);
        rawLatencyDelay[1].assign(static_cast<size_t>(latencyLineMax), 0.0f);

        // Pre-allocate TALK capture ring buffer (no allocations on audio thread)
        talkRing16k.assign(static_cast<size_t>(kTalkCapacity), 0.0f);

        inputGainSmooth.reset(sampleRate, 0.035);
        outputGainSmooth.reset(sampleRate, 0.035);
        mixSmooth.reset(sampleRate, 0.020);
        panSmooth.reset(sampleRate, 0.018);
        bypassSmooth.reset(sampleRate, 0.018);
        talkMuteSmooth.reset(sampleRate, 0.015);

        juce::ignoreUnused(maxHostBlockSize);
        reset();
    }

    void reset()
    {
        tuneModule.reset();
        cleanupModule.reset();
        toneModule.reset();
        dynamicsModule.reset();
        spaceModule.reset();
        fxModule.reset();
        preEqSpectrumTap.reset();
        spectrumTap.reset();
        rawKFilter.reset();
        postKFilter.reset();

        std::fill(latencyDelay[0].begin(), latencyDelay[0].end(), 0.0f);
        std::fill(latencyDelay[1].begin(), latencyDelay[1].end(), 0.0f);
        std::fill(rawLatencyDelay[0].begin(), rawLatencyDelay[0].end(), 0.0f);
        std::fill(rawLatencyDelay[1].begin(), rawLatencyDelay[1].end(), 0.0f);
        latencyWritePos = 0;
        limiterEnv = 1.0f;

        talkLpState = 0.0f;
        talkResamplePhase = 0.0;
        talkPrevSample = 0.0f;

        inputGainSmooth.setCurrentAndTargetValue(1.0f);
        outputGainSmooth.setCurrentAndTargetValue(1.0f);
        mixSmooth.setCurrentAndTargetValue(1.0f);
        panSmooth.setCurrentAndTargetValue(0.0f);
        bypassSmooth.setCurrentAndTargetValue(0.0f);
        talkMuteSmooth.setCurrentAndTargetValue(1.0f);

        shortTermLufsAtomic.store(-60.0f, std::memory_order_relaxed);
        bypassMatchGainLin = 1.0f;
        bypassRawRmsSmooth = 0.0f;
        bypassOutRmsSmooth = 0.0f;

        inputPeakAtomic.store(0.0f, std::memory_order_relaxed);
        outputPeakAtomic.store(0.0f, std::memory_order_relaxed);
        inputPeakLAtomic.store(0.0f, std::memory_order_relaxed);
        inputPeakRAtomic.store(0.0f, std::memory_order_relaxed);
        outputPeakLAtomic.store(0.0f, std::memory_order_relaxed);
        outputPeakRAtomic.store(0.0f, std::memory_order_relaxed);
        inputRmsAtomic.store(0.0f, std::memory_order_relaxed);
        outputRmsAtomic.store(0.0f, std::memory_order_relaxed);
    }

    int getLatencySamples(const ChainParams& p) const noexcept
    {
        return tuneModule.getLatencySamples(p.tune.active, p.tune.mode);
    }

    // ---------------- POST-RECORDING FULL-TRACK AUTO-GAIN API ----------------
    void startAutoGainMeasure()
    {
        std::lock_guard<std::mutex> lock(agMutex);
        agReport = {};
        agReport.state = AutoGainScanState::Measuring;
        agRawSumSqAcc = 0.0;
        agRawKSumSqAcc = 0.0;
        agPostKSumSqAcc = 0.0;
        agRawMaxPeakLin = 0.0f;
        agPostMaxPeakLin = 0.0f;
        agActiveFrames = 0;
        agResetRequested.store(true, std::memory_order_release);
        agScanStateAtomic.store(static_cast<int>(AutoGainScanState::Measuring), std::memory_order_release);
    }

    void cancelAutoGainMeasure()
    {
        std::lock_guard<std::mutex> lock(agMutex);
        const bool hadValid = agReport.hasValidMeasurement && std::abs(agAppliedOutDb.load()) > 0.001f;
        agReport.state = hadValid ? AutoGainScanState::Applied : AutoGainScanState::Idle;
        agScanStateAtomic.store(static_cast<int>(agReport.state), std::memory_order_release);
    }

    void resetAutoGainCalibration()
    {
        std::lock_guard<std::mutex> lock(agMutex);
        agReport = {};
        agAppliedInDb.store(0.0f, std::memory_order_relaxed);
        agAppliedOutDb.store(0.0f, std::memory_order_relaxed);
        agScanStateAtomic.store(static_cast<int>(AutoGainScanState::Idle), std::memory_order_release);
    }

    void setLockedAutoGainCalibration(float inDb, float outDb, bool applied)
    {
        std::lock_guard<std::mutex> lock(agMutex);
        const float cleanIn  = std::clamp(inDb, -12.0f, 16.0f);
        const float cleanOut = std::clamp(outDb, -15.0f, 15.0f);
        agAppliedInDb.store(applied ? cleanIn : 0.0f, std::memory_order_relaxed);
        agAppliedOutDb.store(applied ? cleanOut : 0.0f, std::memory_order_relaxed);
        agReport.appliedInTrimDb = cleanIn;
        agReport.appliedOutTrimDb = cleanOut;
        agReport.hasValidMeasurement = applied;
        agReport.state = applied ? AutoGainScanState::Applied : AutoGainScanState::Idle;
        agScanStateAtomic.store(static_cast<int>(agReport.state), std::memory_order_release);
    }

    AutoGainReport finalizeAndApplyAutoGain(float targetLufs = -14.0f, float ceilingDb = -1.0f)
    {
        std::lock_guard<std::mutex> lock(agMutex);
        agReport.targetLufs = std::clamp(targetLufs, -24.0f, -6.0f);
        agReport.ceilingDb  = std::clamp(ceilingDb, -3.0f, -0.1f);

        if (agActiveFrames <= 0)
        {
            agReport.hasValidMeasurement = false;
            agReport.state = AutoGainScanState::Idle;
            agScanStateAtomic.store(static_cast<int>(AutoGainScanState::Idle), std::memory_order_release);
            return agReport;
        }

        const double frames = static_cast<double>(agActiveFrames);
        const float rawRms  = static_cast<float>(std::sqrt(agRawSumSqAcc / frames));
        const float rawK    = static_cast<float>(agRawKSumSqAcc / frames);
        const float postK   = static_cast<float>(agPostKSumSqAcc / frames);

        const float rawRmsDb   = 20.0f * std::log10(std::max(1e-5f, rawRms));
        const float rawLufs    = -0.691f + 10.0f * std::log10(std::max(1e-10f, rawK));
        const float rawPeakDb  = 20.0f * std::log10(std::max(1e-5f, agRawMaxPeakLin));
        const float postLufs   = -0.691f + 10.0f * std::log10(std::max(1e-10f, postK));
        const float postPeakDb = 20.0f * std::log10(std::max(1e-5f, agPostMaxPeakLin));

        // 1. Static optimal input gain targeting -18 dBFS active RMS (with peak safety ceiling at -3 dBFS)
        float inTrim = std::clamp(-18.0f - rawRmsDb, -12.0f, 16.0f);
        inTrim = std::min(inTrim, std::max(-12.0f, -3.0f - rawPeakDb));

        // 2. Account for compression scaling of inTrim when predicting post-chain loudness
        const float expectedPostLufs = postLufs + inTrim * 0.52f;
        float outTrim = std::clamp(agReport.targetLufs - expectedPostLufs, -15.0f, 15.0f);
        const float maxSafeOut = agReport.ceilingDb - (postPeakDb + std::max(0.0f, inTrim) * 0.45f);
        outTrim = std::clamp(outTrim, -15.0f, maxSafeOut);

        agReport.measuredSec        = static_cast<float>(agActiveFrames) * 0.05f;
        agReport.rawRmsDb           = rawRmsDb;
        agReport.rawLufs            = rawLufs;
        agReport.rawPeakDb          = rawPeakDb;
        agReport.postLufs           = postLufs;
        agReport.postPeakDb         = postPeakDb;
        agReport.appliedInTrimDb    = inTrim;
        agReport.appliedOutTrimDb   = outTrim;
        agReport.hasValidMeasurement = true;
        agReport.state              = AutoGainScanState::Applied;

        agAppliedInDb.store(inTrim, std::memory_order_relaxed);
        agAppliedOutDb.store(outTrim, std::memory_order_relaxed);
        agScanStateAtomic.store(static_cast<int>(AutoGainScanState::Applied), std::memory_order_release);
        return agReport;
    }

    AutoGainReport getAutoGainReport() const
    {
        std::lock_guard<std::mutex> lock(agMutex);
        return agReport;
    }

    float getAutoInGainDb() const noexcept  { return agAppliedInDb.load(std::memory_order_relaxed); }
    float getAutoOutGainDb() const noexcept { return agAppliedOutDb.load(std::memory_order_relaxed); }
    AutoGainScanState getAutoGainState() const noexcept
    {
        return static_cast<AutoGainScanState>(agScanStateAtomic.load(std::memory_order_relaxed));
    }

    // ---------------- LOCK-FREE TALK SPEECH CAPTURE API ----------------
    void startTalkCapture(bool muteMonitor) noexcept
    {
        talkWriteCount.store(0, std::memory_order_relaxed);
        talkPeakAtomic.store(0.0f, std::memory_order_relaxed);
        talkMuteOutput.store(muteMonitor, std::memory_order_relaxed);
        talkCapturing.store(true, std::memory_order_release);
    }

    void stopTalkCapture() noexcept
    {
        talkCapturing.store(false, std::memory_order_release);
        talkMuteOutput.store(false, std::memory_order_relaxed);
    }

    void extractCapturedTalkAudio16k(std::vector<float>& outSamples, float& outPeak) const
    {
        const int count = std::clamp(talkWriteCount.load(std::memory_order_acquire), 0, kTalkCapacity);
        outSamples.resize(static_cast<size_t>(count));
        if (count > 0)
            std::copy_n(talkRing16k.begin(), static_cast<size_t>(count), outSamples.begin());
        outPeak = talkPeakAtomic.load(std::memory_order_relaxed);
    }

    // ---------------- AUDIO PROCESSING ----------------
    void process(juce::AudioBuffer<float>& hostBuffer, const ChainParams& p, ai::VocalAnalyzer* analyzer)
    {
        juce::ScopedNoDenormals noDenormals;

        const int totalSamples = hostBuffer.getNumSamples();
        const int hostChannels = hostBuffer.getNumChannels();
        if (totalSamples <= 0 || hostChannels <= 0)
            return;

        if (agResetRequested.exchange(false, std::memory_order_acquire))
        {
            agSampleCount = 0;
            agRawSumSq = agRawKSumSq = agPostKSumSq = 0.0;
            agRawWinPeak = agPostWinPeak = 0.0f;
        }

        const bool isMeasuringAG = (agScanStateAtomic.load(std::memory_order_relaxed) == static_cast<int>(AutoGainScanState::Measuring));
        const bool isTalking     = talkCapturing.load(std::memory_order_relaxed);
        const bool shouldMuteTalk = isTalking && talkMuteOutput.load(std::memory_order_relaxed);

        // Apply calibrated static Auto-Gain ONLY when calibration is applied and user toggled AUTO-GAIN ON (never during calibration measurement!)
        const bool applyCal = p.autoGain && ! isMeasuringAG;
        const float calInDb  = applyCal ? agAppliedInDb.load(std::memory_order_relaxed)  : 0.0f;
        const float calOutDb = applyCal ? agAppliedOutDb.load(std::memory_order_relaxed) : 0.0f;

        const float effInDb  = std::clamp(p.inputGainDb  + calInDb,  -24.0f, 24.0f);
        const float effOutDb = std::clamp(p.outputGainDb + calOutDb, -24.0f, 24.0f);
        const float manualInLin  = juce::Decibels::decibelsToGain(p.inputGainDb);
        const float manualOutLin = juce::Decibels::decibelsToGain(p.outputGainDb);

        inputGainSmooth.setTargetValue(juce::Decibels::decibelsToGain(effInDb));
        outputGainSmooth.setTargetValue(juce::Decibels::decibelsToGain(effOutDb));
        mixSmooth.setTargetValue(std::clamp(p.globalMixPct / 100.0f, 0.0f, 1.0f));
        panSmooth.setTargetValue(std::clamp(p.globalPanPct / 100.0f, -1.0f, 1.0f));
        bypassSmooth.setTargetValue(p.masterBypass ? 1.0f : 0.0f);
        talkMuteSmooth.setTargetValue(shouldMuteTalk ? 0.0f : 1.0f);

        const int currentLat = std::clamp(getLatencySamples(p), 0, latencyLineMax - 2);
        const int agWinLen   = std::max(256, static_cast<int>(sampleRate * 0.050)); // 50 ms frame

        const double talkPhaseStep = static_cast<double>(kTalkSampleRate) / sampleRate;
        const float  talkLpAlpha   = 1.0f - std::exp(-2.0f * 3.1415926535f * 6800.0f / static_cast<float>(sampleRate));

        float maxInPeakL = 0.0f, maxInPeakR = 0.0f;
        float maxOutPeakL = 0.0f, maxOutPeakR = 0.0f;
        double inSumSq = 0.0, outSumSq = 0.0;
        double blockPostKSumSq = 0.0;

        int offset = 0;
        while (offset < totalSamples)
        {
            const int n = std::min(kMaxChunkSize, totalSamples - offset);

            for (int i = 0; i < n; ++i)
            {
                const float rawL = sanitizeSample(hostBuffer.getSample(0, offset + i));
                const float rawR = (hostChannels > 1)
                    ? sanitizeSample(hostBuffer.getSample(1, offset + i))
                    : rawL;

                maxInPeakL = std::max(maxInPeakL, std::abs(rawL));
                maxInPeakR = std::max(maxInPeakR, std::abs(rawR));
                const float rawMono = 0.5f * (rawL + rawR);
                inSumSq += static_cast<double>(rawMono) * static_cast<double>(rawMono);

                // Downsample raw mono input into lock-free 16kHz TALK buffer if active
                if (isTalking)
                {
                    talkLpState += talkLpAlpha * (rawMono - talkLpState);
                    talkResamplePhase += talkPhaseStep;
                    if (talkResamplePhase >= 1.0)
                    {
                        talkResamplePhase -= 1.0;
                        const int wPos = talkWriteCount.load(std::memory_order_relaxed);
                        if (wPos < kTalkCapacity)
                        {
                            const float interp = talkPrevSample + (talkLpState - talkPrevSample) * static_cast<float>(1.0 - talkResamplePhase);
                            talkRing16k[static_cast<size_t>(wPos)] = std::clamp(interp, -1.0f, 1.0f);
                            talkWriteCount.store(wPos + 1, std::memory_order_release);
                            const float pk = talkPeakAtomic.load(std::memory_order_relaxed);
                            if (std::abs(interp) > pk)
                                talkPeakAtomic.store(std::abs(interp), std::memory_order_relaxed);
                        }
                    }
                    talkPrevSample = talkLpState;
                }

                // Measure raw vocal energy scaled by user's manual Input Gain (independent of calibrated auto trim)
                const float rawCalMono = rawMono * manualInLin;
                const float rawK = rawKFilter.processSample(rawCalMono);
                agRawSumSq  += static_cast<double>(rawCalMono) * static_cast<double>(rawCalMono);
                agRawKSumSq += static_cast<double>(rawK) * static_cast<double>(rawK);
                agRawWinPeak = std::max(agRawWinPeak, std::max(std::abs(rawL), std::abs(rawR)) * manualInLin);

                const float gIn = inputGainSmooth.getNextValue();
                const float sL = rawL * gIn;
                const float sR = rawR * gIn;

                chunkBuffer.setSample(0, i, sL);
                chunkBuffer.setSample(1, i, sR);

                const int readIdx = (latencyWritePos - currentLat + latencyLineMax) % latencyLineMax;
                rawLatencyDelay[0][static_cast<size_t>(latencyWritePos)] = rawL;
                rawLatencyDelay[1][static_cast<size_t>(latencyWritePos)] = rawR;
                rawDryDelayBuffer.setSample(0, i, rawLatencyDelay[0][static_cast<size_t>(readIdx)]);
                rawDryDelayBuffer.setSample(1, i, rawLatencyDelay[1][static_cast<size_t>(readIdx)]);

                latencyDelay[0][static_cast<size_t>(latencyWritePos)] = sL;
                latencyDelay[1][static_cast<size_t>(latencyWritePos)] = sR;
                dryDelayBuffer.setSample(0, i, latencyDelay[0][static_cast<size_t>(readIdx)]);
                dryDelayBuffer.setSample(1, i, latencyDelay[1][static_cast<size_t>(readIdx)]);
                latencyWritePos = (latencyWritePos + 1) % latencyLineMax;

                rawMonoScratch[static_cast<size_t>(i)] = rawCalMono;
            }

            if (analyzer != nullptr)
                analyzer->pushAudio(rawMonoScratch.data(), n, tuneModule.getPitchDetector());

            // 1. Tune (Formant-preserving Pitch correction + Octave Bend)
            tuneModule.process(chunkBuffer, n, p.tune);

            // 2. Cleanup (De-Esser + Gate)
            cleanupModule.process(chunkBuffer, n, p.cleanup);

            // Tap Pre-EQ signal for Ghost Spectrum visualizer
            {
                const float* l = chunkBuffer.getReadPointer(0);
                const float* r = chunkBuffer.getReadPointer(1);
                for (int i = 0; i < n; ++i)
                    monoScratch[static_cast<size_t>(i)] = 0.5f * (l[i] + r[i]);
                preEqSpectrumTap.push(monoScratch.data(), n);
            }

            // 3. Tone (EQ + Character + Dynamic Air)
            toneModule.process(chunkBuffer, n, p.tone);

            // Tap Post-EQ signal for Primary Live Spectrum visualizer
            {
                const float* l = chunkBuffer.getReadPointer(0);
                const float* r = chunkBuffer.getReadPointer(1);
                for (int i = 0; i < n; ++i)
                    monoScratch[static_cast<size_t>(i)] = 0.5f * (l[i] + r[i]);
                spectrumTap.push(monoScratch.data(), n);
            }

            // 4. Dynamics (Compressor + Glue + 2x/4x Tape + 2x/4x Exciter)
            dynamicsModule.process(chunkBuffer, n, p.dynamics);

            // 5. FX Pre-Space
            fxModule.processPreSpace(chunkBuffer, n, p.fx);

            // 6. Space (Abbey Road Reverb + Sync Delay + Vocal Ducking)
            spaceModule.process(chunkBuffer, n, p.space);

            // 7. FX Post-Space (+SPACE)
            fxModule.processPostSpace(chunkBuffer, n, p.fx);

            // Accumulate Pre-Auto-Out-Trim active wet energy & true peak for Post-Recording Full-Track Auto-Gain
            const float curMixNorm = std::clamp(p.globalMixPct / 100.0f, 0.0f, 1.0f);
            {
                const float* l = chunkBuffer.getReadPointer(0);
                const float* r = chunkBuffer.getReadPointer(1);
                const float* mDryL = dryDelayBuffer.getReadPointer(0);
                const float* mDryR = dryDelayBuffer.getReadPointer(1);

                for (int i = 0; i < n; ++i)
                {
                    const float pL = (mDryL[i] * (1.0f - curMixNorm) + sanitizeSample(l[i]) * curMixNorm) * manualOutLin;
                    const float pR = (mDryR[i] * (1.0f - curMixNorm) + sanitizeSample(r[i]) * curMixNorm) * manualOutLin;
                    const float pM = 0.5f * (pL + pR);
                    const float pk = postKFilter.processSample(pM);

                    agPostKSumSq += static_cast<double>(pk) * static_cast<double>(pk);
                    blockPostKSumSq += static_cast<double>(pk) * static_cast<double>(pk);
                    agPostWinPeak = std::max(agPostWinPeak, std::max(std::abs(pL), std::abs(pR)));
                }
            }

            agSampleCount += n;
            if (agSampleCount >= agWinLen)
            {
                const double invN = 1.0 / static_cast<double>(agSampleCount);
                const float rawWinRms = static_cast<float>(std::sqrt(agRawSumSq * invN));

                if (isMeasuringAG && rawWinRms > 0.005f) // Active vocal only (> -46 dBFS)
                {
                    if (agMutex.try_lock())
                    {
                        agRawSumSqAcc   += agRawSumSq * invN;
                        agRawKSumSqAcc  += agRawKSumSq * invN;
                        agPostKSumSqAcc += agPostKSumSq * invN;
                        agRawMaxPeakLin  = std::max(agRawMaxPeakLin, agRawWinPeak);
                        agPostMaxPeakLin = std::max(agPostMaxPeakLin, agPostWinPeak);
                        ++agActiveFrames;
                        agReport.measuredSec = static_cast<float>(agActiveFrames) * 0.05f;
                        agMutex.unlock();
                    }
                }

                // Track Bypass loudness matching gently when NOT bypassed and voice active
                if (! p.masterBypass && rawWinRms > 0.005f)
                {
                    const float postWinRms = static_cast<float>(std::sqrt(agPostKSumSq * invN));
                    bypassRawRmsSmooth = (bypassRawRmsSmooth < 1e-5f) ? rawWinRms  : (bypassRawRmsSmooth * 0.80f + rawWinRms  * 0.20f);
                    bypassOutRmsSmooth = (bypassOutRmsSmooth < 1e-5f) ? postWinRms : (bypassOutRmsSmooth * 0.80f + postWinRms * 0.20f);
                    if (bypassRawRmsSmooth > 1e-4f)
                    {
                        const float outScale = juce::Decibels::decibelsToGain(calOutDb);
                        bypassMatchGainLin = std::clamp((bypassOutRmsSmooth * outScale) / bypassRawRmsSmooth, 0.25f, 4.0f);
                    }
                }

                agSampleCount = 0;
                agRawSumSq = agRawKSumSq = agPostKSumSq = 0.0;
                agRawWinPeak = agPostWinPeak = 0.0f;
            }

            // 8. Global Dry/Wet Mix + Static Calibrated Output Gain + Constant-Power Pan + Master Bypass + True-Peak Limiter
            const float limAtk = 1.0f - std::exp(-1.0f / (0.0005f * static_cast<float>(sampleRate)));
            const float limRel = 1.0f - std::exp(-1.0f / (0.060f  * static_cast<float>(sampleRate)));
            const float ceiling = juce::Decibels::decibelsToGain(std::clamp(p.limiterCeilingDb, -3.0f, -0.1f));

            float* wetL = chunkBuffer.getWritePointer(0);
            float* wetR = chunkBuffer.getWritePointer(1);
            const float* mixDryL = dryDelayBuffer.getReadPointer(0);
            const float* mixDryR = dryDelayBuffer.getReadPointer(1);
            const float* rawDryL = rawDryDelayBuffer.getReadPointer(0);
            const float* rawDryR = rawDryDelayBuffer.getReadPointer(1);

            for (int i = 0; i < n; ++i)
            {
                const float mix  = mixSmooth.getNextValue();
                const float gOut = outputGainSmooth.getNextValue();
                const float pan  = std::clamp(panSmooth.getNextValue(), -1.0f, 1.0f);
                const float bp   = std::clamp(bypassSmooth.getNextValue(), 0.0f, 1.0f);
                const float tm   = talkMuteSmooth.getNextValue();

                float yL = (mixDryL[i] * (1.0f - mix) + sanitizeSample(wetL[i]) * mix) * gOut;
                float yR = (mixDryR[i] * (1.0f - mix) + sanitizeSample(wetR[i]) * mix) * gOut;

                // Constant-power Stereo Panning (-100% Left Ear Only .. +100% Right Ear Only)
                const float absP = std::abs(pan);
                if (absP > 1e-4f)
                {
                    const float mono = 0.5f * (yL + yR);
                    const float srcL = yL + absP * (mono - yL);
                    const float srcR = yR + absP * (mono - yR);
                    const float theta = (pan + 1.0f) * 0.25f * 3.14159265f;
                    const float centerComp = 1.0f + 0.41421356f * (1.0f - absP);
                    yL = srcL * std::cos(theta) * centerComp;
                    yR = srcR * std::sin(theta) * centerComp;
                    if (pan <= -0.998f) yR = 0.0f;
                    if (pan >=  0.998f) yL = 0.0f;
                }

                // Smooth click-free Master Bypass crossfade to latency-aligned raw dry audio
                if (bp > 0.0f)
                {
                    const float match = p.bypassLoudnessMatch ? bypassMatchGainLin : 1.0f;
                    yL = yL * (1.0f - bp) + (rawDryL[i] * match) * bp;
                    yR = yR * (1.0f - bp) + (rawDryR[i] * match) * bp;
                }

                // Mute monitor output smoothly while user holds/activates TALK dictation
                yL *= tm;
                yR *= tm;

                const float peak = std::max(std::abs(yL), std::abs(yR));
                const float targetLim = (peak > ceiling) ? (ceiling / peak) : 1.0f;
                limiterEnv += ((targetLim < limiterEnv) ? limAtk : limRel) * (targetLim - limiterEnv);

                yL = std::clamp(yL * limiterEnv, -1.0f, 1.0f);
                yR = std::clamp(yR * limiterEnv, -1.0f, 1.0f);

                maxOutPeakL = std::max(maxOutPeakL, std::abs(yL));
                maxOutPeakR = std::max(maxOutPeakR, std::abs(yR));
                const float outM = 0.5f * (yL + yR);
                outSumSq += static_cast<double>(outM) * static_cast<double>(outM);

                if (hostChannels == 1)
                {
                    hostBuffer.setSample(0, offset + i, outM);
                }
                else
                {
                    hostBuffer.setSample(0, offset + i, yL);
                    hostBuffer.setSample(1, offset + i, yR);
                    for (int extraCh = 2; extraCh < hostChannels; ++extraCh)
                        hostBuffer.setSample(extraCh, offset + i, 0.0f);
                }
            }

            offset += n;
        }

        const float inRms  = static_cast<float>(std::sqrt(inSumSq  / static_cast<double>(totalSamples)));
        const float outRms = static_cast<float>(std::sqrt(outSumSq / static_cast<double>(totalSamples)));
        const float blockLufs = -0.691f + 10.0f * std::log10(std::max(1e-10f, static_cast<float>(blockPostKSumSq / static_cast<double>(totalSamples)) * juce::Decibels::decibelsToGain(calOutDb * 2.0f)));
        shortTermLufsAtomic.store(shortTermLufsAtomic.load(std::memory_order_relaxed) * 0.85f + blockLufs * 0.15f, std::memory_order_relaxed);

        const float maxInPeak  = std::max(maxInPeakL, maxInPeakR);
        const float maxOutPeak = std::max(maxOutPeakL, maxOutPeakR);

        inputPeakAtomic.store(std::max(maxInPeak,   inputPeakAtomic.load(std::memory_order_relaxed)   * 0.85f), std::memory_order_relaxed);
        outputPeakAtomic.store(std::max(maxOutPeak, outputPeakAtomic.load(std::memory_order_relaxed)  * 0.85f), std::memory_order_relaxed);
        inputPeakLAtomic.store(std::max(maxInPeakL, inputPeakLAtomic.load(std::memory_order_relaxed)  * 0.85f), std::memory_order_relaxed);
        inputPeakRAtomic.store(std::max(maxInPeakR, inputPeakRAtomic.load(std::memory_order_relaxed)  * 0.85f), std::memory_order_relaxed);
        outputPeakLAtomic.store(std::max(maxOutPeakL, outputPeakLAtomic.load(std::memory_order_relaxed) * 0.85f), std::memory_order_relaxed);
        outputPeakRAtomic.store(std::max(maxOutPeakR, outputPeakRAtomic.load(std::memory_order_relaxed) * 0.85f), std::memory_order_relaxed);
        inputRmsAtomic.store(inRms * 0.35f + inputRmsAtomic.load(std::memory_order_relaxed) * 0.65f, std::memory_order_relaxed);
        outputRmsAtomic.store(outRms * 0.35f + outputRmsAtomic.load(std::memory_order_relaxed) * 0.65f, std::memory_order_relaxed);
    }

    const TuneModule&     getTuneModule() const noexcept     { return tuneModule; }
    void                  resetPitchHistory() noexcept       { tuneModule.getPitchDetectorMutable().resetChromaHistogram(); }
    const CleanupModule&  getCleanupModule() const noexcept  { return cleanupModule; }
    const ToneModule&     getToneModule() const noexcept     { return toneModule; }
    const DynamicsModule& getDynamicsModule() const noexcept { return dynamicsModule; }
    const SpaceModule&    getSpaceModule() const noexcept    { return spaceModule; }
    const SpectrumTap&    getSpectrumTap() const noexcept    { return spectrumTap; }
    const SpectrumTap&    getPreEqSpectrumTap() const noexcept { return preEqSpectrumTap; }

    float getShortTermLufs() const noexcept { return shortTermLufsAtomic.load(std::memory_order_relaxed); }
    float getInputPeak() const noexcept    { return inputPeakAtomic.load(std::memory_order_relaxed); }
    float getOutputPeak() const noexcept   { return outputPeakAtomic.load(std::memory_order_relaxed); }
    float getInputPeakL() const noexcept   { return inputPeakLAtomic.load(std::memory_order_relaxed); }
    float getInputPeakR() const noexcept   { return inputPeakRAtomic.load(std::memory_order_relaxed); }
    float getOutputPeakL() const noexcept  { return outputPeakLAtomic.load(std::memory_order_relaxed); }
    float getOutputPeakR() const noexcept  { return outputPeakRAtomic.load(std::memory_order_relaxed); }
    float getInputRms() const noexcept     { return inputRmsAtomic.load(std::memory_order_relaxed); }
    float getOutputRms() const noexcept    { return outputRmsAtomic.load(std::memory_order_relaxed); }

private:
    static inline float sanitizeSample(float x) noexcept
    {
        return (std::isfinite(x)) ? std::clamp(x, -16.0f, 16.0f) : 0.0f;
    }

    double sampleRate = 48000.0;

    TuneModule     tuneModule;
    CleanupModule  cleanupModule;
    ToneModule     toneModule;
    DynamicsModule dynamicsModule;
    SpaceModule    spaceModule;
    FxModule       fxModule;
    SpectrumTap    preEqSpectrumTap;
    SpectrumTap    spectrumTap;

    ai::KWeightFilter rawKFilter;
    ai::KWeightFilter postKFilter;

    juce::AudioBuffer<float> chunkBuffer;
    juce::AudioBuffer<float> dryDelayBuffer;
    juce::AudioBuffer<float> rawDryDelayBuffer;
    std::vector<float> monoScratch;
    std::vector<float> rawMonoScratch;

    int latencyLineMax = 8192;
    std::array<std::vector<float>, 2> latencyDelay;
    std::array<std::vector<float>, 2> rawLatencyDelay;
    int latencyWritePos = 0;

    juce::SmoothedValue<float> inputGainSmooth;
    juce::SmoothedValue<float> outputGainSmooth;
    juce::SmoothedValue<float> mixSmooth;
    juce::SmoothedValue<float> panSmooth;
    juce::SmoothedValue<float> bypassSmooth;
    juce::SmoothedValue<float> talkMuteSmooth;
    float limiterEnv = 1.0f;

    float bypassMatchGainLin = 1.0f;
    float bypassRawRmsSmooth = 0.0f;
    float bypassOutRmsSmooth = 0.0f;

    // Post-recording Auto-Gain accumulators & calibrated gains
    mutable std::mutex agMutex;
    AutoGainReport agReport;
    int agSampleCount = 0;
    double agRawSumSq = 0.0, agRawKSumSq = 0.0, agPostKSumSq = 0.0;
    float agRawWinPeak = 0.0f, agPostWinPeak = 0.0f;
    double agRawSumSqAcc = 0.0, agRawKSumSqAcc = 0.0, agPostKSumSqAcc = 0.0;
    float agRawMaxPeakLin = 0.0f, agPostMaxPeakLin = 0.0f;
    int agActiveFrames = 0;

    std::atomic<bool>  agResetRequested  { false };
    std::atomic<int>   agScanStateAtomic { 0 };
    std::atomic<float> agAppliedInDb     { 0.0f };
    std::atomic<float> agAppliedOutDb    { 0.0f };

    // TALK lock-free 16kHz downsampled voice capture buffer
    std::vector<float> talkRing16k;
    float talkLpState = 0.0f;
    float talkPrevSample = 0.0f;
    double talkResamplePhase = 0.0;
    std::atomic<bool>  talkCapturing   { false };
    std::atomic<bool>  talkMuteOutput  { true };
    std::atomic<int>   talkWriteCount  { 0 };
    std::atomic<float> talkPeakAtomic  { 0.0f };

    std::atomic<float> shortTermLufsAtomic { -60.0f };
    std::atomic<float> inputPeakAtomic     { 0.0f };
    std::atomic<float> outputPeakAtomic    { 0.0f };
    std::atomic<float> inputPeakLAtomic    { 0.0f };
    std::atomic<float> inputPeakRAtomic    { 0.0f };
    std::atomic<float> outputPeakLAtomic   { 0.0f };
    std::atomic<float> outputPeakRAtomic   { 0.0f };
    std::atomic<float> inputRmsAtomic      { 0.0f };
    std::atomic<float> outputRmsAtomic     { 0.0f };
};

} // namespace voxcraft::dsp
