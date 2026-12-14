#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

namespace voxcraft::dsp
{

struct CleanupParams
{
    bool  active        = true;
    float deesserAmount = 25.0f;   // 0..100 %
    float deesserFocus  = 6800.0f; // 4000..10500 Hz
    float gateThreshold = -58.0f;  // -80..-12 dB
    float gateAmount    = 35.0f;   // 0..100 %
    float gateRelease   = 140.0f;  // 25..500 ms
};

class CleanupModule
{
public:
    void prepare(double newSampleRate)
    {
        sampleRate = std::max(8000.0, newSampleRate);
        reset();
    }

    void reset()
    {
        for (auto& s : deessSideBp) s.reset();
        for (auto& s : deessSideLp) s.reset();
        for (auto& s : deessBell)   s.reset();
        for (auto& s : gateHp)      s.reset();

        sibEnv = 0.0f;
        bodyEnv = 0.0f;
        deessGainSmooth = 1.0f;
        gateEnv = 0.0f;
        gateGainSmooth = 1.0f;
        gateHoldCounter = 0;
        gateOpen = false;
        lastFocus = -1.0f;
        deesserGrDbAtomic.store(0.0f, std::memory_order_relaxed);
        gateGrDbAtomic.store(0.0f, std::memory_order_relaxed);
    }

