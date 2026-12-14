#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>

namespace voxcraft::dsp
{

struct DynamicsParams
{
    bool  active        = true;
    int   compCharacter = 0;     // 0..5: Punch, Silk, Smooth, Warm, Dense, FET
    float compAmount    = 38.0f; // 0..100 %
    float glueAmount    = 22.0f; // 0..100 %
    float tapeAmount    = 15.0f; // 0..100 %
    float exciterAmount = 18.0f; // 0..100 %
};

class DynamicsModule
{
public:
    static constexpr int kMaxChunk = 512;

    void prepare(double newSampleRate, int maxBlockSize)
    {
        sampleRate = std::max(8000.0, newSampleRate);
        const int maxBlk = std::max(kMaxChunk, maxBlockSize);

        tapeOversampling = std::make_unique<juce::dsp::Oversampling<float>>(
            2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true);
        tapeOversampling->initProcessing(static_cast<size_t>(maxBlk));

        reset();
    }

    void reset()
    {
        if (tapeOversampling)
            tapeOversampling->reset();

        compEnvDb = -60.0f;
        glueEnvDb = -60.0f;
        glueSlowEnv = 0.0f;

        for (int ch = 0; ch < 2; ++ch)
        {
            dcX1[ch] = dcY1[ch] = 0.0f;
            tapeLpZ[ch] = 0.0f;
            exciterHp1[ch] = exciterHp2[ch] = 0.0f;
            exciterLp[ch] = 0.0f;
            excDcX[ch] = excDcY[ch] = 0.0f;
        }
        compGrDbAtomic.store(0.0f, std::memory_order_relaxed);
        glueGrDbAtomic.store(0.0f, std::memory_order_relaxed);
    }

