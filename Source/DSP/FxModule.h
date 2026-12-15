#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

namespace voxcraft::dsp
{

struct FxParams
{
    bool  active            = false;
    bool  studioHighQuality = true;  // 4x oversampling for Distortion/Warmth/Tube/Lo-Fi/Phone in Studio HQ, 2x in Live
    int   fx1Type           = 1;     // 0..10
    float fx1Amount         = 25.0f; // 0..100 %
    bool  fx1PostSpace      = false;
    int   fx2Type           = 0;     // 0..10
    float fx2Amount         = 0.0f;  // 0..100 %
    bool  fx2PostSpace      = false;
};

class FxSlot
{
public:
    static constexpr int kMaxChunk = 512;

    void prepare(double newSampleRate, int maxBlockSize = kMaxChunk)
    {
        sampleRate = std::max(8000.0, newSampleRate);
        maxPreparedBlock = std::max(kMaxChunk, maxBlockSize);

        delayMax = std::max(1024, static_cast<int>(sampleRate * 0.08)); // 80 ms
        delayBuf[0].assign(static_cast<size_t>(delayMax), 0.0f);
        delayBuf[1].assign(static_cast<size_t>(delayMax), 0.0f);

        os2x = std::make_unique<juce::dsp::Oversampling<float>>(
            2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true);
        os2x->initProcessing(static_cast<size_t>(maxPreparedBlock));

        os4x = std::make_unique<juce::dsp::Oversampling<float>>(
            2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true);
        os4x->initProcessing(static_cast<size_t>(maxPreparedBlock));

        reset();
    }

    void reset()
    {
        if (os2x) os2x->reset();
        if (os4x) os4x->reset();
        lastUse4x = true;

        std::fill(delayBuf[0].begin(), delayBuf[0].end(), 0.0f);
        std::fill(delayBuf[1].begin(), delayBuf[1].end(), 0.0f);
        delayWrite = 0;
        lfoPhase1 = 0.0f;
        lfoPhase2 = 1.57f;
        lfoPhase3 = 3.14f;
        for (int ch = 0; ch < 2; ++ch)
        {
            apState[ch].fill(0.0f);
            wideApState[ch].fill(0.0f);
            lpState[ch] = 0.0f;
            hpState[ch] = 0.0f;
            hpState2[ch] = 0.0f;
            dcX[ch] = dcY[ch] = 0.0f;
        }
    }

