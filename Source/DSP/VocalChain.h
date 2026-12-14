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
#include <vector>

namespace voxcraft::dsp
{

struct ChainParams
{
    bool  masterBypass = false;
    bool  autoGain     = true;
    float globalPanPct = 0.0f; // -100 (Left Ear) .. 0 (Center) .. +100 (Right Ear)

    float inputGainDb  = 0.0f;
    float outputGainDb = 0.0f;
    float globalMixPct = 100.0f;

    TuneParams     tune;
    CleanupParams  cleanup;
    ToneParams     tone;
    DynamicsParams dynamics;
    SpaceParams    space;
    FxParams       fx;
};

// Lock-free SPSC-friendly circular sample collector for 60fps UI FFT Spectrum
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
        uint32_t start = endIdx - static_cast<uint32_t>(n);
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

        chunkBuffer.setSize(2, chunkMax, false, true, true);
        dryDelayBuffer.setSize(2, chunkMax, false, true, true);
        rawDryDelayBuffer.setSize(2, chunkMax, false, true, true);
        monoScratch.assign(static_cast<size_t>(chunkMax), 0.0f);
        rawMonoScratch.assign(static_cast<size_t>(chunkMax), 0.0f);

        // Allocate dry alignment delay lines large enough for Studio Tune latency
        const int maxLat = std::max(2048, tuneModule.getLatencySamples(true, 1) + 128);
        latencyLineMax = maxLat;
        latencyDelay[0].assign(static_cast<size_t>(latencyLineMax), 0.0f);
        latencyDelay[1].assign(static_cast<size_t>(latencyLineMax), 0.0f);
        rawLatencyDelay[0].assign(static_cast<size_t>(latencyLineMax), 0.0f);
        rawLatencyDelay[1].assign(static_cast<size_t>(latencyLineMax), 0.0f);

        inputGainSmooth.reset(sampleRate, 0.025);
        outputGainSmooth.reset(sampleRate, 0.025);
        mixSmooth.reset(sampleRate, 0.020);
        panSmooth.reset(sampleRate, 0.018);
        bypassSmooth.reset(sampleRate, 0.015);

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

        std::fill(latencyDelay[0].begin(), latencyDelay[0].end(), 0.0f);
        std::fill(latencyDelay[1].begin(), latencyDelay[1].end(), 0.0f);
        std::fill(rawLatencyDelay[0].begin(), rawLatencyDelay[0].end(), 0.0f);
        std::fill(rawLatencyDelay[1].begin(), rawLatencyDelay[1].end(), 0.0f);
        latencyWritePos = 0;
        limiterEnv = 1.0f;

        autoInGainDb = 0.0f;
        autoOutGainDb = 0.0f;
        agSampleCount = 0;
        agRawSumSq = 0.0;
        agPreSumSq = 0.0;
        agPostSumSq = 0.0;
        preChainRmsSmooth = 0.0f;
        postChainRmsSmooth = 0.0f;
        hasPendingAutoInTrim.store(false, std::memory_order_relaxed);

        inputGainSmooth.setCurrentAndTargetValue(1.0f);
        outputGainSmooth.setCurrentAndTargetValue(1.0f);
        mixSmooth.setCurrentAndTargetValue(1.0f);
        panSmooth.setCurrentAndTargetValue(0.0f);
        bypassSmooth.setCurrentAndTargetValue(0.0f);

        autoInGainDbAtomic.store(0.0f, std::memory_order_relaxed);
        autoOutGainDbAtomic.store(0.0f, std::memory_order_relaxed);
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

    // Lock-free call from UI thread when 5s Guided Voice Scan completes
    void applyMeasuredInputTrimDb(float trimDb) noexcept
    {
        pendingAutoInTrimDb.store(std::clamp(trimDb, -12.0f, 16.0f), std::memory_order_relaxed);
        hasPendingAutoInTrim.store(true, std::memory_order_release);
    }