    void process(juce::AudioBuffer<float>& buffer, int numSamples, const DynamicsParams& p)
    {
        if (numSamples <= 0)
            return;

        if (! p.active)
        {
            compGrDbAtomic.store(0.0f, std::memory_order_relaxed);
            glueGrDbAtomic.store(0.0f, std::memory_order_relaxed);
            return;
        }

        const int numCh = std::min(2, buffer.getNumChannels());
        const float sr = static_cast<float>(sampleRate);

        // 1. Primary Compressor character table
        struct CompProfile { float atkMs; float relMs; float ratio; float kneeDb; float baseThresh; float sat; };
        static constexpr std::array<CompProfile, 6> profiles {{
            { 14.0f,  85.0f, 4.2f, 4.0f, -14.0f, 0.00f }, // 0 Punch
            { 20.0f, 130.0f, 3.0f, 8.0f, -15.0f, 0.03f }, // 1 Silk
            { 28.0f, 185.0f, 2.5f, 10.f, -16.0f, 0.00f }, // 2 Smooth
            { 18.0f, 145.0f, 3.5f, 6.0f, -15.0f, 0.12f }, // 3 Warm
            {  5.0f,  68.0f, 5.5f, 3.0f, -13.0f, 0.05f }, // 4 Dense
            {  0.8f,  52.0f, 6.5f, 2.5f, -14.0f, 0.16f }  // 5 FET
        }};

        const auto& prof = profiles[static_cast<size_t>(std::clamp(p.compCharacter, 0, 5))];
        const float compNorm = std::clamp(p.compAmount / 100.0f, 0.0f, 1.0f);
        const float glueNorm = std::clamp(p.glueAmount / 100.0f, 0.0f, 1.0f);

        const float compThreshDb = prof.baseThresh - compNorm * 22.0f; // down to -36 dB
        const float compRatio    = 1.0f + (prof.ratio - 1.0f) * (0.3f + 0.7f * compNorm);
        const float compAtkC = 1.0f - std::exp(-1.0f / ((prof.atkMs * 0.001f) * sr));
        const float compRelC = 1.0f - std::exp(-1.0f / ((prof.relMs * 0.001f) * sr));
        const float compMakeupDb = compNorm * (3.2f + (prof.ratio - 2.5f) * 0.75f);
        const float compMakeupLin = std::pow(10.0f, compMakeupDb / 20.0f);

        // 2. Opto Glue stage
        const float glueThreshDb = -13.0f - glueNorm * 18.0f;
        const float glueRatio    = 1.0f + 1.5f * glueNorm;
        const float glueAtkC     = 1.0f - std::exp(-1.0f / (0.012f * sr));
        const float glueFastRelC = 1.0f - std::exp(-1.0f / (0.075f * sr));
        const float glueSlowRelC = 1.0f - std::exp(-1.0f / (0.450f * sr));
        const float glueMakeupLin = std::pow(10.0f, (glueNorm * 3.0f) / 20.0f);

        float maxCompGr = 0.0f;
        float maxGlueGr = 0.0f;

        float* ch0 = buffer.getWritePointer(0);
        float* ch1 = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;

        for (int i = 0; i < numSamples; ++i)
        {
            float sL = ch0[i];
            float sR = ch1 ? ch1[i] : sL;

            // Stage A: Main Compressor
            if (compNorm > 0.005f)
            {
                const float peak = std::max(std::abs(sL), std::abs(sR));
                const float inDb = 20.0f * std::log10(std::max(1e-5f, peak));
                const float c = (inDb > compEnvDb) ? compAtkC : compRelC;
                compEnvDb += c * (inDb - compEnvDb);

                const float grDb = computeSoftKneeGr(compEnvDb, compThreshDb, compRatio, prof.kneeDb);
                if (grDb > maxCompGr)
                    maxCompGr = grDb;

                const float gainLin = std::pow(10.0f, -grDb / 20.0f) * compMakeupLin;
                sL *= gainLin;
                sR *= gainLin;

                if (prof.sat > 0.01f)
                {
                    const float drive = 1.0f + prof.sat * compNorm * 1.4f;
                    sL = std::tanh(sL * drive) / std::tanh(drive);
                    if (ch1) sR = std::tanh(sR * drive) / std::tanh(drive);
                }
            }

            // Stage B: Glue Opto Leveler
            if (glueNorm > 0.005f)
            {
                const float rmsApprox = 0.5f * (std::abs(sL) + std::abs(sR));
                const float inDb = 20.0f * std::log10(std::max(1e-5f, rmsApprox));
                if (inDb > glueEnvDb)
                {
                    glueEnvDb += glueAtkC * (inDb - glueEnvDb);
                    glueSlowEnv += glueAtkC * 0.35f * (inDb - glueSlowEnv);
                }
                else
                {
                    glueSlowEnv += glueSlowRelC * (inDb - glueSlowEnv);
                    const float targetRel = 0.65f * inDb + 0.35f * glueSlowEnv;
                    glueEnvDb += glueFastRelC * (targetRel - glueEnvDb);
                }

                const float grDb = computeSoftKneeGr(glueEnvDb, glueThreshDb, glueRatio, 6.0f);
                if (grDb > maxGlueGr)
                    maxGlueGr = grDb;

                const float gainLin = std::pow(10.0f, -grDb / 20.0f) * glueMakeupLin;
                sL *= gainLin;
                sR *= gainLin;
            }

            ch0[i] = sL;
            if (ch1) ch1[i] = sR;
        }

        compGrDbAtomic.store(maxCompGr, std::memory_order_relaxed);
        glueGrDbAtomic.store(maxGlueGr, std::memory_order_relaxed);

        // Stage C: 2x Oversampled Analog Tape Saturation
        const float tapeNorm = std::clamp(p.tapeAmount / 100.0f, 0.0f, 1.0f);
        if (tapeNorm > 0.005f && tapeOversampling)
        {
            juce::dsp::AudioBlock<float> block(buffer.getArrayOfWritePointers(),
                                               static_cast<size_t>(numCh),
                                               static_cast<size_t>(numSamples));
            auto osBlock = tapeOversampling->processSamplesUp(block);

            const float drive = 1.0f + tapeNorm * 2.8f;
            const float bias = 0.08f * tapeNorm;
            const float biasOffset = std::tanh(bias);
            const float normComp = 1.0f / std::max(0.4f, std::tanh(drive));

            const size_t osSamples = osBlock.getNumSamples();
            for (size_t ch = 0; ch < osBlock.getNumChannels(); ++ch)
            {
                float* ptr = osBlock.getChannelPointer(ch);
                for (size_t k = 0; k < osSamples; ++k)
                {
                    const float x = ptr[k] * drive + bias;
                    const float y = (std::tanh(x) - biasOffset) * normComp;
                    ptr[k] = ptr[k] * (1.0f - tapeNorm) + y * tapeNorm;
                }
            }

            tapeOversampling->processSamplesDown(block);

            // DC blocker + gentle tape HF rolloff
            const float lpAlpha = 1.0f - std::exp(-2.0f * 3.1415926535f * 13800.0f / sr);
            const float tapeBlendLp = 0.35f * tapeNorm;
            for (int ch = 0; ch < numCh; ++ch)
            {
                float* ptr = buffer.getWritePointer(ch);
                for (int i = 0; i < numSamples; ++i)
                {
                    const float x = ptr[i];
                    const float dc = x - dcX1[static_cast<size_t>(ch)] + 0.995f * dcY1[static_cast<size_t>(ch)];
                    dcX1[static_cast<size_t>(ch)] = x;
                    dcY1[static_cast<size_t>(ch)] = dc;

                    tapeLpZ[static_cast<size_t>(ch)] += lpAlpha * (dc - tapeLpZ[static_cast<size_t>(ch)]);
                    ptr[i] = dc * (1.0f - tapeBlendLp) + tapeLpZ[static_cast<size_t>(ch)] * tapeBlendLp;
                }
            }
        }

        // Stage D: Upper-mid / Air Harmonic Exciter (>3.2 kHz)
        const float excNorm = std::clamp(p.exciterAmount / 100.0f, 0.0f, 1.0f);
        if (excNorm > 0.005f)
        {
            const float hpAlpha = std::exp(-2.0f * 3.1415926535f * 3200.0f / sr);
            const float lpAlpha = 1.0f - std::exp(-2.0f * 3.1415926535f * 15500.0f / sr);
            const float excBlend = excNorm * 0.42f;

            for (int ch = 0; ch < numCh; ++ch)
            {
                float* ptr = buffer.getWritePointer(ch);
                const size_t c = static_cast<size_t>(ch);
                for (int i = 0; i < numSamples; ++i)
                {
                    const float x = ptr[i];
                    // 1-pole cascaded HPF
                    exciterHp1[c] = (1.0f - hpAlpha) * x + hpAlpha * exciterHp1[c];
                    const float hp1 = x - exciterHp1[c];
                    exciterHp2[c] = (1.0f - hpAlpha) * hp1 + hpAlpha * exciterHp2[c];
                    const float hi = hp1 - exciterHp2[c];

                    // Soft asymmetric harmonic enrichment
                    const float driven = hi * (1.2f + 1.8f * excNorm);
                    const float harm = std::tanh(driven + 0.25f * driven * driven) - hi * 0.6f;

                    // Remove DC and smooth ultra highs
                    const float dc = harm - excDcX[c] + 0.992f * excDcY[c];
                    excDcX[c] = harm;
                    excDcY[c] = dc;
                    exciterLp[c] += lpAlpha * (dc - exciterLp[c]);

                    ptr[i] = x + exciterLp[c] * excBlend;
                }
            }
        }
    }