    void process(juce::AudioBuffer<float>& buffer, int numSamples, int type, float amountPct, bool studioHq = true)
    {
        if (numSamples <= 0 || type <= 0 || amountPct <= 0.1f)
            return;

        const int numCh = std::min(2, buffer.getNumChannels());
        const float sr = static_cast<float>(sampleRate);
        const float amt = std::clamp(amountPct / 100.0f, 0.0f, 1.0f);

        const bool use4x = studioHq && os4x != nullptr;
        if (use4x != lastUse4x)
        {
            if (os2x) os2x->reset();
            if (os4x) os4x->reset();
            lastUse4x = use4x;
        }

        float* ch0 = buffer.getWritePointer(0);
        float* ch1 = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;

        switch (type)
        {
            case 1: // Widener (Mono-safe 4-stage Complementary Allpass Stereo Diffuser + M/S Side Air)
            {
                static constexpr std::array<float, 4> fL { 380.0f, 920.0f, 2100.0f, 4800.0f };
                static constexpr std::array<float, 4> fR { 510.0f, 1240.0f, 2900.0f, 6300.0f };
                std::array<float, 4> cL {}, cR {};
                for (int s = 0; s < 4; ++s)
                {
                    const float tL = std::tan(3.14159265f * std::clamp(fL[static_cast<size_t>(s)], 80.0f, sr * 0.42f) / sr);
                    const float tR = std::tan(3.14159265f * std::clamp(fR[static_cast<size_t>(s)], 80.0f, sr * 0.42f) / sr);
                    cL[static_cast<size_t>(s)] = (tL - 1.0f) / (tL + 1.0f);
                    cR[static_cast<size_t>(s)] = (tR - 1.0f) / (tR + 1.0f);
                }

                const float sideHpAlpha = std::exp(-2.0f * 3.14159265f * 250.0f / sr);
                const float diffBlend = amt * 0.62f;
                const float widthBoost = amt * 0.55f;

                for (int i = 0; i < numSamples; ++i)
                {
                    const float l = ch0[i];
                    const float r = ch1 ? ch1[i] : l;
                    const float mono = 0.5f * (l + r);

                    float apL = mono;
                    float apR = mono;
                    for (int s = 0; s < 4; ++s)
                    {
                        const size_t idx = static_cast<size_t>(s);
                        const float yL = cL[idx] * apL + wideApState[0][idx];
                        wideApState[0][idx] = apL - cL[idx] * yL;
                        apL = yL;

                        const float yR = cR[idx] * apR + wideApState[1][idx];
                        wideApState[1][idx] = apR - cR[idx] * yR;
                        apR = yR;
                    }

                    const float mid = mono;
                    const float sideRaw = 0.5f * (l - r) + 0.5f * (apL - apR) * diffBlend;
                    hpState[0] = (1.0f - sideHpAlpha) * sideRaw + sideHpAlpha * hpState[0];
                    const float side = sideRaw - hpState[0];

                    const float outL = mid + side * (1.0f + widthBoost);
                    const float outR = mid - side * (1.0f + widthBoost);

                    ch0[i] = outL;
                    if (ch1) ch1[i] = outR;
                }
                break;
            }

            case 2: // Chorus (dual modulated stereo chorus with 4-point Cubic Hermite interpolation)
            {
                const float baseDelay = 0.014f * sr;
                const float modDepth  = (0.0045f * amt) * sr;
                const float inc = (2.0f * 3.14159265f * (0.45f + 0.55f * amt)) / sr;
                for (int i = 0; i < numSamples; ++i)
                {
                    const float l = ch0[i];
                    const float r = ch1 ? ch1[i] : l;
                    delayBuf[0][static_cast<size_t>(delayWrite)] = l;
                    delayBuf[1][static_cast<size_t>(delayWrite)] = r;

                    lfoPhase1 = wrapPhase(lfoPhase1 + inc);
                    lfoPhase2 = wrapPhase(lfoPhase2 + inc * 1.07f);
                    const float wL = readCubic(0, baseDelay + std::sin(lfoPhase1) * modDepth);
                    const float wR = readCubic(1, baseDelay + std::cos(lfoPhase2) * modDepth);
                    delayWrite = (delayWrite + 1) % delayMax;

                    const float mix = 0.52f * amt;
                    ch0[i] = l * (1.0f - 0.35f * mix) + wL * mix;
                    if (ch1) ch1[i] = r * (1.0f - 0.35f * mix) + wR * mix;
                }
                break;
            }

            case 3: // Wobble (tape wow + flutter pitch vibrato, Cubic Hermite)
            {
                const float baseDelay = 0.008f * sr;
                const float inc1 = (2.0f * 3.14159265f * 1.15f) / sr;
                const float inc2 = (2.0f * 3.14159265f * 4.30f) / sr;
                const float depth1 = (0.0032f * amt) * sr;
                const float depth2 = (0.0008f * amt) * sr;
                for (int i = 0; i < numSamples; ++i)
                {
                    const float l = ch0[i];
                    const float r = ch1 ? ch1[i] : l;
                    delayBuf[0][static_cast<size_t>(delayWrite)] = l;
                    delayBuf[1][static_cast<size_t>(delayWrite)] = r;

                    lfoPhase1 = wrapPhase(lfoPhase1 + inc1);
                    lfoPhase2 = wrapPhase(lfoPhase2 + inc2);
                    const float mod = std::sin(lfoPhase1) * depth1 + std::sin(lfoPhase2) * depth2;
                    const float d = std::max(3.0f, baseDelay + mod);
                    const float wL = readCubic(0, d);
                    const float wR = readCubic(1, d);
                    delayWrite = (delayWrite + 1) % delayMax;

                    ch0[i] = l * (1.0f - amt) + wL * amt;
                    if (ch1) ch1[i] = r * (1.0f - amt) + wR * amt;
                }
                break;
            }

            case 4: // Phaser (4-stage swept allpass)
            {
                const float inc = (2.0f * 3.14159265f * (0.35f + 0.9f * amt)) / sr;
                const float fb = 0.45f * amt;
                for (int i = 0; i < numSamples; ++i)
                {
                    lfoPhase1 = wrapPhase(lfoPhase1 + inc);
                    const float sweepL = 0.5f + 0.5f * std::sin(lfoPhase1);
                    const float sweepR = 0.5f + 0.5f * std::sin(lfoPhase1 + 1.2f);

                    const float freqL = 320.0f * std::pow(9.0f, sweepL);
                    const float freqR = 320.0f * std::pow(9.0f, sweepR);

                    auto runAp = [&](int ch, float in, float freq) -> float
                    {
                        const float t = std::tan(3.14159265f * std::clamp(freq, 80.0f, sr * 0.4f) / sr);
                        const float c = (t - 1.0f) / (t + 1.0f);
                        float x = in + apState[static_cast<size_t>(ch)][3] * fb;
                        for (int s = 0; s < 4; ++s)
                        {
                            const float prev = apState[static_cast<size_t>(ch)][static_cast<size_t>(s)];
                            const float y = -c * x + prev;
                            apState[static_cast<size_t>(ch)][static_cast<size_t>(s)] = x + c * y;
                            x = y;
                        }
                        return x;
                    };

                    const float l = ch0[i];
                    const float pL = runAp(0, l, freqL);
                    ch0[i] = l * (1.0f - 0.5f * amt) + pL * (0.5f * amt);

                    if (ch1)
                    {
                        const float r = ch1[i];
                        const float pR = runAp(1, r, freqR);
                        ch1[i] = r * (1.0f - 0.5f * amt) + pR * (0.5f * amt);
                    }
                }
                break;
            }

            case 5: // Ensemble (3-voice lush stereo detune, Cubic Hermite)
            {
                const float baseD = 0.017f * sr;
                const float d1 = (0.0040f * amt) * sr;
                const float d2 = (0.0025f * amt) * sr;
                const float inc1 = (2.0f * 3.14159265f * 0.35f) / sr;
                const float inc2 = (2.0f * 3.14159265f * 1.25f) / sr;
                const float inc3 = (2.0f * 3.14159265f * 2.15f) / sr;
                for (int i = 0; i < numSamples; ++i)
                {
                    const float l = ch0[i];
                    const float r = ch1 ? ch1[i] : l;
                    delayBuf[0][static_cast<size_t>(delayWrite)] = l;
                    delayBuf[1][static_cast<size_t>(delayWrite)] = r;

                    lfoPhase1 = wrapPhase(lfoPhase1 + inc1);
                    lfoPhase2 = wrapPhase(lfoPhase2 + inc2);
                    lfoPhase3 = wrapPhase(lfoPhase3 + inc3);

                    const float v1L = readCubic(0, baseD + std::sin(lfoPhase1) * d1);
                    const float v2L = readCubic(0, baseD + 5.0f + std::sin(lfoPhase2 + 2.1f) * d2);
                    const float v3L = readCubic(0, baseD + 9.0f + std::sin(lfoPhase3 + 4.2f) * d1 * 0.7f);

                    const float v1R = readCubic(1, baseD + std::cos(lfoPhase1) * d1);
                    const float v2R = readCubic(1, baseD + 5.0f + std::cos(lfoPhase2 + 2.1f) * d2);
                    const float v3R = readCubic(1, baseD + 9.0f + std::cos(lfoPhase3 + 4.2f) * d1 * 0.7f);

                    delayWrite = (delayWrite + 1) % delayMax;

                    const float ensL = (v1L + v2L + v3L) * 0.333f;
                    const float ensR = (v1R + v2R + v3R) * 0.333f;
                    const float mix = 0.62f * amt;
                    ch0[i] = l * (1.0f - 0.38f * mix) + ensL * mix;
                    if (ch1) ch1[i] = r * (1.0f - 0.38f * mix) + ensR * mix;
                }
                break;
            }

            case 6: // Distortion (2x/4x Oversampled asymmetric overdrive + cabinet tone)
            {
                const float drive = 1.0f + amt * 7.5f;
                const float comp = 1.0f / std::pow(drive, 0.58f);
                runOversampledNonlinear(buffer, numSamples, use4x, [drive, comp](float x) noexcept
                {
                    return std::tanh(x * drive + 0.12f * x * x * drive) * comp;
                }, amt * 0.75f, 5800.0f);
                break;
            }

            case 7: // Analog Warmth (2x/4x Oversampled transformer saturation)
            {
                const float drive = 1.0f + amt * 2.0f;
                const float comp = 1.0f / std::pow(drive, 0.45f);
                runOversampledNonlinear(buffer, numSamples, use4x, [drive, comp](float x) noexcept
                {
                    return std::tanh(x * drive + 0.14f * x * x) * comp;
                }, amt * 0.80f, 10500.0f);
                break;
            }

            case 8: // Tube Drive (2x/4x Oversampled triode overdrive)
            {
                const float drive = 1.0f + amt * 3.8f;
                const float comp = 1.0f / std::pow(drive, 0.52f);
                const float bias = 0.14f * amt;
                const float biasOff = std::tanh(bias);
                runOversampledNonlinear(buffer, numSamples, use4x, [drive, comp, bias, biasOff](float x) noexcept
                {
                    return (std::tanh(x * drive + bias) - biasOff) * comp;
                }, amt * 0.80f, 8200.0f);
                break;
            }

            case 9: // Lo-Fi Tape (Cubic Hermite wow + 2x/4x Oversampled tape crush + warm bandlimit)
            {
                const float hpAlpha = std::exp(-2.0f * 3.14159265f * (180.0f + 160.0f * amt) / sr);
                const float lpAlpha = 1.0f - std::exp(-2.0f * 3.14159265f * (9500.0f - 5200.0f * amt) / sr);
                const float inc = (2.0f * 3.14159265f * 1.6f) / sr;
                const float baseD = 0.006f * sr;
                const float modD  = (0.0018f * amt) * sr;
                const float drive = 1.0f + 2.0f * amt;
                const float comp  = 1.0f / std::pow(drive, 0.45f);

                // Step A: Pitch wow into delay line
                for (int i = 0; i < numSamples; ++i)
                {
                    const float l = ch0[i];
                    const float r = ch1 ? ch1[i] : l;
                    delayBuf[0][static_cast<size_t>(delayWrite)] = l;
                    delayBuf[1][static_cast<size_t>(delayWrite)] = r;

                    lfoPhase1 = wrapPhase(lfoPhase1 + inc);
                    const float d = baseD + std::sin(lfoPhase1) * modD;
                    const float wL = readCubic(0, d);
                    const float wR = readCubic(1, d);
                    delayWrite = (delayWrite + 1) % delayMax;

                    ch0[i] = l * (1.0f - amt * 0.65f) + wL * (amt * 0.65f);
                    if (ch1) ch1[i] = r * (1.0f - amt * 0.65f) + wR * (amt * 0.65f);
                }

                // Step B: 2x/4x oversampled tape saturation + bandlimit
                runOversampledNonlinear(buffer, numSamples, use4x, [drive, comp](float x) noexcept
                {
                    return std::tanh(x * drive) * comp;
                }, amt, 9500.0f - 5200.0f * amt);

                for (int ch = 0; ch < numCh; ++ch)
                {
                    float* ptr = buffer.getWritePointer(ch);
                    const size_t c = static_cast<size_t>(ch);
                    for (int i = 0; i < numSamples; ++i)
                    {
                        const float x = ptr[i];
                        hpState[c] = (1.0f - hpAlpha) * x + hpAlpha * hpState[c];
                        const float hp = x - hpState[c];
                        lpState[c] += lpAlpha * (hp - lpState[c]);
                        ptr[i] = x * (1.0f - amt) + lpState[c] * amt;
                    }
                }
                break;
            }

            case 10: // Phone (380 Hz - 2.9 kHz bandpass + 2x/4x Oversampled carbon mic crunch)
            {
                const float hpAlpha = std::exp(-2.0f * 3.14159265f * 420.0f / sr);
                const float lpAlpha = 1.0f - std::exp(-2.0f * 3.14159265f * 2900.0f / sr);
                const float drive = 1.8f + 1.5f * amt;
                const float comp  = 1.0f / std::pow(drive, 0.42f);

                // Pre-emphasis bandpass
                for (int ch = 0; ch < numCh; ++ch)
                {
                    float* ptr = buffer.getWritePointer(ch);
                    const size_t c = static_cast<size_t>(ch);
                    for (int i = 0; i < numSamples; ++i)
                    {
                        const float x = ptr[i];
                        hpState[c] = (1.0f - hpAlpha) * x + hpAlpha * hpState[c];
                        const float h1 = x - hpState[c];
                        hpState2[c] = (1.0f - hpAlpha) * h1 + hpAlpha * hpState2[c];
                        const float h2 = h1 - hpState2[c];
                        lpState[c] += lpAlpha * (h2 - lpState[c]);
                        ptr[i] = x * (1.0f - amt) + lpState[c] * amt;
                    }
                }

                // 2x/4x Oversampled microphone saturation
                runOversampledNonlinear(buffer, numSamples, use4x, [drive, comp](float x) noexcept
                {
                    return std::tanh(x * drive) * comp;
                }, amt, 3100.0f);
                break;
            }

            default:
                break;
        }
    }

private:
    template <typename ShaperFn>
    void runOversampledNonlinear(juce::AudioBuffer<float>& buffer, int numSamples, bool use4x,
                                 ShaperFn&& shaper, float wetBlend, float postLpHz)
    {
        const int numCh = std::min(2, buffer.getNumChannels());
        const float sr = static_cast<float>(sampleRate);
        const float lpAlpha = 1.0f - std::exp(-2.0f * 3.14159265f * std::clamp(postLpHz, 800.0f, sr * 0.42f) / sr);
        float* ch0 = buffer.getWritePointer(0);
        float* ch1 = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;
        auto* activeOs = use4x ? os4x.get() : os2x.get();

        if (activeOs != nullptr)
        {
            int pos = 0;
            while (pos < numSamples)
            {
                const int subN = std::min(maxPreparedBlock, numSamples - pos);
                float* ptrs[2] = { ch0 + pos, ch1 ? (ch1 + pos) : (ch0 + pos) };
                juce::dsp::AudioBlock<float> block(ptrs, static_cast<size_t>(numCh), static_cast<size_t>(subN));
                auto osBlock = activeOs->processSamplesUp(block);
                const size_t osSamples = osBlock.getNumSamples();
                for (size_t ch = 0; ch < osBlock.getNumChannels(); ++ch)
                {
                    float* ptr = osBlock.getChannelPointer(ch);
                    for (size_t k = 0; k < osSamples; ++k)
                    {
                        const float x = ptr[k];
                        ptr[k] = x * (1.0f - wetBlend) + shaper(x) * wetBlend;
                    }
                }
                activeOs->processSamplesDown(block);
                pos += subN;
            }
        }

        for (int ch = 0; ch < numCh; ++ch)
        {
            float* ptr = buffer.getWritePointer(ch);
            const size_t c = static_cast<size_t>(ch);
            for (int i = 0; i < numSamples; ++i)
            {
                lpState[c] += lpAlpha * (ptr[i] - lpState[c]);
                ptr[i] = removeDc(ch, lpState[c]);
            }
        }
    }

