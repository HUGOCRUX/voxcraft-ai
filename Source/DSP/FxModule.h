#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace voxcraft::dsp
{

struct FxParams
{
    bool  active       = false;
    int   fx1Type      = 1;     // 0..10
    float fx1Amount    = 25.0f; // 0..100 %
    bool  fx1PostSpace = false;
    int   fx2Type      = 0;     // 0..10
    float fx2Amount    = 0.0f;  // 0..100 %
    bool  fx2PostSpace = false;
};

class FxSlot
{
public:
    void prepare(double newSampleRate)
    {
        sampleRate = std::max(8000.0, newSampleRate);
        delayMax = std::max(1024, static_cast<int>(sampleRate * 0.08)); // 80 ms
        delayBuf[0].assign(static_cast<size_t>(delayMax), 0.0f);
        delayBuf[1].assign(static_cast<size_t>(delayMax), 0.0f);
        reset();
    }

    void reset()
    {
        std::fill(delayBuf[0].begin(), delayBuf[0].end(), 0.0f);
        std::fill(delayBuf[1].begin(), delayBuf[1].end(), 0.0f);
        delayWrite = 0;
        lfoPhase1 = 0.0f;
        lfoPhase2 = 1.57f;
        lfoPhase3 = 3.14f;
        for (int ch = 0; ch < 2; ++ch)
        {
            apState[ch].fill(0.0f);
            lpState[ch] = 0.0f;
            hpState[ch] = 0.0f;
            hpState2[ch] = 0.0f;
            dcX[ch] = dcY[ch] = 0.0f;
        }
    }

    void process(juce::AudioBuffer<float>& buffer, int numSamples, int type, float amountPct)
    {
        if (numSamples <= 0 || type <= 0 || amountPct <= 0.1f)
            return;

        const int numCh = std::min(2, buffer.getNumChannels());
        const float sr = static_cast<float>(sampleRate);
        const float amt = std::clamp(amountPct / 100.0f, 0.0f, 1.0f);

        float* ch0 = buffer.getWritePointer(0);
        float* ch1 = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;

        switch (type)
        {
            case 1: // Widener (micro-delay + mono-safe HPF M/S air)
            {
                const float haasSamples = std::clamp(0.011f * sr, 8.0f, static_cast<float>(delayMax - 8));
                const float widthBoost = amt * 0.65f;
                const float sideHpAlpha = std::exp(-2.0f * 3.14159265f * 260.0f / sr);
                for (int i = 0; i < numSamples; ++i)
                {
                    const float l = ch0[i];
                    const float r = ch1 ? ch1[i] : l;
                    delayBuf[0][static_cast<size_t>(delayWrite)] = l;
                    delayBuf[1][static_cast<size_t>(delayWrite)] = r;

                    const float dl = readInterp(0, haasSamples);
                    const float dr = readInterp(1, haasSamples * 1.37f);
                    delayWrite = (delayWrite + 1) % delayMax;

                    const float mid  = 0.5f * (l + r);
                    const float sideRaw = 0.5f * (l - r) + 0.32f * (dr - dl) * amt;
                    // HPF Side above 260 Hz keeps vocal fundamental rock-solid in center/mono
                    hpState[0] = (1.0f - sideHpAlpha) * sideRaw + sideHpAlpha * hpState[0];
                    const float side = sideRaw - hpState[0];
                    const float outL = mid + side * (1.0f + widthBoost);
                    const float outR = mid - side * (1.0f + widthBoost);

                    ch0[i] = outL;
                    if (ch1) ch1[i] = outR;
                }
                break;
            }

            case 2: // Chorus (dual modulated stereo chorus)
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
                    const float wL = readInterp(0, baseDelay + std::sin(lfoPhase1) * modDepth);
                    const float wR = readInterp(1, baseDelay + std::cos(lfoPhase2) * modDepth);
                    delayWrite = (delayWrite + 1) % delayMax;

                    const float mix = 0.52f * amt;
                    ch0[i] = l * (1.0f - 0.35f * mix) + wL * mix;
                    if (ch1) ch1[i] = r * (1.0f - 0.35f * mix) + wR * mix;
                }
                break;
            }

            case 3: // Wobble (tape wow + flutter pitch vibrato)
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
                    const float d = std::max(2.0f, baseDelay + mod);
                    const float wL = readInterp(0, d);
                    const float wR = readInterp(1, d);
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

            case 5: // Ensemble (3-voice lush stereo detune)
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

                    const float v1L = readInterp(0, baseD + std::sin(lfoPhase1) * d1);
                    const float v2L = readInterp(0, baseD + 5.0f + std::sin(lfoPhase2 + 2.1f) * d2);
                    const float v3L = readInterp(0, baseD + 9.0f + std::sin(lfoPhase3 + 4.2f) * d1 * 0.7f);

                    const float v1R = readInterp(1, baseD + std::cos(lfoPhase1) * d1);
                    const float v2R = readInterp(1, baseD + 5.0f + std::cos(lfoPhase2 + 2.1f) * d2);
                    const float v3R = readInterp(1, baseD + 9.0f + std::cos(lfoPhase3 + 4.2f) * d1 * 0.7f);

                    delayWrite = (delayWrite + 1) % delayMax;

                    const float ensL = (v1L + v2L + v3L) * 0.333f;
                    const float ensR = (v1R + v2R + v3R) * 0.333f;
                    const float mix = 0.62f * amt;
                    ch0[i] = l * (1.0f - 0.38f * mix) + ensL * mix;
                    if (ch1) ch1[i] = r * (1.0f - 0.38f * mix) + ensR * mix;
                }
                break;
            }

            case 6: // Distortion (level-compensated punchy asymmetric overdrive + cabinet tone)
            {
                const float drive = 1.0f + amt * 7.5f;
                const float lpAlpha = 1.0f - std::exp(-2.0f * 3.14159265f * 5800.0f / sr);
                const float comp = 1.0f / std::pow(drive, 0.58f);
                for (int i = 0; i < numSamples; ++i)
                {
                    for (int ch = 0; ch < numCh; ++ch)
                    {
                        float* ptr = (ch == 0) ? ch0 : ch1;
                        const float x = ptr[i];
                        const float d = std::tanh(x * drive + 0.12f * x * x * drive) * comp;
                        lpState[static_cast<size_t>(ch)] += lpAlpha * (d - lpState[static_cast<size_t>(ch)]);
                        const float dc = removeDc(ch, lpState[static_cast<size_t>(ch)]);
                        ptr[i] = x * (1.0f - amt * 0.75f) + dc * (amt * 0.75f);
                    }
                }
                break;
            }

            case 7: // Analog Warmth (level-matched transformer saturation + silky top)
            {
                const float drive = 1.0f + amt * 2.0f;
                const float lpAlpha = 1.0f - std::exp(-2.0f * 3.14159265f * 10500.0f / sr);
                const float comp = 1.0f / std::pow(drive, 0.45f);
                for (int i = 0; i < numSamples; ++i)
                {
                    for (int ch = 0; ch < numCh; ++ch)
                    {
                        float* ptr = (ch == 0) ? ch0 : ch1;
                        const float x = ptr[i];
                        const float sat = std::tanh(x * drive + 0.14f * x * x) * comp;
                        lpState[static_cast<size_t>(ch)] += lpAlpha * (sat - lpState[static_cast<size_t>(ch)]);
                        const float dc = removeDc(ch, lpState[static_cast<size_t>(ch)]);
                        ptr[i] = x * (1.0f - amt * 0.8f) + dc * (amt * 0.8f);
                    }
                }
                break;
            }

            case 8: // Tube Drive (level-matched triode overdrive)
            {
                const float drive = 1.0f + amt * 3.8f;
                const float lpAlpha = 1.0f - std::exp(-2.0f * 3.14159265f * 8200.0f / sr);
                const float comp = 1.0f / std::pow(drive, 0.52f);
                const float bias = 0.14f * amt;
                const float biasOff = std::tanh(bias);
                for (int i = 0; i < numSamples; ++i)
                {
                    for (int ch = 0; ch < numCh; ++ch)
                    {
                        float* ptr = (ch == 0) ? ch0 : ch1;
                        const float x = ptr[i];
                        const float xd = x * drive + bias;
                        const float sat = (std::tanh(xd) - biasOff) * comp;
                        lpState[static_cast<size_t>(ch)] += lpAlpha * (sat - lpState[static_cast<size_t>(ch)]);
                        const float dc = removeDc(ch, lpState[static_cast<size_t>(ch)]);
                        ptr[i] = x * (1.0f - amt * 0.8f) + dc * (amt * 0.8f);
                    }
                }
                break;
            }

            case 9: // Lo-Fi Tape (level-matched bandlimit + wow + tape crush)
            {
                const float hpAlpha = std::exp(-2.0f * 3.14159265f * (180.0f + 160.0f * amt) / sr);
                const float lpAlpha = 1.0f - std::exp(-2.0f * 3.14159265f * (9500.0f - 5200.0f * amt) / sr);
                const float inc = (2.0f * 3.14159265f * 1.6f) / sr;
                const float baseD = 0.006f * sr;
                const float modD  = (0.0018f * amt) * sr;
                const float drive = 1.0f + 2.0f * amt;
                const float comp  = 1.0f / std::pow(drive, 0.45f);
                for (int i = 0; i < numSamples; ++i)
                {
                    const float l = ch0[i];
                    const float r = ch1 ? ch1[i] : l;
                    delayBuf[0][static_cast<size_t>(delayWrite)] = l;
                    delayBuf[1][static_cast<size_t>(delayWrite)] = r;

                    lfoPhase1 = wrapPhase(lfoPhase1 + inc);
                    const float d = baseD + std::sin(lfoPhase1) * modD;
                    const float wL = readInterp(0, d);
                    const float wR = readInterp(1, d);
                    delayWrite = (delayWrite + 1) % delayMax;

                    for (int ch = 0; ch < numCh; ++ch)
                    {
                        float* ptr = (ch == 0) ? ch0 : ch1;
                        const float dry = ptr[i];
                        const float w = (ch == 0) ? wL : wR;
                        const float sat = std::tanh(w * drive) * comp;
                        const size_t c = static_cast<size_t>(ch);
                        hpState[c] = (1.0f - hpAlpha) * sat + hpAlpha * hpState[c];
                        const float hp = sat - hpState[c];
                        lpState[c] += lpAlpha * (hp - lpState[c]);
                        ptr[i] = dry * (1.0f - amt) + lpState[c] * amt;
                    }
                }
                break;
            }

            case 10: // Phone (380 Hz - 3.1 kHz bandpass + level-matched crunch)
            {
                const float hpAlpha = std::exp(-2.0f * 3.14159265f * 420.0f / sr);
                const float lpAlpha = 1.0f - std::exp(-2.0f * 3.14159265f * 2900.0f / sr);
                const float drive = 1.8f + 1.5f * amt;
                const float comp  = 1.0f / std::pow(drive, 0.42f);
                for (int i = 0; i < numSamples; ++i)
                {
                    for (int ch = 0; ch < numCh; ++ch)
                    {
                        float* ptr = (ch == 0) ? ch0 : ch1;
                        const float x = ptr[i];
                        const size_t c = static_cast<size_t>(ch);
                        hpState[c] = (1.0f - hpAlpha) * x + hpAlpha * hpState[c];
                        const float h1 = x - hpState[c];
                        hpState2[c] = (1.0f - hpAlpha) * h1 + hpAlpha * hpState2[c];
                        const float h2 = h1 - hpState2[c];

                        lpState[c] += lpAlpha * (h2 - lpState[c]);
                        const float phone = std::tanh(lpState[c] * drive) * comp;
                        ptr[i] = x * (1.0f - amt) + phone * amt;
                    }
                }
                break;
            }

            default:
                break;
        }
    }

