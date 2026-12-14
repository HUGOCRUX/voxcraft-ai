#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace voxcraft::dsp
{

struct SpaceParams
{
    bool  active        = true;
    int   reverbType    = 1;      // 0..13
    float reverbMix     = 18.0f;  // 0..100 %
    float reverbTime    = 1.6f;   // 0.3..8.0 s
    float reverbTone    = 0.0f;   // -100..+100 %
    bool  delayOn       = false;
    int   delaySyncDiv  = 3;      // 0..11
    float delayMix      = 14.0f;  // 0..100 %
    float delayFeedback = 28.0f;  // 0..85 %
    float delayTone     = -15.0f; // -100..+100 %
    float spaceDuck     = 35.0f;  // 0..100 %
    double hostBpm      = 120.0;
};

class SpaceModule
{
public:
    static constexpr int kNumFdnLines = 8;

    void prepare(double newSampleRate)
    {
        sampleRate = std::max(8000.0, newSampleRate);

        // Pre-delay up to 160 ms
        preDelayMax = static_cast<int>(sampleRate * 0.16) + 16;
        preDelayBuf[0].assign(static_cast<size_t>(preDelayMax), 0.0f);
        preDelayBuf[1].assign(static_cast<size_t>(preDelayMax), 0.0f);

        // 4 input allpass diffusers per channel (prime ms)
        static constexpr std::array<float, 4> apMsL { 4.7f, 8.3f, 13.1f, 19.7f };
        static constexpr std::array<float, 4> apMsR { 5.3f, 9.1f, 14.3f, 21.1f };
        for (int s = 0; s < 4; ++s)
        {
            const int lenL = std::max(16, static_cast<int>(sampleRate * apMsL[static_cast<size_t>(s)] * 0.001f));
            const int lenR = std::max(16, static_cast<int>(sampleRate * apMsR[static_cast<size_t>(s)] * 0.001f));
            allpassBuf[0][static_cast<size_t>(s)].assign(static_cast<size_t>(lenL), 0.0f);
            allpassBuf[1][static_cast<size_t>(s)].assign(static_cast<size_t>(lenR), 0.0f);
        }

        // 8 FDN delay lines (prime lengths scaled by sizeScale up to 1.65x)
        static constexpr std::array<float, kNumFdnLines> baseFdnMs {
            29.7f, 34.3f, 41.9f, 48.7f, 56.3f, 65.9f, 74.1f, 85.3f
        };
        for (int i = 0; i < kNumFdnLines; ++i)
        {
            const int maxLen = std::max(64, static_cast<int>(sampleRate * baseFdnMs[static_cast<size_t>(i)] * 0.001f * 1.8f) + 64);
            fdnBuf[static_cast<size_t>(i)].assign(static_cast<size_t>(maxLen), 0.0f);
        }

        // Stereo Delay line up to 3.0 seconds
        delayMaxSamples = std::max(1024, static_cast<int>(sampleRate * 3.0));
        delayBuf[0].assign(static_cast<size_t>(delayMaxSamples), 0.0f);
        delayBuf[1].assign(static_cast<size_t>(delayMaxSamples), 0.0f);

        // Shimmer pitch grain buffer (~80 ms)
        shimmerLen = std::max(256, static_cast<int>(sampleRate * 0.080));
        shimmerBuf.assign(static_cast<size_t>(shimmerLen), 0.0f);

        reset();
    }

    void reset()
    {
        for (auto& b : preDelayBuf) std::fill(b.begin(), b.end(), 0.0f);
        preDelayWrite = 0;

        for (int ch = 0; ch < 2; ++ch)
        {
            for (int s = 0; s < 4; ++s)
            {
                std::fill(allpassBuf[ch][static_cast<size_t>(s)].begin(),
                          allpassBuf[ch][static_cast<size_t>(s)].end(), 0.0f);
                allpassIdx[ch][static_cast<size_t>(s)] = 0;
            }
        }

        for (int i = 0; i < kNumFdnLines; ++i)
        {
            std::fill(fdnBuf[static_cast<size_t>(i)].begin(), fdnBuf[static_cast<size_t>(i)].end(), 0.0f);
            fdnWrite[static_cast<size_t>(i)] = 0;
            fdnLpState[static_cast<size_t>(i)] = 0.0f;
            fdnHpState[static_cast<size_t>(i)] = 0.0f;
            lfoPhase[static_cast<size_t>(i)] = static_cast<float>(i) * (6.2831853f / kNumFdnLines);
        }

        for (auto& b : delayBuf) std::fill(b.begin(), b.end(), 0.0f);
        delayWrite = 0;
        delayTimeSmoothed = -1.0f;
        delayLpState = { 0.0f, 0.0f };
        delayHpState = { 0.0f, 0.0f };
        revInHpState1 = { 0.0f, 0.0f };
        revInHpState2 = { 0.0f, 0.0f };
        revInLpState  = { 0.0f, 0.0f };
        revTiltLp = { 0.0f, 0.0f };
        revTiltHp = { 0.0f, 0.0f };

        std::fill(shimmerBuf.begin(), shimmerBuf.end(), 0.0f);
        shimmerWrite = 0;
        shimmerReadA = 0.0f;
        shimmerReadB = static_cast<float>(shimmerLen) * 0.5f;

        duckEnv = 0.0f;
        duckGainSmooth = 1.0f;
        revLevelSmooth = 0.0f;
        delLevelSmooth = 0.0f;
        duckGrDbAtomic.store(0.0f, std::memory_order_relaxed);
        reverbLevelAtomic.store(0.0f, std::memory_order_relaxed);
        delayLevelAtomic.store(0.0f, std::memory_order_relaxed);
    }

    void process(juce::AudioBuffer<float>& buffer, int numSamples, const SpaceParams& p)
    {
        if (numSamples <= 0)
            return;

        if (! p.active)
        {
            duckGrDbAtomic.store(0.0f, std::memory_order_relaxed);
            reverbLevelAtomic.store(0.0f, std::memory_order_relaxed);
            delayLevelAtomic.store(0.0f, std::memory_order_relaxed);
            return;
        }

        const int numCh = std::min(2, buffer.getNumChannels());
        const float sr = static_cast<float>(sampleRate);

        // 14 Reverb Algorithm Profiles:
        // Large Room, Short Plate, Dark Hall, Digital, Room, Plate, Sparkle,
        // Bright Hall, Chamber, Clear Hall, Infinite, Vintage, Ambiance, Arena
        struct RevProfile
        {
            float preDelayMs;
            float sizeScale;
            float diffusion;
            float dampHz;
            float hpHz;
            float modDepthSamples;
            float modRateHz;
            float timeMul;
            float shimmer;
        };
        static constexpr std::array<RevProfile, 14> revProfiles {{
            { 22.0f, 1.15f, 0.62f,  6200.0f, 140.0f,  5.0f, 0.55f, 1.05f, 0.00f }, // 0 Large Room
            { 10.0f, 0.72f, 0.78f,  8500.0f, 180.0f,  4.0f, 0.75f, 0.78f, 0.00f }, // 1 Short Plate
            { 32.0f, 1.32f, 0.70f,  3100.0f, 120.0f,  7.5f, 0.45f, 1.25f, 0.00f }, // 2 Dark Hall
            { 16.0f, 0.95f, 0.74f, 11000.0f, 150.0f,  3.5f, 0.65f, 1.00f, 0.00f }, // 3 Digital
            { 12.0f, 0.78f, 0.58f,  6800.0f, 150.0f,  3.0f, 0.50f, 0.80f, 0.00f }, // 4 Room
            { 14.0f, 0.90f, 0.80f,  9200.0f, 180.0f,  6.0f, 0.85f, 1.00f, 0.00f }, // 5 Plate
            { 26.0f, 1.20f, 0.76f, 10500.0f, 170.0f,  8.5f, 0.90f, 1.25f, 0.28f }, // 6 Sparkle
            { 28.0f, 1.28f, 0.72f, 11800.0f, 160.0f,  6.5f, 0.60f, 1.15f, 0.00f }, // 7 Bright Hall
            { 18.0f, 0.88f, 0.68f,  5400.0f, 160.0f,  4.5f, 0.55f, 0.92f, 0.00f }, // 8 Chamber
            { 24.0f, 1.18f, 0.74f,  9800.0f, 190.0f,  5.0f, 0.50f, 1.10f, 0.00f }, // 9 Clear Hall
            { 35.0f, 1.50f, 0.82f,  7500.0f, 140.0f, 10.0f, 0.70f, 2.60f, 0.12f }, // 10 Infinite
            { 20.0f, 0.96f, 0.65f,  4200.0f, 200.0f,  9.0f, 0.95f, 0.95f, 0.00f }, // 11 Vintage
            {  6.0f, 0.55f, 0.52f,  7800.0f, 180.0f,  2.5f, 0.40f, 0.55f, 0.00f }, // 12 Ambiance
            { 42.0f, 1.55f, 0.75f,  6600.0f, 120.0f,  8.0f, 0.50f, 1.45f, 0.00f }  // 13 Arena
        }};

        const auto& rp = revProfiles[static_cast<size_t>(std::clamp(p.reverbType, 0, 13))];

        const float revMixNorm  = std::clamp(p.reverbMix / 100.0f, 0.0f, 1.0f);
        const float revToneNorm = std::clamp(p.reverbTone / 100.0f, -1.0f, 1.0f);
        const float rt60 = std::clamp(p.reverbTime * rp.timeMul, 0.22f, (p.reverbType == 10) ? 24.0f : 12.0f);

        const int preDelaySamp = std::clamp(static_cast<int>(rp.preDelayMs * 0.001f * sr), 1, preDelayMax - 2);

        // Compute FDN line lengths and per-line feedback gains
        static constexpr std::array<float, kNumFdnLines> baseFdnMs {
            29.7f, 34.3f, 41.9f, 48.7f, 56.3f, 65.9f, 74.1f, 85.3f
        };
        std::array<float, kNumFdnLines> lineDelays {};
        std::array<float, kNumFdnLines> lineGains {};
        for (int i = 0; i < kNumFdnLines; ++i)
        {
            const float dSamp = std::clamp(baseFdnMs[static_cast<size_t>(i)] * 0.001f * rp.sizeScale * sr,
                                           32.0f, static_cast<float>(fdnBuf[static_cast<size_t>(i)].size() - 16));
            lineDelays[static_cast<size_t>(i)] = dSamp;
            const float dSec = dSamp / sr;
            const float g = std::pow(10.0f, -3.0f * dSec / rt60);
            lineGains[static_cast<size_t>(i)] = std::clamp(g, 0.05f, (p.reverbType == 10) ? 0.9975f : 0.995f);
        }

        // Damping & tone filter coeffs
        const float dampHzAdj = std::clamp(rp.dampHz * std::pow(2.0f, revToneNorm * 0.85f), 1100.0f, sr * 0.42f);
        const float fdnLpAlpha = 1.0f - std::exp(-2.0f * 3.1415926535f * dampHzAdj / sr);
        const float fdnHpAlpha = std::exp(-2.0f * 3.1415926535f * rp.hpHz / sr);
        const float lfoInc = (2.0f * 3.1415926535f * rp.modRateHz) / sr;

        // Output Reverb Tone tilt filter
        const float revOutLpAlpha = 1.0f - std::exp(-2.0f * 3.1415926535f * 3200.0f / sr);
        const float revOutHpAlpha = std::exp(-2.0f * 3.1415926535f * 380.0f / sr);

        // Abbey Road Pre-Reverb Vocal EQ shaping (keeps mud & sibilance out of reverb tail)
        const float abbeyHpHz      = std::clamp(330.0f - revToneNorm * 55.0f, 250.0f, 420.0f);
        const float abbeyLpHz      = std::clamp(6800.0f + revToneNorm * 1600.0f, 4800.0f, std::min(9200.0f, sr * 0.42f));
        const float abbeyHpAlpha   = std::exp(-2.0f * 3.1415926535f * abbeyHpHz / sr);
        const float abbeyLpAlpha   = 1.0f - std::exp(-2.0f * 3.1415926535f * abbeyLpHz / sr);

        // Musical logarithmic reverb mix scaling + clean dry blend
        const float revMixCurve    = std::pow(revMixNorm, 1.28f) * 1.05f;

        // Delay parameters
        const double bpm = std::clamp(p.hostBpm, 40.0, 240.0);
        const double quarterSec = 60.0 / bpm;
        static constexpr std::array<double, 12> divBeats {
            4.0, 2.0, 3.0, 1.0, 1.5, 2.0 / 3.0, 0.5, 0.75, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.0
        };
        double targetDelaySec = (p.delaySyncDiv == 11) ? 0.095 : quarterSec * divBeats[static_cast<size_t>(std::clamp(p.delaySyncDiv, 0, 11))];
        const float targetDelaySamp = std::clamp(static_cast<float>(targetDelaySec * sampleRate),
                                                 16.0f, static_cast<float>(delayMaxSamples - 4));
        if (delayTimeSmoothed < 0.0f)
            delayTimeSmoothed = targetDelaySamp;
        const float delSmoothAlpha = 1.0f - std::exp(-1.0f / (0.045f * sr));

        const float delMixNorm  = p.delayOn ? std::clamp(p.delayMix / 100.0f, 0.0f, 1.0f) : 0.0f;
        const float delFb       = p.delayOn ? std::clamp(p.delayFeedback / 100.0f, 0.0f, 0.85f) : 0.0f;
        const float delToneNorm = std::clamp(p.delayTone / 100.0f, -1.0f, 1.0f);
        const float delLpHz     = std::clamp(3600.0f * std::pow(2.5f, delToneNorm), 750.0f, sr * 0.42f);
        const float delHpHz     = std::clamp(220.0f * std::pow(2.2f, delToneNorm), 80.0f, 1200.0f);
        const float delLpAlpha  = 1.0f - std::exp(-2.0f * 3.1415926535f * delLpHz / sr);
        const float delHpAlpha  = std::exp(-2.0f * 3.1415926535f * delHpHz / sr);

        // Ducking coefficients
        const float duckNorm = std::clamp(p.spaceDuck / 100.0f, 0.0f, 1.0f);
        const float envAtk   = 1.0f - std::exp(-1.0f / (0.008f * sr));
        const float envRel   = 1.0f - std::exp(-1.0f / (0.180f * sr));
        const float duckAtk  = 1.0f - std::exp(-1.0f / (0.014f * sr));
        const float duckRel  = 1.0f - std::exp(-1.0f / (0.240f * sr));

        float maxDuckDb = 0.0f;
        float* ch0 = buffer.getWritePointer(0);
        float* ch1 = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;

        for (int i = 0; i < numSamples; ++i)
        {
            const float dryL = ch0[i];
            const float dryR = ch1 ? ch1[i] : dryL;
            const float dryMono = 0.5f * (dryL + dryR);

            // Track vocal envelope for Space Ducking
            const float dryAbs = std::abs(dryMono);
            duckEnv += ((dryAbs > duckEnv) ? envAtk : envRel) * (dryAbs - duckEnv);

            float targetDuckGain = 1.0f;
            if (duckNorm > 0.01f && duckEnv > 0.012f)
            {
                const float excess = std::clamp((duckEnv - 0.012f) * 9.0f, 0.0f, 1.0f);
                const float maxAtten = 1.0f - 0.87f * duckNorm;
                targetDuckGain = 1.0f - (1.0f - maxAtten) * excess;
            }
            duckGainSmooth += ((targetDuckGain < duckGainSmooth) ? duckAtk : duckRel) * (targetDuckGain - duckGainSmooth);
            if (duckGainSmooth < 0.999f)
            {
                const float db = -20.0f * std::log10(std::max(0.05f, duckGainSmooth));
                if (db > maxDuckDb) maxDuckDb = db;
            }

            // -------- REVERB (Abbey Road Pre-EQ + 8-channel Hadamard FDN) --------
            float revOutL = 0.0f, revOutR = 0.0f;
            if (revMixNorm > 0.002f)
            {
                // Abbey Road style pre-reverb conditioning (2-pole HPF ~280-380Hz + 1-pole LPF ~6-8kHz)
                revInHpState1[0] = (1.0f - abbeyHpAlpha) * dryL + abbeyHpAlpha * revInHpState1[0];
                const float h1L = dryL - revInHpState1[0];
                revInHpState2[0] = (1.0f - abbeyHpAlpha) * h1L + abbeyHpAlpha * revInHpState2[0];
                const float h2L = h1L - revInHpState2[0];
                revInLpState[0] += abbeyLpAlpha * (h2L - revInLpState[0]);

                revInHpState1[1] = (1.0f - abbeyHpAlpha) * dryR + abbeyHpAlpha * revInHpState1[1];
                const float h1R = dryR - revInHpState1[1];
                revInHpState2[1] = (1.0f - abbeyHpAlpha) * h1R + abbeyHpAlpha * revInHpState2[1];
                const float h2R = h1R - revInHpState2[1];
                revInLpState[1] += abbeyLpAlpha * (h2R - revInLpState[1]);

                // Pre-delay
                preDelayBuf[0][static_cast<size_t>(preDelayWrite)] = revInLpState[0];
                preDelayBuf[1][static_cast<size_t>(preDelayWrite)] = revInLpState[1];
                const int pdRead = (preDelayWrite - preDelaySamp + preDelayMax) % preDelayMax;
                float xL = preDelayBuf[0][static_cast<size_t>(pdRead)];
                float xR = preDelayBuf[1][static_cast<size_t>(pdRead)];
                preDelayWrite = (preDelayWrite + 1) % preDelayMax;

                // 4 Input Allpass Diffusers
                const float diffG = rp.diffusion * 0.72f;
                for (int s = 0; s < 4; ++s)
                {
                    xL = processAllpass(allpassBuf[0][static_cast<size_t>(s)], allpassIdx[0][static_cast<size_t>(s)], xL, diffG);
                    xR = processAllpass(allpassBuf[1][static_cast<size_t>(s)], allpassIdx[1][static_cast<size_t>(s)], xR, diffG);
                }

                // Read 8 modulated FDN lines
                std::array<float, kNumFdnLines> lineRead {};
                for (int l = 0; l < kNumFdnLines; ++l)
                {
                    lfoPhase[static_cast<size_t>(l)] += lfoInc;
                    if (lfoPhase[static_cast<size_t>(l)] > 6.2831853f)
                        lfoPhase[static_cast<size_t>(l)] -= 6.2831853f;

                    const float mod = std::sin(lfoPhase[static_cast<size_t>(l)]) * rp.modDepthSamples;
                    const float delayPos = lineDelays[static_cast<size_t>(l)] + mod;
                    const auto& buf = fdnBuf[static_cast<size_t>(l)];
                    const int len = static_cast<int>(buf.size());

                    float rpPos = static_cast<float>(fdnWrite[static_cast<size_t>(l)]) - delayPos;
                    while (rpPos < 0.0f) rpPos += static_cast<float>(len);
                    const int idx0 = static_cast<int>(rpPos) % len;
                    const int idx1 = (idx0 + 1) % len;
                    const float frac = rpPos - std::floor(rpPos);
                    float val = buf[static_cast<size_t>(idx0)] * (1.0f - frac) + buf[static_cast<size_t>(idx1)] * frac;

                    fdnLpState[static_cast<size_t>(l)] += fdnLpAlpha * (val - fdnLpState[static_cast<size_t>(l)]);
                    const float lpVal = fdnLpState[static_cast<size_t>(l)];
                    const float hpOut = lpVal - fdnHpState[static_cast<size_t>(l)];
                    fdnHpState[static_cast<size_t>(l)] = (1.0f - fdnHpAlpha) * lpVal + fdnHpAlpha * fdnHpState[static_cast<size_t>(l)];

                    lineRead[static_cast<size_t>(l)] = hpOut * lineGains[static_cast<size_t>(l)];
                }

                std::array<float, kNumFdnLines> mixed = lineRead;
                hadamard8(mixed);

                float shimSample = 0.0f;
                if (rp.shimmer > 0.001f)
                {
                    const float fdnMono = 0.25f * (lineRead[0] + lineRead[2] + lineRead[4] + lineRead[6]);
                    shimSample = processShimmerOctave(fdnMono) * rp.shimmer;
                }

                for (int l = 0; l < kNumFdnLines; ++l)
                {
                    const float inTap = (l & 1) ? xR : xL;
                    const float nextVal = std::tanh((mixed[static_cast<size_t>(l)] + inTap * 0.35f + shimSample * 0.22f) * 0.9f) / 0.9f;
                    auto& buf = fdnBuf[static_cast<size_t>(l)];
                    buf[static_cast<size_t>(fdnWrite[static_cast<size_t>(l)])] = nextVal;
                    fdnWrite[static_cast<size_t>(l)] = (fdnWrite[static_cast<size_t>(l)] + 1) % static_cast<int>(buf.size());
                }

                revOutL = 0.32f * (lineRead[0] - lineRead[2] + lineRead[4] - lineRead[6]);
                revOutR = 0.32f * (lineRead[1] - lineRead[3] + lineRead[5] - lineRead[7]);

                if (std::abs(revToneNorm) > 0.02f)
                {
                    revTiltLp[0] += revOutLpAlpha * (revOutL - revTiltLp[0]);
                    revTiltLp[1] += revOutLpAlpha * (revOutR - revTiltLp[1]);
                    if (revToneNorm < 0.0f)
                    {
                        const float k = -revToneNorm * 0.75f;
                        revOutL = revOutL * (1.0f - k) + revTiltLp[0] * k;
                        revOutR = revOutR * (1.0f - k) + revTiltLp[1] * k;
                    }
                    else
                    {
                        revTiltHp[0] = (1.0f - revOutHpAlpha) * revOutL + revOutHpAlpha * revTiltHp[0];
                        revTiltHp[1] = (1.0f - revOutHpAlpha) * revOutR + revOutHpAlpha * revTiltHp[1];
                        const float hiL = revOutL - revTiltHp[0];
                        const float hiR = revOutR - revTiltHp[1];
                        revOutL += hiL * revToneNorm * 0.50f;
                        revOutR += hiR * revToneNorm * 0.50f;
                    }
                }
            }

            // -------- TEMPO-SYNCED PING-PONG DELAY --------
            float delOutL = 0.0f, delOutR = 0.0f;
            if (p.delayOn && delMixNorm > 0.002f)
            {
                delayTimeSmoothed += delSmoothAlpha * (targetDelaySamp - delayTimeSmoothed);

                float rpPos = static_cast<float>(delayWrite) - delayTimeSmoothed;
                while (rpPos < 0.0f) rpPos += static_cast<float>(delayMaxSamples);
                const int idx0 = static_cast<int>(rpPos) % delayMaxSamples;
                const int idx1 = (idx0 + 1) % delayMaxSamples;
                const float frac = rpPos - std::floor(rpPos);

                const float rawL = delayBuf[0][static_cast<size_t>(idx0)] * (1.0f - frac)
                                 + delayBuf[0][static_cast<size_t>(idx1)] * frac;
                const float rawR = delayBuf[1][static_cast<size_t>(idx0)] * (1.0f - frac)
                                 + delayBuf[1][static_cast<size_t>(idx1)] * frac;

                delayLpState[0] += delLpAlpha * (rawL - delayLpState[0]);
                delayLpState[1] += delLpAlpha * (rawR - delayLpState[1]);
                const float hpL = delayLpState[0] - delayHpState[0];
                const float hpR = delayLpState[1] - delayHpState[1];
                delayHpState[0] = (1.0f - delHpAlpha) * delayLpState[0] + delHpAlpha * delayHpState[0];
                delayHpState[1] = (1.0f - delHpAlpha) * delayLpState[1] + delHpAlpha * delayHpState[1];

                delOutL = hpL;
                delOutR = hpR;

                const float nextL = std::tanh((dryMono * 0.82f + delOutR * delFb) * 0.9f) / 0.9f;
                const float nextR = std::tanh((dryR    * 0.34f + delOutL * delFb) * 0.9f) / 0.9f;
                delayBuf[0][static_cast<size_t>(delayWrite)] = nextL;
                delayBuf[1][static_cast<size_t>(delayWrite)] = nextR;
                delayWrite = (delayWrite + 1) % delayMaxSamples;
            }

            // Combine dry + ducked Space tails
            const float wetGainRev = revMixCurve * duckGainSmooth;
            const float wetGainDel = delMixNorm * duckGainSmooth;
            const float dryGain    = 1.0f - 0.16f * revMixNorm;

            const float wRevL = revOutL * wetGainRev;
            const float wRevR = revOutR * wetGainRev;
            const float wDelL = delOutL * wetGainDel;
            const float wDelR = delOutR * wetGainDel;

            const float revInst = std::max(std::abs(wRevL), std::abs(wRevR));
            const float delInst = std::max(std::abs(wDelL), std::abs(wDelR));
            revLevelSmooth = std::max(revInst, revLevelSmooth * 0.9994f);
            delLevelSmooth = std::max(delInst, delLevelSmooth * 0.9994f);

            ch0[i] = dryL * dryGain + wRevL + wDelL;
            if (ch1)
                ch1[i] = dryR * dryGain + wRevR + wDelR;
        }

        duckGrDbAtomic.store(maxDuckDb, std::memory_order_relaxed);
        reverbLevelAtomic.store(std::clamp(revLevelSmooth * 2.4f, 0.0f, 1.0f), std::memory_order_relaxed);
        delayLevelAtomic.store(std::clamp(delLevelSmooth * 2.4f, 0.0f, 1.0f), std::memory_order_relaxed);
    }

    float getDuckGrDb() const noexcept     { return duckGrDbAtomic.load(std::memory_order_relaxed); }
    float getReverbLevel01() const noexcept{ return reverbLevelAtomic.load(std::memory_order_relaxed); }
    float getDelayLevel01() const noexcept { return delayLevelAtomic.load(std::memory_order_relaxed); }

    static float getEffectiveDelayMs(int syncDiv, double hostBpm) noexcept
    {
        const double bpm = std::clamp(hostBpm, 40.0, 240.0);
        const double quarterMs = 60000.0 / bpm;
        static constexpr std::array<double, 12> divBeats {
            4.0, 2.0, 3.0, 1.0, 1.5, 2.0 / 3.0, 0.5, 0.75, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.0
        };
        if (syncDiv == 11)
            return 95.0f;
        return static_cast<float>(quarterMs * divBeats[static_cast<size_t>(std::clamp(syncDiv, 0, 11))]);
    }

private:
    static inline float processAllpass(std::vector<float>& buf, int& idx, float x, float g) noexcept
    {
        const int len = static_cast<int>(buf.size());
        const float d = buf[static_cast<size_t>(idx)];
        const float w = x + g * d;
        const float y = d - g * w;
        buf[static_cast<size_t>(idx)] = w;
        idx = (idx + 1) % len;
        return y;
    }

    static inline void hadamard8(std::array<float, kNumFdnLines>& x) noexcept
    {
        // Fast Walsh-Hadamard butterfly scaled by 1/sqrt(8)
        for (int i = 0; i < 8; i += 2)
        {
            const float a = x[static_cast<size_t>(i)];
            const float b = x[static_cast<size_t>(i + 1)];
            x[static_cast<size_t>(i)]     = a + b;
            x[static_cast<size_t>(i + 1)] = a - b;
        }
        for (int i = 0; i < 8; i += 4)
        {
            for (int j = 0; j < 2; ++j)
            {
                const float a = x[static_cast<size_t>(i + j)];
                const float b = x[static_cast<size_t>(i + j + 2)];
                x[static_cast<size_t>(i + j)]     = a + b;
                x[static_cast<size_t>(i + j + 2)] = a - b;
            }
        }
        for (int j = 0; j < 4; ++j)
        {
            const float a = x[static_cast<size_t>(j)];
            const float b = x[static_cast<size_t>(j + 4)];
            x[static_cast<size_t>(j)]     = (a + b) * 0.35355339f;
            x[static_cast<size_t>(j + 4)] = (a - b) * 0.35355339f;
        }
    }

    inline float processShimmerOctave(float x) noexcept
    {
        shimmerBuf[static_cast<size_t>(shimmerWrite)] = x;
        shimmerWrite = (shimmerWrite + 1) % shimmerLen;

        auto readTap = [&](float pos) -> float
        {
            int i0 = static_cast<int>(pos) % shimmerLen;
            if (i0 < 0) i0 += shimmerLen;
            const int i1 = (i0 + 1) % shimmerLen;
            const float f = pos - std::floor(pos);
            return shimmerBuf[static_cast<size_t>(i0)] * (1.0f - f) + shimmerBuf[static_cast<size_t>(i1)] * f;
        };

        shimmerReadA += 2.0f;
        shimmerReadB += 2.0f;
        if (shimmerReadA >= static_cast<float>(shimmerLen)) shimmerReadA -= static_cast<float>(shimmerLen);
        if (shimmerReadB >= static_cast<float>(shimmerLen)) shimmerReadB -= static_cast<float>(shimmerLen);

        const float distA = std::fmod(shimmerReadA - static_cast<float>(shimmerWrite) + static_cast<float>(shimmerLen), static_cast<float>(shimmerLen)) / static_cast<float>(shimmerLen);
        const float distB = std::fmod(shimmerReadB - static_cast<float>(shimmerWrite) + static_cast<float>(shimmerLen), static_cast<float>(shimmerLen)) / static_cast<float>(shimmerLen);

        const float winA = 0.5f - 0.5f * std::cos(6.2831853f * distA);
        const float winB = 0.5f - 0.5f * std::cos(6.2831853f * distB);

        return 0.6f * (readTap(shimmerReadA) * winA + readTap(shimmerReadB) * winB);
    }

    double sampleRate = 48000.0;

    int preDelayMax = 8000;
    std::array<std::vector<float>, 2> preDelayBuf;
    int preDelayWrite = 0;

    std::array<std::array<std::vector<float>, 4>, 2> allpassBuf;
    std::array<std::array<int, 4>, 2> allpassIdx {};

    std::array<std::vector<float>, kNumFdnLines> fdnBuf;
    std::array<int, kNumFdnLines> fdnWrite {};
    std::array<float, kNumFdnLines> fdnLpState {};
    std::array<float, kNumFdnLines> fdnHpState {};
    std::array<float, kNumFdnLines> lfoPhase {};

    int delayMaxSamples = 144000;
    std::array<std::vector<float>, 2> delayBuf;
    int delayWrite = 0;
    float delayTimeSmoothed = 24000.0f;
    std::array<float, 2> delayLpState {};
    std::array<float, 2> delayHpState {};
    std::array<float, 2> revInHpState1 {};
    std::array<float, 2> revInHpState2 {};
    std::array<float, 2> revInLpState {};
    std::array<float, 2> revTiltLp {};
    std::array<float, 2> revTiltHp {};

    int shimmerLen = 4096;
    std::vector<float> shimmerBuf;
    int shimmerWrite = 0;
    float shimmerReadA = 0.0f;
    float shimmerReadB = 2048.0f;

    float duckEnv = 0.0f;
    float duckGainSmooth = 1.0f;
    float revLevelSmooth = 0.0f;
    float delLevelSmooth = 0.0f;
    std::atomic<float> duckGrDbAtomic    { 0.0f };
    std::atomic<float> reverbLevelAtomic { 0.0f };
    std::atomic<float> delayLevelAtomic  { 0.0f };
};

} // namespace voxcraft::dsp