    static inline float wrapPhase(float p) noexcept
    {
        if (p >= 6.2831853f) p -= 6.2831853f;
        return p;
    }

    inline float readCubic(int ch, float delaySamp) const noexcept
    {
        const auto& buf = delayBuf[static_cast<size_t>(ch)];
        float rp = static_cast<float>(delayWrite) - std::clamp(delaySamp, 2.0f, static_cast<float>(delayMax - 4));
        while (rp < 0.0f) rp += static_cast<float>(delayMax);
        const int i1 = static_cast<int>(rp) % delayMax;
        const int i0 = (i1 - 1 + delayMax) % delayMax;
        const int i2 = (i1 + 1) % delayMax;
        const int i3 = (i1 + 2) % delayMax;
        const float t = rp - std::floor(rp);

        const float y0 = buf[static_cast<size_t>(i0)];
        const float y1 = buf[static_cast<size_t>(i1)];
        const float y2 = buf[static_cast<size_t>(i2)];
        const float y3 = buf[static_cast<size_t>(i3)];

        const float c0 = y1;
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + c0;
    }

    inline float removeDc(int ch, float x) noexcept
    {
        const size_t c = static_cast<size_t>(ch);
        const float y = x - dcX[c] + 0.995f * dcY[c];
        dcX[c] = x;
        dcY[c] = y;
        return y;
    }

