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
    int   recMuteMode         = 0;    // 0=Off, 1=Auto Rec, 2=Mute Live
    bool  hostIsRecording     = false;
    bool  hostIsPlaying       = false;
    float limiterCeilingDb    = -1.0f;

    TuneParams     tune;
    CleanupParams  cleanup;
    ToneParams     tone;
    DynamicsParams dynamics;
    SpaceParams    space;
    FxParams       fx;
};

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
    static constexpr int kMaxEbuBlocks   = 4800; // 4 minutes @ 50 ms steps pre-allocated

    void prepare(double newSampleRate, int maxHostBlockSize)
    {
        sampleRate = std::max(8000.0, newSampleRate);
        const int chunkMax = kMaxChunkSize;

        tuneModule.prepare(sampleRate, chunkMax);
        cleanupModule.prepare(sampleRate);
        toneModule.prepare(sampleRate, chunkMax);
        dynamicsModule.prepare(sampleRate, chunkMax);
        spaceModule.prepare(sampleRate);
        fxModule.prepare(sampleRate, chunkMax);

        rawKFilter.prepare(sampleRate);
        postKFilter.prepare(sampleRate);

        chunkBuffer.setSize(2, chunkMax, false, true, true);
        dryDelayBuffer.setSize(2, chunkMax, false, true, true);
        rawDryDelayBuffer.setSize(2, chunkMax, false, true, true);
        monoScratch.assign(static_cast<size_t>(chunkMax), 0.0f);
        rawMonoScratch.assign(static_cast<size_t>(chunkMax), 0.0f);

        limLookaheadSamples = std::clamp(static_cast<int>(std::round(sampleRate * 0.0015)), 16, 128);
        limBufLen = std::max(512, limLookaheadSamples + 32);
        limDelayBuf[0].assign(static_cast<size_t>(limBufLen), 0.0f);
        limDelayBuf[1].assign(static_cast<size_t>(limBufLen), 0.0f);

        const int maxLat = std::max(
            8192,
            tuneModule.getLatencySamples(true, 1)
                + cleanupModule.getLatencySamples(true, true)
                + limLookaheadSamples
                + 512);
        latencyLineMax = maxLat;
        latencyDelay[0].assign(static_cast<size_t>(latencyLineMax), 0.0f);
        latencyDelay[1].assign(static_cast<size_t>(latencyLineMax), 0.0f);
        rawLatencyDelay[0].assign(static_cast<size_t>(latencyLineMax), 0.0f);
        rawLatencyDelay[1].assign(static_cast<size_t>(latencyLineMax), 0.0f);

        talkRing16k.assign(static_cast<size_t>(kTalkCapacity), 0.0f);
        agBlockRawK.assign(static_cast<size_t>(kMaxEbuBlocks), 0.0f);
        agBlockPostK.assign(static_cast<size_t>(kMaxEbuBlocks), 0.0f);

        inputGainSmooth.reset(sampleRate, 0.035);
        outputGainSmooth.reset(sampleRate, 0.035);
        mixSmooth.reset(sampleRate, 0.020);
        panSmooth.reset(sampleRate, 0.018);
        bypassSmooth.reset(sampleRate, 0.018);
        talkMuteSmooth.reset(sampleRate, 0.015);
        recMuteSmooth.reset(sampleRate, 0.010);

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

        std::fill(limDelayBuf[0].begin(), limDelayBuf[0].end(), 0.0f);
        std::fill(limDelayBuf[1].begin(), limDelayBuf[1].end(), 0.0f);
        limWritePos = 0;
        limPrev[0].fill(0.0f);
        limPrev[1].fill(0.0f);
        limiterEnv = 1.0f;

        std::fill(latencyDelay[0].begin(), latencyDelay[0].end(), 0.0f);
        std::fill(latencyDelay[1].begin(), latencyDelay[1].end(), 0.0f);
        std::fill(rawLatencyDelay[0].begin(), rawLatencyDelay[0].end(), 0.0f);
        std::fill(rawLatencyDelay[1].begin(), rawLatencyDelay[1].end(), 0.0f);
        latencyWritePos = 0;

        agPostPrev[0].fill(0.0f);
        agPostPrev[1].fill(0.0f);

        talkLpState = 0.0f;
        talkResamplePhase = 0.0;
        talkPrevSample = 0.0f;

        inputGainSmooth.setCurrentAndTargetValue(1.0f);
        outputGainSmooth.setCurrentAndTargetValue(1.0f);
        mixSmooth.setCurrentAndTargetValue(1.0f);
        panSmooth.setCurrentAndTargetValue(0.0f);
        bypassSmooth.setCurrentAndTargetValue(0.0f);
        talkMuteSmooth.setCurrentAndTargetValue(1.0f);
        recMuteSmooth.setCurrentAndTargetValue(1.0f);
        recMuteActiveAtomic.store(false, std::memory_order_relaxed);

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
        const int tuneLat  = tuneModule.getLatencySamples(p.tune.active, p.tune.mode);
        const int cleanLat = cleanupModule.getLatencySamples(p.cleanup.active, p.cleanup.studioLookahead);
        const int limLat   = (p.tune.mode == 1) ? limLookaheadSamples : 0;
        return tuneLat + cleanLat + limLat;
    }

    // ---------------- POST-RECORDING EBU R128 AUTO-GAIN API ----------------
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
        agEbuCount = 0;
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
        const float rawRmsDb  = 20.0f * std::log10(std::max(1e-5f, rawRms));
        const float rawPeakDb = 20.0f * std::log10(std::max(1e-5f, agRawMaxPeakLin));
        const float postPeakDb = 20.0f * std::log10(std::max(1e-5f, agPostMaxPeakLin));

        // 2-Pass EBU R128 Integrated Loudness over 400 ms sliding windows (Absolute -70 LUFS + Relative -10 LU Gate)
        auto computeEbuLufs = [&](const std::vector<float>& blocks, int count, double fallbackK) -> float
        {
            if (count < 4)
                return -0.691f + 10.0f * std::log10(std::max(1e-10f, static_cast<float>(fallbackK)));

            constexpr float absGateK = 1.172e-7f; // ~ -70 LUFS
            double sumAbs = 0.0;
            int cntAbs = 0;
            for (int idx = 0; idx < count; ++idx)
            {
                float winK = 0.0f;
                const int wStart = std::max(0, idx - 7);
                const int wLen = idx - wStart + 1;
                for (int w = wStart; w <= idx; ++w)
                    winK += blocks[static_cast<size_t>(w)];
                winK /= static_cast<float>(wLen);

                if (winK > absGateK)
                {
                    sumAbs += static_cast<double>(winK);
                    ++cntAbs;
                }
            }
            if (cntAbs <= 0)
                return -0.691f + 10.0f * std::log10(std::max(1e-10f, static_cast<float>(fallbackK)));

            const double meanAbs = sumAbs / static_cast<double>(cntAbs);
            const float relGateK = static_cast<float>(meanAbs * 0.1); // -10 LU

            double sumRel = 0.0;
            int cntRel = 0;
            for (int idx = 0; idx < count; ++idx)
            {
                float winK = 0.0f;
                const int wStart = std::max(0, idx - 7);
                const int wLen = idx - wStart + 1;
                for (int w = wStart; w <= idx; ++w)
                    winK += blocks[static_cast<size_t>(w)];
                winK /= static_cast<float>(wLen);

                if (winK > absGateK && winK >= relGateK)
                {
                    sumRel += static_cast<double>(winK);
                    ++cntRel;
                }
            }
            const double gatedMean = (cntRel > 0) ? (sumRel / static_cast<double>(cntRel)) : meanAbs;
            return -0.691f + 10.0f * std::log10(std::max(1e-10f, static_cast<float>(gatedMean)));
        };

        const float rawLufs  = computeEbuLufs(agBlockRawK,  agEbuCount, agRawKSumSqAcc  / frames);
        const float postLufs = computeEbuLufs(agBlockPostK, agEbuCount, agPostKSumSqAcc / frames);

        // 1. Optimal input trim targeting -18 dBFS active RMS (with True-Peak safety ceiling)
        float inTrim = std::clamp(-18.0f - rawRmsDb, -12.0f, 16.0f);
        inTrim = std::min(inTrim, std::max(-12.0f, -3.0f - rawPeakDb));

        // 2. Adaptive compression-slope compensation derived from real observed Comp + Glue Gain Reduction
        const float observedGr = dynamicsModule.getAverageTotalGrDb();
        const float compSlope  = std::clamp(1.0f - (observedGr / 18.0f), 0.38f, 0.96f);
        const float expectedPostLufs = postLufs + inTrim * compSlope;

        float outTrim = std::clamp(agReport.targetLufs - expectedPostLufs, -15.0f, 15.0f);
        const float maxSafeOut = agReport.ceilingDb - (postPeakDb + std::max(0.0f, inTrim) * 0.42f);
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

    bool isRecMuteCurrentlySilencing() const noexcept
    {
        return recMuteActiveAtomic.load(std::memory_order_relaxed);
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

        const bool isMeasuringAG  = (agScanStateAtomic.load(std::memory_order_relaxed) == static_cast<int>(AutoGainScanState::Measuring));
        const bool isTalking      = talkCapturing.load(std::memory_order_relaxed);
        const bool shouldMuteTalk = isTalking && talkMuteOutput.load(std::memory_order_relaxed);
        const bool shouldRecMute  = (p.recMuteMode == 1 && p.hostIsRecording)
                                 || (p.recMuteMode == 2 && (! p.hostIsPlaying || p.hostIsRecording));
        recMuteActiveAtomic.store(shouldRecMute, std::memory_order_relaxed);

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
        recMuteSmooth.setTargetValue(shouldRecMute ? 0.0f : 1.0f);

        const int currentLat = std::clamp(getLatencySamples(p), 0, latencyLineMax - 2);
        const int agWinLen   = std::max(256, static_cast<int>(sampleRate * 0.050)); // 50 ms frame
        const int limLatNow  = (p.tune.mode == 1) ? limLookaheadSamples : 0;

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

                // Delay buffer for Global Dry/Wet Mix aligned to Tune + Cleanup Lookahead (pre-limiter delay!)
                const int preLimLat = std::max(0, currentLat - limLatNow);
                const int preLimReadIdx = (latencyWritePos - preLimLat + latencyLineMax) % latencyLineMax;
                latencyDelay[0][static_cast<size_t>(latencyWritePos)] = sL;
                latencyDelay[1][static_cast<size_t>(latencyWritePos)] = sR;
                dryDelayBuffer.setSample(0, i, latencyDelay[0][static_cast<size_t>(preLimReadIdx)]);
                dryDelayBuffer.setSample(1, i, latencyDelay[1][static_cast<size_t>(preLimReadIdx)]);
                latencyWritePos = (latencyWritePos + 1) % latencyLineMax;

                rawMonoScratch[static_cast<size_t>(i)] = rawCalMono;
            }

            if (analyzer != nullptr)
                analyzer->pushAudio(rawMonoScratch.data(), n, tuneModule.getPitchDetector());

            // 1. Tune (~5 ms TD-PSOLA in Live, ~64 ms 8x-Overlap in Studio HQ, 100% Series + Aligned Bend)
            tuneModule.process(chunkBuffer, n, p.tune);

            // 2. Cleanup (ZDF De-Esser + 2 ms Lookahead Gate in Studio HQ)
            cleanupModule.process(chunkBuffer, n, p.cleanup);

            // Tap Pre-EQ signal
            {
                const float* l = chunkBuffer.getReadPointer(0);
                const float* r = chunkBuffer.getReadPointer(1);
                for (int i = 0; i < n; ++i)
                    monoScratch[static_cast<size_t>(i)] = 0.5f * (l[i] + r[i]);
                preEqSpectrumTap.push(monoScratch.data(), n);
            }

            // 3. Tone (2x OS Studio HQ EQ + Character + Dynamic Mud + Dynamic Air)
            toneModule.process(chunkBuffer, n, p.tone);

            // Tap Post-EQ signal
            {
                const float* l = chunkBuffer.getReadPointer(0);
                const float* r = chunkBuffer.getReadPointer(1);
                for (int i = 0; i < n; ++i)
                    monoScratch[static_cast<size_t>(i)] = 0.5f * (l[i] + r[i]);
                spectrumTap.push(monoScratch.data(), n);
            }

            // 4. Dynamics (110 Hz SC-HPF Comp + Glue + 2x/4x Tape/Sat + 2x/4x Exciter + Post-Sib Polish)
            dynamicsModule.process(chunkBuffer, n, p.dynamics);

            // 5. FX Pre-Space
            fxModule.processPreSpace(chunkBuffer, n, p.fx);

            // 6. Space (Abbey Road Reverb + Click-Free Delay + Dual Independent Ducking)
            spaceModule.process(chunkBuffer, n, p.space);

            // 7. FX Post-Space (+SPACE)
            fxModule.processPostSpace(chunkBuffer, n, p.fx);

            // Accumulate EBU R128 K-weighted post energy & 4x True-Peak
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

                    const float tp = std::max(computeTruePeak4x(0, pL, agPostPrev), computeTruePeak4x(1, pR, agPostPrev));
                    agPostWinPeak = std::max(agPostWinPeak, tp);
                }
            }

            agSampleCount += n;
            if (agSampleCount >= agWinLen)
            {
                const double invN = 1.0 / static_cast<double>(agSampleCount);
                const float rawWinRms = static_cast<float>(std::sqrt(agRawSumSq * invN));

                if (isMeasuringAG && rawWinRms > 0.005f)
                {
                    if (agMutex.try_lock())
                    {
                        const float blockRK = static_cast<float>(agRawKSumSq * invN);
                        const float blockPK = static_cast<float>(agPostKSumSq * invN);
                        agRawSumSqAcc   += agRawSumSq * invN;
                        agRawKSumSqAcc  += blockRK;
                        agPostKSumSqAcc += blockPK;
                        agRawMaxPeakLin  = std::max(agRawMaxPeakLin, agRawWinPeak);
                        agPostMaxPeakLin = std::max(agPostMaxPeakLin, agPostWinPeak);
                        if (agEbuCount < kMaxEbuBlocks)
                        {
                            agBlockRawK[static_cast<size_t>(agEbuCount)]  = blockRK;
                            agBlockPostK[static_cast<size_t>(agEbuCount)] = blockPK;
                            ++agEbuCount;
                        }
                        ++agActiveFrames;
                        agReport.measuredSec = static_cast<float>(agActiveFrames) * 0.05f;
                        agMutex.unlock();
                    }
                }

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

            // 8. Global Mix + Output Gain + 4x True-Peak Lookahead Limiter + Constant-Power Pan + Master Bypass + REC MUTE
            const float limAtk = 1.0f - std::exp(-1.0f / (0.0004f * static_cast<float>(sampleRate)));
            const float limRel = 1.0f - std::exp(-1.0f / (0.065f  * static_cast<float>(sampleRate)));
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
                const float rm   = recMuteSmooth.getNextValue();

                float yL = (mixDryL[i] * (1.0f - mix) + sanitizeSample(wetL[i]) * mix) * gOut;
                float yR = (mixDryR[i] * (1.0f - mix) + sanitizeSample(wetR[i]) * mix) * gOut;

                // Constant-power Stereo Panning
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

                // Lookahead + 4x Inter-Sample True-Peak Limiter (Studio HQ uses 1.5 ms lookahead; Live uses 0 ms)
                const float detTp = std::max(computeTruePeak4x(0, yL, limPrev), computeTruePeak4x(1, yR, limPrev));
                const float targetLim = (detTp > ceiling) ? (ceiling / detTp) : 1.0f;
                limiterEnv += ((targetLim < limiterEnv) ? limAtk : limRel) * (targetLim - limiterEnv);

                if (limLatNow > 0 && limBufLen > 0)
                {
                    limDelayBuf[0][static_cast<size_t>(limWritePos)] = yL;
                    limDelayBuf[1][static_cast<size_t>(limWritePos)] = yR;
                    const int rPos = (limWritePos - limLatNow + limBufLen) % limBufLen;
                    yL = limDelayBuf[0][static_cast<size_t>(rPos)];
                    yR = limDelayBuf[1][static_cast<size_t>(rPos)];
                    limWritePos = (limWritePos + 1) % limBufLen;
                }

                yL = softProtectCeiling(yL * limiterEnv, ceiling);
                yR = softProtectCeiling(yR * limiterEnv, ceiling);

                // Smooth Master Bypass crossfade to full latency-aligned raw dry vocal
                if (bp > 0.0f)
                {
                    const float match = p.bypassLoudnessMatch ? bypassMatchGainLin : 1.0f;
                    yL = yL * (1.0f - bp) + (rawDryL[i] * match) * bp;
                    yR = yR * (1.0f - bp) + (rawDryR[i] * match) * bp;
                }

                // Mute monitor output smoothly for TALK dictation OR REC MUTE while DAW records
                const float monGain = tm * rm;
                yL = std::clamp(yL * monGain, -1.0f, 1.0f);
                yR = std::clamp(yR * monGain, -1.0f, 1.0f);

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

    const TuneModule&     getTuneModule() const noexcept       { return tuneModule; }
    void                  resetPitchHistory() noexcept         { tuneModule.getPitchDetectorMutable().resetChromaHistogram(); }
    const CleanupModule&  getCleanupModule() const noexcept    { return cleanupModule; }
    const ToneModule&     getToneModule() const noexcept       { return toneModule; }
    const DynamicsModule& getDynamicsModule() const noexcept   { return dynamicsModule; }
    const SpaceModule&    getSpaceModule() const noexcept      { return spaceModule; }
    const SpectrumTap&    getSpectrumTap() const noexcept      { return spectrumTap; }
    const SpectrumTap&    getPreEqSpectrumTap() const noexcept { return preEqSpectrumTap; }

    float getShortTermLufs() const noexcept { return shortTermLufsAtomic.load(std::memory_order_relaxed); }
    float getInputPeak() const noexcept     { return inputPeakAtomic.load(std::memory_order_relaxed); }
    float getOutputPeak() const noexcept    { return outputPeakAtomic.load(std::memory_order_relaxed); }
    float getInputPeakL() const noexcept    { return inputPeakLAtomic.load(std::memory_order_relaxed); }
    float getInputPeakR() const noexcept    { return inputPeakRAtomic.load(std::memory_order_relaxed); }
    float getOutputPeakL() const noexcept   { return outputPeakLAtomic.load(std::memory_order_relaxed); }
    float getOutputPeakR() const noexcept   { return outputPeakRAtomic.load(std::memory_order_relaxed); }
    float getInputRms() const noexcept      { return inputRmsAtomic.load(std::memory_order_relaxed); }
    float getOutputRms() const noexcept     { return outputRmsAtomic.load(std::memory_order_relaxed); }

private:
    static inline float sanitizeSample(float x) noexcept
    {
        return (std::isfinite(x)) ? std::clamp(x, -16.0f, 16.0f) : 0.0f;
    }

    // 4-point cubic inter-sample True-Peak detector (t = 0.25, 0.50, 0.75)
    static inline float computeTruePeak4x(int ch, float x, std::array<std::array<float, 3>, 2>& prev) noexcept
    {
        auto& h = prev[static_cast<size_t>(ch)];
        const float y0 = h[0], y1 = h[1], y2 = h[2], y3 = x;
        h[0] = y1; h[1] = y2; h[2] = y3;

        const float c0 = y1;
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);

        float pk = std::max(std::abs(y1), std::abs(y3));
        for (float t : { 0.25f, 0.50f, 0.75f })
            pk = std::max(pk, std::abs(((c3 * t + c2) * t + c1) * t + c0));
        return pk;
    }

    // Musical soft knee safety clip above 94% of ceiling (prevents harsh digital square clipping)
    static inline float softProtectCeiling(float x, float ceiling) noexcept
    {
        const float knee = ceiling * 0.94f;
        const float ax = std::abs(x);
        if (ax <= knee)
            return x;
        const float headroom = std::max(1e-4f, ceiling - knee);
        const float over = (ax - knee) / headroom;
        const float shaped = knee + headroom * std::tanh(over);
        return (x >= 0.0f) ? shaped : -shaped;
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

    int limLookaheadSamples = 72;
    int limBufLen = 512;
    std::array<std::vector<float>, 2> limDelayBuf;
    int limWritePos = 0;
    std::array<std::array<float, 3>, 2> limPrev {};
    std::array<std::array<float, 3>, 2> agPostPrev {};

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
    juce::SmoothedValue<float> recMuteSmooth;
    float limiterEnv = 1.0f;

    float bypassMatchGainLin = 1.0f;
    float bypassRawRmsSmooth = 0.0f;
    float bypassOutRmsSmooth = 0.0f;

    mutable std::mutex agMutex;
    AutoGainReport agReport;
    int agSampleCount = 0;
    double agRawSumSq = 0.0, agRawKSumSq = 0.0, agPostKSumSq = 0.0;
    float agRawWinPeak = 0.0f, agPostWinPeak = 0.0f;
    double agRawSumSqAcc = 0.0, agRawKSumSqAcc = 0.0, agPostKSumSqAcc = 0.0;
    float agRawMaxPeakLin = 0.0f, agPostMaxPeakLin = 0.0f;
    int agActiveFrames = 0;
    int agEbuCount = 0;
    std::vector<float> agBlockRawK;
    std::vector<float> agBlockPostK;

    std::atomic<bool>  agResetRequested    { false };
    std::atomic<int>   agScanStateAtomic   { 0 };
    std::atomic<float> agAppliedInDb       { 0.0f };
    std::atomic<float> agAppliedOutDb      { 0.0f };
    std::atomic<bool>  recMuteActiveAtomic { false };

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
