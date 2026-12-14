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

    // Called from UI thread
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
        monoScratch.assign(static_cast<size_t>(chunkMax), 0.0f);

        // Allocate dry alignment delay buffer large enough for studio Tune latency
        const int maxLat = std::max(1024, tuneModule.getLatencySamples(true, 1) + 64);
        latencyLineMax = maxLat;
        latencyDelay[0].assign(static_cast<size_t>(latencyLineMax), 0.0f);
        latencyDelay[1].assign(static_cast<size_t>(latencyLineMax), 0.0f);

        inputGainSmooth.reset(sampleRate, 0.02);
        outputGainSmooth.reset(sampleRate, 0.02);
        mixSmooth.reset(sampleRate, 0.02);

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
        spectrumTap.reset();

        std::fill(latencyDelay[0].begin(), latencyDelay[0].end(), 0.0f);
        std::fill(latencyDelay[1].begin(), latencyDelay[1].end(), 0.0f);
        latencyWritePos = 0;
        limiterEnv = 1.0f;

        inputGainSmooth.setCurrentAndTargetValue(1.0f);
        outputGainSmooth.setCurrentAndTargetValue(1.0f);
        mixSmooth.setCurrentAndTargetValue(1.0f);

        inputPeakAtomic.store(0.0f, std::memory_order_relaxed);
        outputPeakAtomic.store(0.0f, std::memory_order_relaxed);
    }

    int getLatencySamples(const ChainParams& p) const noexcept
    {
        return tuneModule.getLatencySamples(p.tune.active, p.tune.mode);
    }

    void process(juce::AudioBuffer<float>& hostBuffer, const ChainParams& p, ai::VocalAnalyzer* analyzer)
    {
        juce::ScopedNoDenormals noDenormals;

        const int totalSamples = hostBuffer.getNumSamples();
        const int hostChannels = hostBuffer.getNumChannels();
        if (totalSamples <= 0 || hostChannels <= 0)
            return;

        inputGainSmooth.setTargetValue(juce::Decibels::decibelsToGain(p.inputGainDb));
        outputGainSmooth.setTargetValue(juce::Decibels::decibelsToGain(p.outputGainDb));
        mixSmooth.setTargetValue(std::clamp(p.globalMixPct / 100.0f, 0.0f, 1.0f));

        const int currentLat = std::clamp(getLatencySamples(p), 0, latencyLineMax - 2);
        float maxInPeak = 0.0f;
        float maxOutPeak = 0.0f;

        // Chunk loop guarantees FL Studio arbitrary/variable block sizes never overflow preallocated buffers
        int offset = 0;
        while (offset < totalSamples)
        {
            const int n = std::min(kMaxChunkSize, totalSamples - offset);

            // Copy host chunk to internal stereo buffer (duplicates mono safely)
            for (int i = 0; i < n; ++i)
            {
                const float gIn = inputGainSmooth.getNextValue();
                const float sL = sanitizeSample(hostBuffer.getSample(0, offset + i)) * gIn;
                const float sR = (hostChannels > 1)
                    ? sanitizeSample(hostBuffer.getSample(1, offset + i)) * gIn
                    : sL;

                maxInPeak = std::max(maxInPeak, std::max(std::abs(sL), std::abs(sR)));

                chunkBuffer.setSample(0, i, sL);
                chunkBuffer.setSample(1, i, sR);

                // Push to dry latency compensation delay line for phase-aligned parallel Global Mix
                latencyDelay[0][static_cast<size_t>(latencyWritePos)] = sL;
                latencyDelay[1][static_cast<size_t>(latencyWritePos)] = sR;
                const int readIdx = (latencyWritePos - currentLat + latencyLineMax) % latencyLineMax;
                dryDelayBuffer.setSample(0, i, latencyDelay[0][static_cast<size_t>(readIdx)]);
                dryDelayBuffer.setSample(1, i, latencyDelay[1][static_cast<size_t>(readIdx)]);
                latencyWritePos = (latencyWritePos + 1) % latencyLineMax;

                monoScratch[static_cast<size_t>(i)] = 0.5f * (sL + sR);
            }

            // Feed dry vocal audio to VocalAnalyzer before effects
            if (analyzer != nullptr)
                analyzer->pushAudio(monoScratch.data(), n, tuneModule.getPitchDetector());

            // 1. Tune (Pitch correction + Octave Bend)
            tuneModule.process(chunkBuffer, n, p.tune);

            // 2. Cleanup (De-Esser + Gate)
            cleanupModule.process(chunkBuffer, n, p.cleanup);

            // 3. Tone (EQ + Character + Dynamic Air)
            toneModule.process(chunkBuffer, n, p.tone);

            // Tap post-Tone signal for live Spectrum visualizer
            {
                const float* l = chunkBuffer.getReadPointer(0);
                const float* r = chunkBuffer.getReadPointer(1);
                for (int i = 0; i < n; ++i)
                    monoScratch[static_cast<size_t>(i)] = 0.5f * (l[i] + r[i]);
                spectrumTap.push(monoScratch.data(), n);
            }

            // 4. Dynamics (Compressor + Glue + 2x Tape + Exciter)
            dynamicsModule.process(chunkBuffer, n, p.dynamics);

            // 5. FX Pre-Space
            fxModule.processPreSpace(chunkBuffer, n, p.fx);

            // 6. Space (Reverb + Sync Delay + Vocal Ducking)
            spaceModule.process(chunkBuffer, n, p.space);

            // 7. FX Post-Space (+SPACE)
            fxModule.processPostSpace(chunkBuffer, n, p.fx);

            // 8. Global Dry/Wet Mix + Output Gain + Safety Limiter (-0.3 dBFS) + NaN Guard
            const float limAtk = 1.0f - std::exp(-1.0f / (0.0005f * static_cast<float>(sampleRate)));
            const float limRel = 1.0f - std::exp(-1.0f / (0.060f  * static_cast<float>(sampleRate)));
            const float ceiling = 0.966f; // -0.3 dBFS

            float* wetL = chunkBuffer.getWritePointer(0);
            float* wetR = chunkBuffer.getWritePointer(1);
            const float* dryL = dryDelayBuffer.getReadPointer(0);
            const float* dryR = dryDelayBuffer.getReadPointer(1);

            for (int i = 0; i < n; ++i)
            {
                const float mix  = mixSmooth.getNextValue();
                const float gOut = outputGainSmooth.getNextValue();

                float yL = (dryL[i] * (1.0f - mix) + sanitizeSample(wetL[i]) * mix) * gOut;
                float yR = (dryR[i] * (1.0f - mix) + sanitizeSample(wetR[i]) * mix) * gOut;

                const float peak = std::max(std::abs(yL), std::abs(yR));
                const float targetLim = (peak > ceiling) ? (ceiling / peak) : 1.0f;
                limiterEnv += ((targetLim < limiterEnv) ? limAtk : limRel) * (targetLim - limiterEnv);

                yL = std::clamp(yL * limiterEnv, -1.0f, 1.0f);
                yR = std::clamp(yR * limiterEnv, -1.0f, 1.0f);

                maxOutPeak = std::max(maxOutPeak, std::max(std::abs(yL), std::abs(yR)));

                if (hostChannels == 1)
                {
                    hostBuffer.setSample(0, offset + i, 0.5f * (yL + yR));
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

        // Smooth decay peak meters
        const float prevIn = inputPeakAtomic.load(std::memory_order_relaxed);
        const float prevOut = outputPeakAtomic.load(std::memory_order_relaxed);
        inputPeakAtomic.store(std::max(maxInPeak, prevIn * 0.85f), std::memory_order_relaxed);
        outputPeakAtomic.store(std::max(maxOutPeak, prevOut * 0.85f), std::memory_order_relaxed);
    }

    const TuneModule&     getTuneModule() const noexcept     { return tuneModule; }
    void                  resetPitchHistory() noexcept       { tuneModule.getPitchDetectorMutable().resetChromaHistogram(); }
    const CleanupModule&  getCleanupModule() const noexcept  { return cleanupModule; }
    const ToneModule&     getToneModule() const noexcept     { return toneModule; }
    const DynamicsModule& getDynamicsModule() const noexcept { return dynamicsModule; }
    const SpaceModule&    getSpaceModule() const noexcept    { return spaceModule; }
    const SpectrumTap&    getSpectrumTap() const noexcept    { return spectrumTap; }

    float getInputPeak() const noexcept  { return inputPeakAtomic.load(std::memory_order_relaxed); }
    float getOutputPeak() const noexcept { return outputPeakAtomic.load(std::memory_order_relaxed); }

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
    SpectrumTap    spectrumTap;

    juce::AudioBuffer<float> chunkBuffer;
    juce::AudioBuffer<float> dryDelayBuffer;
    std::vector<float> monoScratch;

    int latencyLineMax = 8192;
    std::array<std::vector<float>, 2> latencyDelay;
    int latencyWritePos = 0;

    juce::SmoothedValue<float> inputGainSmooth;
    juce::SmoothedValue<float> outputGainSmooth;
    juce::SmoothedValue<float> mixSmooth;
    float limiterEnv = 1.0f;

    std::atomic<float> inputPeakAtomic { 0.0f };
    std::atomic<float> outputPeakAtomic { 0.0f };
};

} // namespace voxcraft::dsp