    void process(juce::AudioBuffer<float>& buffer, int numSamples, const CleanupParams& p)
    {
        if (numSamples <= 0)
            return;

        if (! p.active)
        {
            deesserGrDbAtomic.store(0.0f, std::memory_order_relaxed);
            gateGrDbAtomic.store(0.0f, std::memory_order_relaxed);
            return;
        }

        const int numCh = std::min(2, buffer.getNumChannels());

        // Update static sidechain filters when focus changes
        if (std::abs(p.deesserFocus - lastFocus) > 10.0f)
        {
            lastFocus = p.deesserFocus;
            const float focusClamped = std::clamp(p.deesserFocus, 3500.0f, static_cast<float>(sampleRate * 0.42));
            for (int ch = 0; ch < 2; ++ch)
            {
                deessSideBp[ch].setBandPass(sampleRate, focusClamped, 1.5);
                deessSideLp[ch].setLowPass(sampleRate, 2400.0, 0.707);
                gateHp[ch].setHighPass(sampleRate, 110.0, 0.707);
            }
        }

        const float deessNorm = std::clamp(p.deesserAmount / 100.0f, 0.0f, 1.0f);
        const float gateNorm  = std::clamp(p.gateAmount / 100.0f, 0.0f, 1.0f);

        // Time constants
        const float sibAtk = 1.0f - std::exp(-1.0f / (0.0012f * static_cast<float>(sampleRate)));
        const float sibRel = 1.0f - std::exp(-1.0f / (0.035f  * static_cast<float>(sampleRate)));
        const float bodyAtk = 1.0f - std::exp(-1.0f / (0.006f * static_cast<float>(sampleRate)));
        const float bodyRel = 1.0f - std::exp(-1.0f / (0.065f * static_cast<float>(sampleRate)));

        const float gAtk = 1.0f - std::exp(-1.0f / (0.0035f * static_cast<float>(sampleRate)));
        const float gRelSec = std::clamp(p.gateRelease, 20.0f, 600.0f) * 0.001f;
        const float gRel = 1.0f - std::exp(-1.0f / (gRelSec * static_cast<float>(sampleRate)));
        const int   holdSamples = static_cast<int>(0.035f * static_cast<float>(sampleRate));

        const float openThreshLin  = std::pow(10.0f, p.gateThreshold / 20.0f);
        const float closeThreshLin = std::pow(10.0f, (p.gateThreshold - 4.0f) / 20.0f);
        const float maxGateAttenLin = std::pow(10.0f, (-42.0f * gateNorm) / 20.0f);

        float maxDeessReductionDb = 0.0f;
        float maxGateReductionDb  = 0.0f;

        // Coefficient update stride for dynamic de-esser bell (every 16 samples -> smooth + ultra cheap)
        const float focusHz = std::clamp(p.deesserFocus, 3500.0f, static_cast<float>(sampleRate * 0.42));
        float currentBellDb = 0.0f;

        float* ch0 = buffer.getWritePointer(0);
        float* ch1 = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;

        for (int i = 0; i < numSamples; ++i)
        {
            const float xL = ch0[i];
            const float xR = ch1 ? ch1[i] : xL;
            const float mono = 0.5f * (xL + xR);

            // 1. Gate detector (sidechain HPF @ 110Hz so mic stand rumble doesn't open gate)
            const float gSide = std::abs(gateHp[0].process(mono));
            if (gSide > gateEnv)
                gateEnv += (1.0f - std::exp(-1.0f / (0.002f * static_cast<float>(sampleRate)))) * (gSide - gateEnv);
            else
                gateEnv += (1.0f - std::exp(-1.0f / (0.045f * static_cast<float>(sampleRate)))) * (gSide - gateEnv);

            if (gateOpen)
            {
                if (gateEnv < closeThreshLin)
                {
                    if (gateHoldCounter > 0)
                        --gateHoldCounter;
                    else
                        gateOpen = false;
                }
                else
                {
                    gateHoldCounter = holdSamples;
                }
            }
            else
            {
                if (gateEnv >= openThreshLin)
                {
                    gateOpen = true;
                    gateHoldCounter = holdSamples;
                }
            }

            // Soft knee transition above closeThreshLin even before fully closing
            float targetGateGain = 1.0f;
            if (gateNorm > 0.001f)
            {
                if (gateOpen)
                {
                    targetGateGain = 1.0f;
                }
                else
                {
                    const float ratio = std::clamp(gateEnv / std::max(1e-6f, openThreshLin), 0.0f, 1.0f);
                    const float softKnee = std::pow(ratio, 2.2f);
                    targetGateGain = maxGateAttenLin + (1.0f - maxGateAttenLin) * softKnee;
                }
            }

            const float gCoeff = (targetGateGain > gateGainSmooth) ? gAtk : gRel;
            gateGainSmooth += gCoeff * (targetGateGain - gateGainSmooth);

            // Apply gate
            float yL = xL * gateGainSmooth;
            float yR = xR * gateGainSmooth;
            const float gatedMono = 0.5f * (yL + yR);

            if (gateGainSmooth < 0.999f)
            {
                const float gDb = -20.0f * std::log10(std::max(1e-5f, gateGainSmooth));
                if (gDb > maxGateReductionDb)
                    maxGateReductionDb = gDb;
            }

            // 2. Relative De-Esser detector
            const float sibSample  = std::abs(deessSideBp[0].process(gatedMono));
            const float bodySample = std::abs(deessSideLp[0].process(gatedMono));

            sibEnv  += ((sibSample  > sibEnv)  ? sibAtk  : sibRel)  * (sibSample  - sibEnv);
            bodyEnv += ((bodySample > bodyEnv) ? bodyAtk : bodyRel) * (bodySample - bodyEnv);

            float targetDeessGain = 1.0f;
            if (deessNorm > 0.005f && sibEnv > 0.003f) // above ~ -50 dBFS noise floor
            {
                // Ratio threshold gets tighter as deessNorm increases
                const float allowedRatio = 0.55f - 0.37f * deessNorm; // 0.55 down to 0.18
                const float refLevel = std::max(0.004f, bodyEnv * allowedRatio);
                if (sibEnv > refLevel)
                {
                    const float excessRatio = sibEnv / refLevel;
                    const float overDb = 20.0f * std::log10(excessRatio);
                    const float reductionDb = std::min(15.0f * deessNorm, overDb * (0.45f + 0.55f * deessNorm));
                    targetDeessGain = std::pow(10.0f, -reductionDb / 20.0f);
                }
            }

            const float dAtk = 1.0f - std::exp(-1.0f / (0.0015f * static_cast<float>(sampleRate)));
            const float dRel = 1.0f - std::exp(-1.0f / (0.045f  * static_cast<float>(sampleRate)));
            deessGainSmooth += ((targetDeessGain < deessGainSmooth) ? dAtk : dRel) * (targetDeessGain - deessGainSmooth);

            const float reductionDbNow = 20.0f * std::log10(std::max(0.15f, deessGainSmooth)); // negative
            if (-reductionDbNow > maxDeessReductionDb)
                maxDeessReductionDb = -reductionDbNow;

            if ((i & 15) == 0 || std::abs(reductionDbNow - currentBellDb) > 0.4f)
            {
                currentBellDb = reductionDbNow;
                for (int ch = 0; ch < numCh; ++ch)
                    deessBell[ch].setBell(sampleRate, focusHz, 1.35, currentBellDb);
            }

            yL = deessBell[0].process(yL);
            ch0[i] = yL;
            if (ch1)
            {
                yR = deessBell[1].process(yR);
                ch1[i] = yR;
            }
        }

        deesserGrDbAtomic.store(maxDeessReductionDb, std::memory_order_relaxed);
        gateGrDbAtomic.store(maxGateReductionDb, std::memory_order_relaxed);
    }

