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
    bool  active            = true;
    bool  studioHighQuality = true;  // 4x Oversampling on Tape & Exciter in Studio HQ mode, 2x in Live mode
    int   compCharacter     = 0;     // 0..5: Punch, Silk, Smooth, Warm, Dense, FET
    float compAmount        = 38.0f; // 0..100 %
    float glueAmount        = 22.0f; // 0..100 %
    float tapeAmount        = 15.0f; // 0..100 %
    float exciterAmount     = 18.0f; // 0..100 %
};

class DynamicsModule
{
public:
    static constexpr int kMaxChunk = 512;

    void prepare(double newSampleRate, int maxBlockSize)
    {
        sampleRate = std::max(8000.0, newSampleRate);
        maxPreparedBlock = std::max(kMaxChunk, maxBlockSize);

        tapeOs2x = std::make_unique<juce::dsp::Oversampling<float>>(
            2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true);
        tapeOs2x->initProcessing(static_cast<size_t>(maxPreparedBlock));

        tapeOs4x = std::make_unique<juce::dsp::Oversampling<float>>(
            2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true);
        tapeOs4x->initProcessing(static_cast<size_t>(maxPreparedBlock));

        exciterOs2x = std::make_unique<juce::dsp::Oversampling<float>>(
            2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true);
        exciterOs2x->initProcessing(static_cast<size_t>(maxPreparedBlock));

        exciterOs4x = std::make_unique<juce::dsp::Oversampling<float>>(
            2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true);
        exciterOs4x->initProcessing(static_cast<size_t>(maxPreparedBlock));

        reset();
    }

