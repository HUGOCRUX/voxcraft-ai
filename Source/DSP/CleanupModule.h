#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace voxcraft::dsp
{

struct CleanupParams
{
    bool  active          = true;
    bool  studioLookahead = true;    // 2 ms Gate Lookahead in Studio HQ mode, 0 ms in Live
    float deesserAmount   = 25.0f;   // 0..100 %
    float deesserFocus    = 6800.0f; // 4000..10500 Hz
    float gateThreshold   = -58.0f;  // -80..-12 dB
    float gateAmount      = 35.0f;   // 0..100 %
    float gateRelease     = 140.0f;  // 25..500 ms
};

struct CleanupWavePoint
{
    float body = 0.0f;
    float sibCut = 0.0f;
    bool  gateOpen = false;
};

class CleanupModule
{
public:
    static constexpr int kWaveHistorySize = 128;

    void prepare(double newSampleRate)
    {
        sampleRate = std::max(8000.0, newSampleRate);
        lookaheadSamples = std::clamp(static_cast<int>(std::round(sampleRate * 0.002)), 16, 256);
        lookBufLen = std::max(512, lookaheadSamples + 32);
        lookBuf[0].assign(static_cast<size_t>(lookBufLen), 0.0f);
        lookBuf[1].assign(static_cast<size_t>(lookBufLen), 0.0f);
        reset();
    }

    void reset()
    {
        for (auto& s : deessSideBp) s.reset();
        for (auto& s : deessSideLp) s.reset();
        for (auto& s : svfBell)     s.reset();
        for (auto& s : gateHp)      s.reset();

        std::fill(lookBuf[0].begin(), lookBuf[0].end(), 0.0f);
        std::fill(lookBuf[1].begin(), lookBuf[1].end(), 0.0f);
        lookWritePos = 0;

        sibEnv = 0.0f;
        bodyEnv = 0.0f;
        deessGainSmooth = 1.0f;
        gateEnv = 0.0f;
        gateGainSmooth = 1.0f;
        gateHoldCounter = 0;
        gateOpen = false;
        inEssEvent = false;
        lastFocus = -1.0f;
        waveAccumSamples = 0;
        waveMaxBody = 0.0f;
        waveMaxSib = 0.0f;
        for (auto& wp : waveHistory) wp = {};
        waveWriteIdx.store(0, std::memory_order_relaxed);
        deesserGrDbAtomic.store(0.0f, std::memory_order_relaxed);
        gateGrDbAtomic.store(0.0f, std::memory_order_relaxed);
        gateOpenAtomic.store(false, std::memory_order_relaxed);
    }

    int getLatencySamples(bool active, bool studioLookahead) const noexcept
    {
        return (active && studioLookahead) ? lookaheadSamples : 0;
    }

    void process(juce::AudioBuffer<float>& buffer, int numSamples, const CleanupParams& p)
    {
        if (numSamples <= 0)
            return;

        if (! p.active)
        {
            deesserGrDbAtomic.store(0.0f, std::memory_order_relaxed);
            gateGrDbAtomic.store(0.0f, std::memory_order_relaxed);
            gateOpenAtomic.store(true, std::memory_order_relaxed);
            inEssEvent = false;
            return;
        }

        const int numCh = std::min(2, buffer.getNumChannels());

        if (std::abs(p.deesserFocus - lastFocus) > 10.0f)
        {
            lastFocus = p.deesserFocus;
            const float focusClamped = std::clamp(p.deesserFocus, 3500.0f, static_cast<float>(sampleRate * 0.42));
            for (int ch = 0; ch < 2; ++ch)
            {
                deessSideBp[ch].setBandPass(sampleRate, focusClamped, 2.1);
                deessSideLp[ch].setLowPass(sampleRate, 2400.0, 0.707);
                gateHp[ch].setHighPass(sampleRate, 110.0, 0.707);
            }
        }

        const float sr        = static_cast<float>(sampleRate);
        const float deessNorm = std::clamp(p.deesserAmount / 100.0f, 0.0f, 1.0f);
        const float gateNorm  = std::clamp(p.gateAmount / 100.0f, 0.0f, 1.0f);

        const float sibAtk  = 1.0f - std::exp(-1.0f / (0.0012f * sr));
        const float sibRel  = 1.0f - std::exp(-1.0f / (0.035f  * sr));
        const float bodyAtk = 1.0f - std::exp(-1.0f / (0.006f  * sr));
        const float bodyRel = 1.0f - std::exp(-1.0f / (0.065f  * sr));

        const float gateDetAtk = 1.0f - std::exp(-1.0f / (0.0012f * sr));
        const float gateDetRel = 1.0f - std::exp(-1.0f / (0.048f * sr));
        const float dAtk       = 1.0f - std::exp(-1.0f / (0.0014f * sr));
        const float dRel       = 1.0f - std::exp(-1.0f / (0.042f  * sr));

        const float gAtk    = 1.0f - std::exp(-1.0f / (0.0022f * sr));
        const float gRelSec = std::clamp(p.gateRelease, 20.0f, 600.0f) * 0.001f;
        const float gRel    = 1.0f - std::exp(-1.0f / (gRelSec * sr));
        const int   holdSamples = static_cast<int>(0.040f * sr);

        const float openThreshLin   = std::pow(10.0f, p.gateThreshold / 20.0f);
        const float closeThreshLin  = std::pow(10.0f, (p.gateThreshold - 4.5f) / 20.0f);
        const float maxGateAttenLin = std::pow(10.0f, (-42.0f * gateNorm) / 20.0f);

        float maxDeessReductionDb = 0.0f;
        float maxGateReductionDb  = 0.0f;

        const double focusHz = static_cast<double>(std::clamp(p.deesserFocus, 3500.0f, static_cast<float>(sampleRate * 0.42)));
        const double svfG    = std::tan(3.14159265358979323846 * focusHz / sampleRate);
        const double svfQ    = 1.85;

        float* ch0 = buffer.getWritePointer(0);
        float* ch1 = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;
        const int delaySamp = (p.studioLookahead && lookBufLen > 0) ? lookaheadSamples : 0;

        for (int i = 0; i < numSamples; ++i)
        {
            const float inL = ch0[i];
            const float inR = ch1 ? ch1[i] : inL;
            const float mono = 0.5f * (inL + inR);

            // 1. Lookahead Gate (detects on undelayed input, delays audio by 2 ms in Studio HQ to protect plosives/attacks)
            float xL = inL;
            float xR = inR;
            if (lookBufLen > 0)
            {
                lookBuf[0][static_cast<size_t>(lookWritePos)] = inL;
                lookBuf[1][static_cast<size_t>(lookWritePos)] = inR;
                if (delaySamp > 0)
                {
                    const int rPos = (lookWritePos - delaySamp + lookBufLen) % lookBufLen;
                    xL = lookBuf[0][static_cast<size_t>(rPos)];
                    xR = lookBuf[1][static_cast<size_t>(rPos)];
                }
                lookWritePos = (lookWritePos + 1) % lookBufLen;
            }

            const float gSide = std::abs(gateHp[0].process(mono));
            gateEnv += ((gSide > gateEnv) ? gateDetAtk : gateDetRel) * (gSide - gateEnv);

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

            float targetGateGain = 1.0f;
            if (gateNorm > 0.001f && ! gateOpen)
            {
                const float ratio = std::clamp(gateEnv / std::max(1e-6f, openThreshLin), 0.0f, 1.0f);
                const float softKnee = std::pow(ratio, 2.4f);
                targetGateGain = maxGateAttenLin + (1.0f - maxGateAttenLin) * softKnee;
            }

            const float gCoeff = (targetGateGain > gateGainSmooth) ? gAtk : gRel;
            gateGainSmooth += gCoeff * (targetGateGain - gateGainSmooth);

            float yL = xL * gateGainSmooth;
            float yR = xR * gateGainSmooth;
            const float gatedMono = 0.5f * (yL + yR);

            if (gateGainSmooth < 0.999f)
            {
                const float gDb = -20.0f * std::log10(std::max(1e-5f, gateGainSmooth));
                if (gDb > maxGateReductionDb)
                    maxGateReductionDb = gDb;
            }

            // 2. Cytomic ZDF/SVF Relative Surgical De-Esser (sample-accurate modulation with zero biquad zipper!)
            const float sibSample  = std::abs(deessSideBp[0].process(gatedMono));
            const float bodySample = std::abs(deessSideLp[0].process(gatedMono));

            sibEnv  += ((sibSample  > sibEnv)  ? sibAtk  : sibRel)  * (sibSample  - sibEnv);
            bodyEnv += ((bodySample > bodyEnv) ? bodyAtk : bodyRel) * (bodySample - bodyEnv);

            float targetDeessGain = 1.0f;
            if (deessNorm > 0.005f && sibEnv > 0.0032f)
            {
                const float allowedRatio = 0.52f - 0.34f * deessNorm;
                const float refLevel = std::max(0.0045f, bodyEnv * allowedRatio);
                if (sibEnv > refLevel)
                {
                    const float excessRatio = sibEnv / refLevel;
                    const float overDb = 20.0f * std::log10(excessRatio);
                    const float softExcess = std::max(0.0f, overDb - 0.5f);
                    const float reductionDb = std::min(15.0f * deessNorm, softExcess * (0.48f + 0.52f * deessNorm));
                    targetDeessGain = std::pow(10.0f, -reductionDb / 20.0f);
                }
            }

            deessGainSmooth += ((targetDeessGain < deessGainSmooth) ? dAtk : dRel) * (targetDeessGain - deessGainSmooth);

            const float reductionDbNow = 20.0f * std::log10(std::max(0.15f, deessGainSmooth));
            if (-reductionDbNow > maxDeessReductionDb)
                maxDeessReductionDb = -reductionDbNow;

            if (! inEssEvent && -reductionDbNow > 1.8f)
            {
                inEssEvent = true;
                essesCaughtAtomic.fetch_add(1u, std::memory_order_relaxed);
            }
            else if (inEssEvent && -reductionDbNow < 0.55f)
            {
                inEssEvent = false;
            }

            // Continuous Cytomic SVF bell per sample (A = 10^(gainDb/40))
            const double A = (reductionDbNow < -0.02f) ? std::pow(10.0, static_cast<double>(reductionDbNow) / 40.0) : 1.0;
            yL = svfBell[0].processBell(yL, svfG, svfQ, A);
            ch0[i] = yL;
            if (ch1)
            {
                yR = svfBell[1].processBell(yR, svfG, svfQ, A);
                ch1[i] = yR;
            }

            const float bodySampleAbs = std::abs(yL);
            const float sibFrac = std::clamp(-reductionDbNow / 14.0f, 0.0f, 1.0f);
            waveMaxBody = std::max(waveMaxBody, bodySampleAbs);
            waveMaxSib  = std::max(waveMaxSib, sibFrac * bodySampleAbs);
            if (++waveAccumSamples >= waveHopSamples)
            {
                const uint32_t wIdx = waveWriteIdx.load(std::memory_order_relaxed);
                waveHistory[wIdx & (kWaveHistorySize - 1)] = { waveMaxBody, waveMaxSib, gateOpen };
                waveWriteIdx.store(wIdx + 1u, std::memory_order_release);
                waveAccumSamples = 0;
                waveMaxBody = 0.0f;
                waveMaxSib = 0.0f;
            }
        }

        deesserGrDbAtomic.store(maxDeessReductionDb, std::memory_order_relaxed);
        gateGrDbAtomic.store(maxGateReductionDb, std::memory_order_relaxed);
        gateOpenAtomic.store(gateOpen, std::memory_order_relaxed);
    }

    float    getDeesserGrDb() const noexcept { return deesserGrDbAtomic.load(std::memory_order_relaxed); }
    float    getGateGrDb() const noexcept    { return gateGrDbAtomic.load(std::memory_order_relaxed); }
    bool     isGateOpen() const noexcept     { return gateOpenAtomic.load(std::memory_order_relaxed); }
    uint32_t getEssesCaught() const noexcept { return essesCaughtAtomic.load(std::memory_order_relaxed); }
    void     resetEssesCaught() noexcept     { essesCaughtAtomic.store(0u, std::memory_order_relaxed); }

    void readWaveHistory(CleanupWavePoint* dest, int count) const noexcept
    {
        const int n = std::min(count, kWaveHistorySize);
        const uint32_t endIdx = waveWriteIdx.load(std::memory_order_acquire);
        const uint32_t start  = endIdx - static_cast<uint32_t>(n);
        for (int k = 0; k < n; ++k)
            dest[k] = waveHistory[(start + static_cast<uint32_t>(k)) & (kWaveHistorySize - 1)];
    }

private:
    struct CytomicSvf
    {
        double ic1eq = 0.0;
        double ic2eq = 0.0;

        void reset() noexcept { ic1eq = ic2eq = 0.0; }

        inline float processBell(float x, double g, double q, double A) noexcept
        {
            const double k = 1.0 / (q * std::max(0.1, A));
            const double a1 = 1.0 / (1.0 + g * (g + k));
            const double a2 = g * a1;
            const double a3 = g * a2;

            const double v3 = static_cast<double>(x) - ic2eq;
            const double v1 = a1 * ic1eq + a2 * v3;
            const double v2 = ic2eq + a2 * ic1eq + a3 * v3;
            ic1eq = 2.0 * v1 - ic1eq;
            ic2eq = 2.0 * v2 - ic2eq;

            const double m1 = k * (A * A - 1.0);
            return static_cast<float>(static_cast<double>(x) + m1 * v1);
        }
    };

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
    };

    double sampleRate = 48000.0;
    float lastFocus = -1.0f;

    int lookaheadSamples = 96;
    int lookBufLen = 512;
    std::array<std::vector<float>, 2> lookBuf;
    int lookWritePos = 0;

    std::array<Biquad, 2> deessSideBp;
    std::array<Biquad, 2> deessSideLp;
    std::array<Biquad, 2> gateHp;
    std::array<CytomicSvf, 2> svfBell;

    float sibEnv = 0.0f;
    float bodyEnv = 0.0f;
    float deessGainSmooth = 1.0f;

    float gateEnv = 0.0f;
    float gateGainSmooth = 1.0f;
    int   gateHoldCounter = 0;
    bool  gateOpen = false;
    bool  inEssEvent = false;

    static constexpr int waveHopSamples = 256;
    int waveAccumSamples = 0;
    float waveMaxBody = 0.0f;
    float waveMaxSib  = 0.0f;
    std::array<CleanupWavePoint, kWaveHistorySize> waveHistory {};
    std::atomic<uint32_t> waveWriteIdx { 0 };

    std::atomic<float>    deesserGrDbAtomic { 0.0f };
    std::atomic<float>    gateGrDbAtomic    { 0.0f };
    std::atomic<bool>     gateOpenAtomic    { false };
    std::atomic<uint32_t> essesCaughtAtomic { 0 };
};

} // namespace voxcraft::dsp