private:
    static inline float wrapPhase(float p) noexcept
    {
        if (p >= 6.2831853f) p -= 6.2831853f;
        return p;
    }

    inline float readInterp(int ch, float delaySamp) const noexcept
    {
        const auto& buf = delayBuf[static_cast<size_t>(ch)];
        float rp = static_cast<float>(delayWrite) - std::clamp(delaySamp, 1.0f, static_cast<float>(delayMax - 3));
        while (rp < 0.0f) rp += static_cast<float>(delayMax);
        const int i0 = static_cast<int>(rp) % delayMax;
        const int i1 = (i0 + 1) % delayMax;
        const float f = rp - std::floor(rp);
        return buf[static_cast<size_t>(i0)] * (1.0f - f) + buf[static_cast<size_t>(i1)] * f;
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
    int delayMax = 4096;
    std::array<std::vector<float>, 2> delayBuf;
    int delayWrite = 0;

    float lfoPhase1 = 0.0f;
    float lfoPhase2 = 1.57f;
    float lfoPhase3 = 3.14f;

    std::array<std::array<float, 4>, 2> apState {};
    std::array<float, 2> lpState {}, hpState {}, hpState2 {}, dcX {}, dcY {};
};

class FxModule
{
public:
    void prepare(double newSampleRate)
    {
        slot1.prepare(newSampleRate);
        slot2.prepare(newSampleRate);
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
            slot1.process(buffer, numSamples, p.fx1Type, p.fx1Amount);
        if (! p.fx2PostSpace && p.fx2Type > 0)
            slot2.process(buffer, numSamples, p.fx2Type, p.fx2Amount);
    }

    void processPostSpace(juce::AudioBuffer<float>& buffer, int numSamples, const FxParams& p)
    {
        if (! p.active)
            return;
        if (p.fx1PostSpace && p.fx1Type > 0)
            slot1.process(buffer, numSamples, p.fx1Type, p.fx1Amount);
        if (p.fx2PostSpace && p.fx2Type > 0)
            slot2.process(buffer, numSamples, p.fx2Type, p.fx2Amount);
    }

private:
    FxSlot slot1;
    FxSlot slot2;
};

} // namespace voxcraft::dsp