    void reset()
    {
        if (tapeOs2x)    tapeOs2x->reset();
        if (tapeOs4x)    tapeOs4x->reset();
        if (exciterOs2x) exciterOs2x->reset();
        if (exciterOs4x) exciterOs4x->reset();

        compEnvDb = -60.0f;
        glueEnvDb = -60.0f;
        glueSlowEnv = -60.0f;
        compGrSmoothDb = 0.0f;
        glueGrSmoothDb = 0.0f;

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

        // 1. Primary Compressor character table (distinct sonic profiles)
        struct CompProfile { float atkMs; float relMs; float ratio; float kneeDb; float baseThresh; float sat; };
        static constexpr std::array<CompProfile, 6> profiles {{
            { 12.0f,  78.0f, 4.4f,  3.5f, -14.5f, 0.02f }, // 0 Punch: modern pop/rap transient snap
            { 22.0f, 135.0f, 2.8f,  9.5f, -15.5f, 0.04f }, // 1 Silk: airy R&B vocal polish
            { 32.0f, 195.0f, 2.3f, 12.0f, -16.5f, 0.00f }, // 2 Smooth: transparent acoustic/ballad
            { 17.0f, 150.0f, 3.6f,  6.5f, -15.0f, 0.14f }, // 3 Warm: thick opto/transformer sheen
            {  4.5f,  65.0f, 5.8f,  3.0f, -13.0f, 0.07f }, // 4 Dense: glued modern hip-hop/trap lock
            {  0.6f,  46.0f, 7.2f,  2.0f, -13.5f, 0.18f }  // 5 FET: 1176-style aggressive forward bite
        }};

        const auto& prof = profiles[static_cast<size_t>(std::clamp(p.compCharacter, 0, 5))];
        const float compNorm = std::clamp(p.compAmount / 100.0f, 0.0f, 1.0f);
        const float glueNorm = std::clamp(p.glueAmount / 100.0f, 0.0f, 1.0f);

        const float compThreshDb = prof.baseThresh - compNorm * 22.0f;
        const float compRatio    = 1.0f + (prof.ratio - 1.0f) * (0.28f + 0.72f * compNorm);
        const float compAtkC = 1.0f - std::exp(-1.0f / ((prof.atkMs * 0.001f) * sr));
        const float compRelC = 1.0f - std::exp(-1.0f / ((prof.relMs * 0.001f) * sr));

        // Proportional GR tracker time constants (makeup reacts only to REAL gain reduction!)
        const float grMkAtk = 1.0f - std::exp(-1.0f / (0.045f * sr));
        const float grMkRel = 1.0f - std::exp(-1.0f / (0.420f * sr));

        // 2. Opto Glue stage
        const float glueThreshDb = -13.5f - glueNorm * 18.0f;
        const float glueRatio    = 1.0f + 1.65f * glueNorm;
        const float glueAtkC     = 1.0f - std::exp(-1.0f / (0.011f * sr));
        const float glueFastRelC = 1.0f - std::exp(-1.0f / (0.075f * sr));
        const float glueSlowRelC = 1.0f - std::exp(-1.0f / (0.450f * sr));

        float maxCompGr = 0.0f;
        float maxGlueGr = 0.0f;

        float* ch0 = buffer.getWritePointer(0);
        float* ch1 = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;

        for (int i = 0; i < numSamples; ++i)
        {
            float sL = ch0[i];
            float sR = ch1 ? ch1[i] : sL;

            // Stage A: Main Compressor with dynamic GR-proportional makeup
            if (compNorm > 0.005f)
            {
                const float peak = std::max(std::abs(sL), std::abs(sR));
                const float inDb = 20.0f * std::log10(std::max(1e-5f, peak));
                const float c = (inDb > compEnvDb) ? compAtkC : compRelC;
                compEnvDb += c * (inDb - compEnvDb);

                const float grDb = computeSoftKneeGr(compEnvDb, compThreshDb, compRatio, prof.kneeDb);
                if (grDb > maxCompGr)
                    maxCompGr = grDb;

                if (peak > 0.002f || grDb > compGrSmoothDb)
                    compGrSmoothDb += ((grDb > compGrSmoothDb) ? grMkAtk : grMkRel) * (grDb - compGrSmoothDb);

                const float dynMakeupDb = std::clamp(compGrSmoothDb * 0.65f, 0.0f, 7.5f);
                const float gainLin = std::pow(10.0f, (-grDb + dynMakeupDb) / 20.0f);
                sL *= gainLin;
                sR *= gainLin;

                if (prof.sat > 0.01f)
                {
                    const float drive = 1.0f + prof.sat * compNorm * 1.45f;
                    const float norm  = 1.0f / std::max(0.4f, std::tanh(drive));
                    sL = std::tanh(sL * drive) * norm;
                    if (ch1) sR = std::tanh(sR * drive) * norm;
                }
            }
            else
            {
                compGrSmoothDb *= 0.999f;
            }

            // Stage B: Glue Opto Leveler with dynamic GR-proportional makeup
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

                const float grDb = computeSoftKneeGr(glueEnvDb, glueThreshDb, glueRatio, 6.5f);
                if (grDb > maxGlueGr)
                    maxGlueGr = grDb;

                if (rmsApprox > 0.002f || grDb > glueGrSmoothDb)
                    glueGrSmoothDb += ((grDb > glueGrSmoothDb) ? grMkAtk : grMkRel) * (grDb - glueGrSmoothDb);

                const float dynGlueMakeupDb = std::clamp(glueGrSmoothDb * 0.60f, 0.0f, 4.5f);
                const float gainLin = std::pow(10.0f, (-grDb + dynGlueMakeupDb) / 20.0f);
                sL *= gainLin;
                sR *= gainLin;
            }
            else
            {
                glueGrSmoothDb *= 0.999f;
            }

            ch0[i] = sL;
            if (ch1) ch1[i] = sR;
        }

        compGrDbAtomic.store(maxCompGr, std::memory_order_relaxed);
        glueGrDbAtomic.store(maxGlueGr, std::memory_order_relaxed);

        const bool use4x = p.studioHighQuality && tapeOs4x && exciterOs4x;
        if (use4x != lastUse4x)
        {
            if (tapeOs2x) tapeOs2x->reset();
            if (tapeOs4x) tapeOs4x->reset();
            if (exciterOs2x) exciterOs2x->reset();
            if (exciterOs4x) exciterOs4x->reset();
            lastUse4x = use4x;
        }