    void process(juce::AudioBuffer<float>& hostBuffer, const ChainParams& p, ai::VocalAnalyzer* analyzer)
    {
        juce::ScopedNoDenormals noDenormals;

        const int totalSamples = hostBuffer.getNumSamples();
        const int hostChannels = hostBuffer.getNumChannels();
        if (totalSamples <= 0 || hostChannels <= 0)
            return;

        if (hasPendingAutoInTrim.exchange(false, std::memory_order_acquire))
            autoInGainDb = std::clamp(pendingAutoInTrimDb.load(std::memory_order_relaxed), -12.0f, 16.0f);

        if (! p.autoGain)
        {
            autoInGainDb  *= 0.85f;
            autoOutGainDb *= 0.85f;
            if (std::abs(autoInGainDb) < 0.01f) autoInGainDb = 0.0f;
            if (std::abs(autoOutGainDb) < 0.01f) autoOutGainDb = 0.0f;
        }

        const float effInDb  = std::clamp(p.inputGainDb + (p.autoGain ? autoInGainDb : 0.0f), -24.0f, 24.0f);
        const float effOutDb = std::clamp(p.outputGainDb + (p.autoGain ? autoOutGainDb : 0.0f), -24.0f, 24.0f);
        const float manualInLin = juce::Decibels::decibelsToGain(p.inputGainDb);

        inputGainSmooth.setTargetValue(juce::Decibels::decibelsToGain(effInDb));
        outputGainSmooth.setTargetValue(juce::Decibels::decibelsToGain(effOutDb));
        mixSmooth.setTargetValue(std::clamp(p.globalMixPct / 100.0f, 0.0f, 1.0f));
        panSmooth.setTargetValue(std::clamp(p.globalPanPct / 100.0f, -1.0f, 1.0f));
        bypassSmooth.setTargetValue(p.masterBypass ? 1.0f : 0.0f);

        const int currentLat = std::clamp(getLatencySamples(p), 0, latencyLineMax - 2);
        const int agWinLen   = std::max(256, static_cast<int>(sampleRate * 0.040)); // 40 ms RMS window

        float maxInPeakL = 0.0f, maxInPeakR = 0.0f;
        float maxOutPeakL = 0.0f, maxOutPeakR = 0.0f;
        double inSumSq = 0.0, outSumSq = 0.0;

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
                agRawSumSq += static_cast<double>(rawMono) * static_cast<double>(rawMono);

                const float gIn = inputGainSmooth.getNextValue();
                const float sL = rawL * gIn;
                const float sR = rawR * gIn;
                const float preMono = 0.5f * (sL + sR);
                agPreSumSq += static_cast<double>(preMono) * static_cast<double>(preMono);

                chunkBuffer.setSample(0, i, sL);
                chunkBuffer.setSample(1, i, sR);

                // Push to both latency-aligned delay lines:
                // rawLatencyDelay = un-gained dry (for clean Master Bypass)
                // latencyDelay    = input-gained dry (for parallel Global Mix)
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

                rawMonoScratch[static_cast<size_t>(i)] = rawMono * manualInLin;
            }

            // Feed vocal analyzer using consistent manual-trimmed input (independent of auto-gain movement!)
            if (analyzer != nullptr)
                analyzer->pushAudio(rawMonoScratch.data(), n, tuneModule.getPitchDetector());

            // 1. Tune (Pitch correction + Octave Bend)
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

            // 4. Dynamics (Compressor + Glue + 2x Tape + 2x Exciter)
            dynamicsModule.process(chunkBuffer, n, p.dynamics);

            // 5. FX Pre-Space
            fxModule.processPreSpace(chunkBuffer, n, p.fx);

            // 6. Space (Abbey Road Reverb + Sync Delay + Vocal Ducking)
            spaceModule.process(chunkBuffer, n, p.space);

            // 7. FX Post-Space (+SPACE)
            fxModule.processPostSpace(chunkBuffer, n, p.fx);

            // Measure active Post-Chain wet energy for Auto-Gain loudness matching
            {
                const float* l = chunkBuffer.getReadPointer(0);
                const float* r = chunkBuffer.getReadPointer(1);
                for (int i = 0; i < n; ++i)
                {
                    const float wm = 0.5f * (sanitizeSample(l[i]) + sanitizeSample(r[i]));
                    agPostSumSq += static_cast<double>(wm) * static_cast<double>(wm);
                }
            }

            agSampleCount += n;
            if (agSampleCount >= agWinLen)
            {
                const double invN = 1.0 / static_cast<double>(agSampleCount);
                const float rawWinRms  = static_cast<float>(std::sqrt(agRawSumSq  * invN));
                const float preWinRms  = static_cast<float>(std::sqrt(agPreSumSq  * invN));
                const float postWinRms = static_cast<float>(std::sqrt(agPostSumSq * invN));

                agSampleCount = 0;
                agRawSumSq = agPreSumSq = agPostSumSq = 0.0;

                // Only ride Auto-Gain when active voice is present (> -44 dBFS); freeze on silence!
                if (p.autoGain && ! p.masterBypass && rawWinRms > 0.0063f)
                {
                    // Auto Input Trim targeting -18 dBFS active RMS
                    const float targetInDb = std::clamp(20.0f * std::log10(0.1259f / rawWinRms) - p.inputGainDb, -12.0f, 16.0f);
                    autoInGainDb += 0.07f * (targetInDb - autoInGainDb);

                    // Auto Output Loudness Match (target +1.2 dB polish over pre-chain vocal)
                    preChainRmsSmooth  = (preChainRmsSmooth  < 1e-5f) ? preWinRms  : (preChainRmsSmooth  * 0.72f + preWinRms  * 0.28f);
                    postChainRmsSmooth = (postChainRmsSmooth < 1e-5f) ? postWinRms : (postChainRmsSmooth * 0.72f + postWinRms * 0.28f);
                    if (postChainRmsSmooth > 0.002f && preChainRmsSmooth > 0.002f)
                    {
                        const float desiredOut = preChainRmsSmooth * 1.15f; // +1.2 dB broadcast clarity
                        const float diffDb = 20.0f * std::log10(desiredOut / postChainRmsSmooth);
                        const float targetOutDb = std::clamp(autoOutGainDb + diffDb * 0.35f, -9.0f, 9.0f);
                        autoOutGainDb += 0.09f * (targetOutDb - autoOutGainDb);
                    }
                }
            }