    float getDeesserGrDb() const noexcept { return deesserGrDbAtomic.load(std::memory_order_relaxed); }
    float getGateGrDb() const noexcept    { return gateGrDbAtomic.load(std::memory_order_relaxed); }

private:
    struct Biquad
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        double z1 = 0.0, z2 = 0.0;

        void reset() noexcept { z1 = z2 = 0.0; }

        inline float process(float x) noexcept
        {
            const double in = static_cast<double>(x);
            const double y  = b0 * in + z1;
            z1 = b1 * in - a1 * y + z2;
            z2 = b2 * in - a2 * y;
            return static_cast<float>(y);
        }

        void setLowPass(double sr, double freq, double q) noexcept
        {
            const double w0 = 2.0 * 3.14159265358979323846 * std::clamp(freq, 20.0, sr * 0.45) / sr;
            const double cs = std::cos(w0);
            const double sn = std::sin(w0);
            const double alpha = sn / (2.0 * q);
            const double a0 = 1.0 + alpha;
            b0 = ((1.0 - cs) * 0.5) / a0;
            b1 = (1.0 - cs) / a0;
            b2 = ((1.0 - cs) * 0.5) / a0;
            a1 = (-2.0 * cs) / a0;
            a2 = (1.0 - alpha) / a0;
        }

        void setHighPass(double sr, double freq, double q) noexcept
        {
            const double w0 = 2.0 * 3.14159265358979323846 * std::clamp(freq, 20.0, sr * 0.45) / sr;
            const double cs = std::cos(w0);
            const double sn = std::sin(w0);
            const double alpha = sn / (2.0 * q);
            const double a0 = 1.0 + alpha;
            b0 = ((1.0 + cs) * 0.5) / a0;
            b1 = -(1.0 + cs) / a0;
            b2 = ((1.0 + cs) * 0.5) / a0;
            a1 = (-2.0 * cs) / a0;
            a2 = (1.0 - alpha) / a0;
        }

        void setBandPass(double sr, double freq, double q) noexcept
        {
            const double w0 = 2.0 * 3.14159265358979323846 * std::clamp(freq, 20.0, sr * 0.45) / sr;
            const double cs = std::cos(w0);
            const double sn = std::sin(w0);
            const double alpha = sn / (2.0 * q);
            const double a0 = 1.0 + alpha;
            b0 = alpha / a0;
            b1 = 0.0;
            b2 = -alpha / a0;
            a1 = (-2.0 * cs) / a0;
            a2 = (1.0 - alpha) / a0;
        }

        void setBell(double sr, double freq, double q, double gainDb) noexcept
        {
            if (std::abs(gainDb) < 0.02)
            {
                b0 = 1.0; b1 = b2 = a1 = a2 = 0.0;
                return;
            }
            const double A = std::pow(10.0, gainDb / 40.0);
            const double w0 = 2.0 * 3.14159265358979323846 * std::clamp(freq, 20.0, sr * 0.45) / sr;
            const double cs = std::cos(w0);
            const double sn = std::sin(w0);
            const double alpha = sn / (2.0 * q);
            const double a0 = 1.0 + alpha / A;
            b0 = (1.0 + alpha * A) / a0;
            b1 = (-2.0 * cs) / a0;
            b2 = (1.0 - alpha * A) / a0;
            a1 = (-2.0 * cs) / a0;
            a2 = (1.0 - alpha / A) / a0;
        }
    };

    double sampleRate = 48000.0;
    float lastFocus = -1.0f;

    std::array<Biquad, 2> deessSideBp;
    std::array<Biquad, 2> deessSideLp;
    std::array<Biquad, 2> deessBell;
    std::array<Biquad, 2> gateHp;

    float sibEnv = 0.0f;
    float bodyEnv = 0.0f;
    float deessGainSmooth = 1.0f;

    float gateEnv = 0.0f;
    float gateGainSmooth = 1.0f;
    int   gateHoldCounter = 0;
    bool  gateOpen = false;

    std::atomic<float> deesserGrDbAtomic { 0.0f };
    std::atomic<float> gateGrDbAtomic { 0.0f };
};

} // namespace voxcraft::dsp