        // Stage C: 2x/4x Oversampled Analog Tape Saturation (safe sub-chunking if numSamples > maxPreparedBlock)
        const float tapeNorm = std::clamp(p.tapeAmount / 100.0f, 0.0f, 1.0f);
        auto* activeTapeOs = use4x ? tapeOs4x.get() : tapeOs2x.get();
        if (tapeNorm > 0.005f && activeTapeOs != nullptr)
        {
            int pos = 0;
            while (pos < numSamples)
            {
                const int subN = std::min(maxPreparedBlock, numSamples - pos);
                float* ptrs[2] = { ch0 + pos, ch1 ? (ch1 + pos) : (ch0 + pos) };
                juce::dsp::AudioBlock<float> block(ptrs, static_cast<size_t>(numCh), static_cast<size_t>(subN));
                auto osBlock = activeTapeOs->processSamplesUp(block);

                const float drive = 1.0f + tapeNorm * 2.5f;
                const float bias = 0.07f * tapeNorm;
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
                activeTapeOs->processSamplesDown(block);
                pos += subN;
            }

            const float lpAlpha = 1.0f - std::exp(-2.0f * 3.1415926535f * 13800.0f / sr);
            const float tapeBlendLp = 0.32f * tapeNorm;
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

        // Stage D: 2x/4x Oversampled Smooth Upper-Mid / Air Exciter (>3.4 kHz, silky & alias-free)
        const float excNorm = std::clamp(p.exciterAmount / 100.0f, 0.0f, 1.0f);
        auto* activeExcOs = use4x ? exciterOs4x.get() : exciterOs2x.get();
        if (excNorm > 0.005f && activeExcOs != nullptr)
        {
            const float osSr = sr * (use4x ? 4.0f : 2.0f);
            const float hpAlpha = std::exp(-2.0f * 3.1415926535f * 3400.0f / osSr);
            const float lpAlpha = 1.0f - std::exp(-2.0f * 3.1415926535f * 13500.0f / osSr);
            const float excBlend = excNorm * 0.34f;
            const float drive = 1.15f + 1.5f * excNorm;

            int pos = 0;
            while (pos < numSamples)
            {
                const int subN = std::min(maxPreparedBlock, numSamples - pos);
                float* ptrs[2] = { ch0 + pos, ch1 ? (ch1 + pos) : (ch0 + pos) };
                juce::dsp::AudioBlock<float> block(ptrs, static_cast<size_t>(numCh), static_cast<size_t>(subN));
                auto osBlock = activeExcOs->processSamplesUp(block);

                const size_t osSamples = osBlock.getNumSamples();
                for (size_t ch = 0; ch < osBlock.getNumChannels(); ++ch)
                {
                    float* ptr = osBlock.getChannelPointer(ch);
                    for (size_t k = 0; k < osSamples; ++k)
                    {
                        const float x = ptr[k];
                        exciterHp1[ch] = (1.0f - hpAlpha) * x + hpAlpha * exciterHp1[ch];
                        const float hp1 = x - exciterHp1[ch];
                        exciterHp2[ch] = (1.0f - hpAlpha) * hp1 + hpAlpha * exciterHp2[ch];
                        const float hi = hp1 - exciterHp2[ch];

                        const float driven = hi * drive;
                        const float harm = std::tanh(driven + 0.18f * driven * driven) - hi * 0.55f;

                        const float dc = harm - excDcX[ch] + 0.994f * excDcY[ch];
                        excDcX[ch] = harm;
                        excDcY[ch] = dc;
                        exciterLp[ch] += lpAlpha * (dc - exciterLp[ch]);

                        ptr[k] = x + exciterLp[ch] * excBlend;
                    }
                }
                activeExcOs->processSamplesDown(block);
                pos += subN;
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
    int maxPreparedBlock = kMaxChunk;
    bool lastUse4x = true;
    std::unique_ptr<juce::dsp::Oversampling<float>> tapeOs2x;
    std::unique_ptr<juce::dsp::Oversampling<float>> tapeOs4x;
    std::unique_ptr<juce::dsp::Oversampling<float>> exciterOs2x;
    std::unique_ptr<juce::dsp::Oversampling<float>> exciterOs4x;

    float compEnvDb = -60.0f;
    float glueEnvDb = -60.0f;
    float glueSlowEnv = -60.0f;
    float compGrSmoothDb = 0.0f;
    float glueGrSmoothDb = 0.0f;

    std::array<float, 2> dcX1 {}, dcY1 {}, tapeLpZ {};
    std::array<float, 2> exciterHp1 {}, exciterHp2 {}, exciterLp {}, excDcX {}, excDcY {};

    std::atomic<float> compGrDbAtomic { 0.0f };
    std::atomic<float> glueGrDbAtomic { 0.0f };
};

} // namespace voxcraft::dsp