    double sampleRate = 48000.0;
    int maxPreparedBlock = kMaxChunk;
    int delayMax = 4096;
    std::array<std::vector<float>, 2> delayBuf;
    int delayWrite = 0;
    bool lastUse4x = true;

    std::unique_ptr<juce::dsp::Oversampling<float>> os2x;
    std::unique_ptr<juce::dsp::Oversampling<float>> os4x;

    float lfoPhase1 = 0.0f;
    float lfoPhase2 = 1.57f;
    float lfoPhase3 = 3.14f;

    std::array<std::array<float, 4>, 2> apState {};
    std::array<std::array<float, 4>, 2> wideApState {};
    std::array<float, 2> lpState {}, hpState {}, hpState2 {}, dcX {}, dcY {};
};

class FxModule
{
public:
    void prepare(double newSampleRate, int maxBlockSize = 512)
    {
        slot1.prepare(newSampleRate, maxBlockSize);
        slot2.prepare(newSampleRate, maxBlockSize);
    }

    void reset()
    {
        slot1.reset();
        slot2.reset();
    }

    void processPreSpace(juce::AudioBuffer<float>& buffer, int numSamples, const FxParams& p)
    {
        if (! p.active)
            return;
        if (! p.fx1PostSpace && p.fx1Type > 0)
            slot1.process(buffer, numSamples, p.fx1Type, p.fx1Amount, p.studioHighQuality);
        if (! p.fx2PostSpace && p.fx2Type > 0)
            slot2.process(buffer, numSamples, p.fx2Type, p.fx2Amount, p.studioHighQuality);
    }

    void processPostSpace(juce::AudioBuffer<float>& buffer, int numSamples, const FxParams& p)
    {
        if (! p.active)
            return;
        if (p.fx1PostSpace && p.fx1Type > 0)
            slot1.process(buffer, numSamples, p.fx1Type, p.fx1Amount, p.studioHighQuality);
        if (p.fx2PostSpace && p.fx2Type > 0)
            slot2.process(buffer, numSamples, p.fx2Type, p.fx2Amount, p.studioHighQuality);
    }

private:
    FxSlot slot1;
    FxSlot slot2;
};

} // namespace voxcraft::dsp