    float getCompGrDb() const noexcept { return compGrDbAtomic.load(std::memory_order_relaxed); }
    float getGlueGrDb() const noexcept { return glueGrDbAtomic.load(std::memory_order_relaxed); }

private:
    static inline float computeSoftKneeGr(float inDb, float threshDb, float ratio, float kneeDb) noexcept
    {
        const float slope = 1.0f - 1.0f / std::max(1.01f, ratio);
        const float halfKnee = 0.5f * kneeDb;
        const float diff = inDb - threshDb;

        if (diff <= -halfKnee)
            return 0.0f;
        if (diff >= halfKnee)
            return diff * slope;

        const float x = diff + halfKnee;
        return slope * (x * x) / (2.0f * std::max(0.01f, kneeDb));
    }

    double sampleRate = 48000.0;
    std::unique_ptr<juce::dsp::Oversampling<float>> tapeOversampling;

    float compEnvDb = -60.0f;
    float glueEnvDb = -60.0f;
    float glueSlowEnv = 0.0f;

    std::array<float, 2> dcX1 {}, dcY1 {}, tapeLpZ {};
    std::array<float, 2> exciterHp1 {}, exciterHp2 {}, exciterLp {}, excDcX {}, excDcY {};

    std::atomic<float> compGrDbAtomic { 0.0f };
    std::atomic<float> glueGrDbAtomic { 0.0f };
};

} // namespace voxcraft::dsp