            // 8. Global Dry/Wet Mix + Output Gain + Constant-Power Stereo Pan + Master Bypass + Safety Limiter
            const float limAtk = 1.0f - std::exp(-1.0f / (0.0005f * static_cast<float>(sampleRate)));
            const float limRel = 1.0f - std::exp(-1.0f / (0.060f  * static_cast<float>(sampleRate)));
            const float ceiling = 0.966f; // -0.3 dBFS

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
                    yL = yL * (1.0f - bp) + rawDryL[i] * bp;
                    yR = yR * (1.0f - bp) + rawDryR[i] * bp;
                }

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

        autoInGainDbAtomic.store(p.autoGain ? autoInGainDb : 0.0f, std::memory_order_relaxed);
        autoOutGainDbAtomic.store(p.autoGain ? autoOutGainDb : 0.0f, std::memory_order_relaxed);
    }

    const TuneModule&     getTuneModule() const noexcept     { return tuneModule; }
    void                  resetPitchHistory() noexcept       { tuneModule.getPitchDetectorMutable().resetChromaHistogram(); }
    const CleanupModule&  getCleanupModule() const noexcept  { return cleanupModule; }
    const ToneModule&     getToneModule() const noexcept     { return toneModule; }
    const DynamicsModule& getDynamicsModule() const noexcept { return dynamicsModule; }
    const SpaceModule&    getSpaceModule() const noexcept    { return spaceModule; }
    const SpectrumTap&    getSpectrumTap() const noexcept    { return spectrumTap; }
    const SpectrumTap&    getPreEqSpectrumTap() const noexcept { return preEqSpectrumTap; }

    float getInputPeak() const noexcept    { return inputPeakAtomic.load(std::memory_order_relaxed); }
    float getOutputPeak() const noexcept   { return outputPeakAtomic.load(std::memory_order_relaxed); }
    float getInputPeakL() const noexcept   { return inputPeakLAtomic.load(std::memory_order_relaxed); }
    float getInputPeakR() const noexcept   { return inputPeakRAtomic.load(std::memory_order_relaxed); }
    float getOutputPeakL() const noexcept  { return outputPeakLAtomic.load(std::memory_order_relaxed); }
    float getOutputPeakR() const noexcept  { return outputPeakRAtomic.load(std::memory_order_relaxed); }
    float getInputRms() const noexcept     { return inputRmsAtomic.load(std::memory_order_relaxed); }
    float getOutputRms() const noexcept    { return outputRmsAtomic.load(std::memory_order_relaxed); }
    float getAutoInGainDb() const noexcept  { return autoInGainDbAtomic.load(std::memory_order_relaxed); }
    float getAutoOutGainDb() const noexcept { return autoOutGainDbAtomic.load(std::memory_order_relaxed); }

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
    float limiterEnv = 1.0f;

    float autoInGainDb = 0.0f;
    float autoOutGainDb = 0.0f;
    int agSampleCount = 0;
    double agRawSumSq = 0.0, agPreSumSq = 0.0, agPostSumSq = 0.0;
    float preChainRmsSmooth = 0.0f, postChainRmsSmooth = 0.0f;

    std::atomic<bool>  hasPendingAutoInTrim { false };
    std::atomic<float> pendingAutoInTrimDb  { 0.0f };
    std::atomic<float> autoInGainDbAtomic   { 0.0f };
    std::atomic<float> autoOutGainDbAtomic  { 0.0f };

    std::atomic<float> inputPeakAtomic  { 0.0f };
    std::atomic<float> outputPeakAtomic { 0.0f };
    std::atomic<float> inputPeakLAtomic { 0.0f };
    std::atomic<float> inputPeakRAtomic { 0.0f };
    std::atomic<float> outputPeakLAtomic { 0.0f };
    std::atomic<float> outputPeakRAtomic { 0.0f };
    std::atomic<float> inputRmsAtomic   { 0.0f };
    std::atomic<float> outputRmsAtomic  { 0.0f };
};

} // namespace voxcraft::dsp
