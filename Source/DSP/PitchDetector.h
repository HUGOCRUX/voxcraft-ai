#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace voxcraft::dsp
{

struct PitchEstimate
{
    float frequencyHz = 0.0f;
    float midiNote    = 0.0f;
    float confidence  = 0.0f;
    bool  voiced      = false;
};

class PitchDetector
{
public:
    void prepare(double newSampleRate)
    {
        sampleRate = std::max(8000.0, newSampleRate);
        const int scale = (sampleRate > 64000.0) ? 2 : 1;
        windowSize = 1920 * scale; // ~40 ms @ 48 kHz (covers down to 55 Hz with fast 2 ms hops)
        hopSize    = 96 * scale;   // ~2 ms hop

        ringBuffer.assign(static_cast<size_t>(windowSize), 0.0f);
        analysisFrame.assign(static_cast<size_t>(windowSize), 0.0f);
        yinBuffer.assign(static_cast<size_t>(windowSize / 2), 0.0f);

        updateRangeFromVoiceType();
        reset();
    }

    void reset()
    {
        std::fill(ringBuffer.begin(), ringBuffer.end(), 0.0f);
        writePos = 0;
        samplesSinceHop = 0;
        medianRing.fill(0.0f);
        medianIdx = 0;
        lastStableVoicedMidi = 0.0f;
        octaveHoldCounter = 0;
        lastEstimate = {};
        stabAnchorMidi = 0.0f;
        stableRunHops = 0;
        unvoicedRunHops = 0;
        chromaHistogram.fill(0.0f);
        phraseEndChroma.fill(0.0f);
    }

    void setVoiceType(int voiceType) noexcept
    {
        const int clamped = std::clamp(voiceType, 0, 3);
        if (voiceTypeAtomic.load(std::memory_order_relaxed) != clamped)
        {
            voiceTypeAtomic.store(clamped, std::memory_order_relaxed);
            updateRangeFromVoiceType();
        }
    }

    void pushSamples(const float* monoSamples, int numSamples)
    {
        if (windowSize <= 0 || numSamples <= 0)
            return;

        for (int i = 0; i < numSamples; ++i)
        {
            ringBuffer[static_cast<size_t>(writePos)] = monoSamples[i];
            writePos = (writePos + 1) % windowSize;
            ++samplesSinceHop;

            if (samplesSinceHop >= hopSize)
            {
                samplesSinceHop = 0;
                analyzeLatestWindow();
            }
        }
    }

    PitchEstimate getEstimate() const noexcept { return lastEstimate; }

    std::array<float, 12> getChromaHistogram() const noexcept { return chromaHistogram; }
    std::array<float, 12> getPhraseEndChromaHistogram() const noexcept { return phraseEndChroma; }

    void resetChromaHistogram() noexcept
    {
        chromaHistogram.fill(0.0f);
        phraseEndChroma.fill(0.0f);
        stabAnchorMidi = 0.0f;
        stableRunHops = 0;
        unvoicedRunHops = 0;
    }

    static float hzToMidi(float hz, float refA4Hz = 440.0f) noexcept
    {
        if (hz <= 10.0f)
            return 0.0f;
        return 69.0f + 12.0f * std::log2(hz / std::max(380.0f, refA4Hz));
    }

    static float midiToHz(float midi, float refA4Hz = 440.0f) noexcept
    {
        return std::max(380.0f, refA4Hz) * std::pow(2.0f, (midi - 69.0f) / 12.0f);
    }

    static bool isMidiInScale(int midiInt,
                              int keyIndex,
                              int scaleIndex,
                              uint16_t customMask = 0x0FFF) noexcept
    {
        if (scaleIndex <= 0)
            return true;

        if (scaleIndex >= 10)
        {
            const uint16_t mask = static_cast<uint16_t>(customMask & 0x0FFFu);
            if (mask == 0u)
                return true;
            const int absPc = ((midiInt % 12) + 12) % 12;
            return (mask & static_cast<uint16_t>(1u << absPc)) != 0u;
        }

        // Scale interval tables relative to keyIndex:
        // 1 Major, 2 Minor, 3 Harmonic Min, 4 Melodic Min, 5 Pentatonic Maj,
        // 6 Pentatonic Min, 7 Blues, 8 Dorian, 9 Mixolydian
        static constexpr std::array<uint16_t, 10> kScaleMasks {{
            0b111111111111, // 0 Chromatic (12)
            0b101010110101, // 1 Major: 0,2,4,5,7,9,11
            0b010110101101, // 2 Minor: 0,2,3,5,7,8,10
            0b100110101101, // 3 Harmonic Min: 0,2,3,5,7,8,11
            0b101010101101, // 4 Melodic Min: 0,2,3,5,7,9,11
            0b001010010101, // 5 Pentatonic Maj: 0,2,4,7,9
            0b010010101001, // 6 Pentatonic Min: 0,3,5,7,10
            0b010011101001, // 7 Blues: 0,3,5,6,7,10
            0b011010101101, // 8 Dorian: 0,2,3,5,7,9,10
            0b011010110101  // 9 Mixolydian: 0,2,4,5,7,9,10
        }};

        const uint16_t mask = kScaleMasks[static_cast<size_t>(std::clamp(scaleIndex, 0, 9))];
        const int pc = ((midiInt - keyIndex) % 12 + 12) % 12;
        return (mask & static_cast<uint16_t>(1u << pc)) != 0u;
    }

    static float snapMidiToScale(float midiNote,
                                 int keyIndex,
                                 int scaleIndex,
                                 uint16_t customMask = 0x0FFF) noexcept
    {
        if (midiNote <= 0.0f)
            return midiNote;

        if (scaleIndex <= 0)
            return std::round(midiNote);

        const int baseNote = static_cast<int>(std::floor(midiNote));
        float bestMidi = std::round(midiNote);
        float bestDist = 100.0f;

        // Wide +-11 search guarantees finding closest active degree even in sparse 5-note/custom scales
        for (int candidate = baseNote - 11; candidate <= baseNote + 12; ++candidate)
        {
            if (isMidiInScale(candidate, keyIndex, scaleIndex, customMask))
            {
                const float d = std::abs(static_cast<float>(candidate) - midiNote);
                if (d < bestDist)
                {
                    bestDist = d;
                    bestMidi = static_cast<float>(candidate);
                }
            }
        }
        return bestMidi;
    }

    static float snapMidiToScaleWithHysteresis(float midiNote,
                                               int keyIndex,
                                               int scaleIndex,
                                               uint16_t customMask,
                                               float& lastSnappedMidi,
                                               float hysteresisSemitones = 0.16f) noexcept
    {
        if (midiNote <= 0.0f)
            return midiNote;

        const float bestMidi = snapMidiToScale(midiNote, keyIndex, scaleIndex, customMask);
        if (lastSnappedMidi <= 0.0f
            || std::abs(midiNote - lastSnappedMidi) > 2.5f
            || ! isMidiInScale(static_cast<int>(std::round(lastSnappedMidi)), keyIndex, scaleIndex, customMask))
        {
            lastSnappedMidi = bestMidi;
            return bestMidi;
        }

        const float distBest = std::abs(bestMidi - midiNote);
        const float distPrev = std::abs(lastSnappedMidi - midiNote);
        if (distBest + hysteresisSemitones < distPrev)
            lastSnappedMidi = bestMidi;

        return lastSnappedMidi;
    }

    // Legacy 4/5-arg overload compatibility
    static float snapMidiToScaleWithHysteresis(float midiNote,
                                               int keyIndex,
                                               int scaleIndex,
                                               float& lastSnappedMidi,
                                               float hysteresisSemitones = 0.16f) noexcept
    {
        return snapMidiToScaleWithHysteresis(midiNote, keyIndex, scaleIndex, 0x0FFF, lastSnappedMidi, hysteresisSemitones);
    }

private:
    void updateRangeFromVoiceType() noexcept
    {
        if (windowSize <= 0)
            return;

        switch (voiceTypeAtomic.load(std::memory_order_relaxed))
        {
            case 1: // Soprano
                minFreqHz = 165.0f;
                maxFreqHz = 1200.0f;
                break;
            case 2: // Alto / Tenor
                minFreqHz = 95.0f;
                maxFreqHz = 780.0f;
                break;
            case 3: // Low Male
                minFreqHz = 55.0f;
                maxFreqHz = 420.0f;
                break;
            default: // Auto
                minFreqHz = 58.0f;
                maxFreqHz = 1120.0f;
                break;
        }

        minLag = std::max(4, static_cast<int>(std::floor(sampleRate / static_cast<double>(maxFreqHz))));
        maxLag = std::min(windowSize / 2 - 2, static_cast<int>(std::ceil(sampleRate / static_cast<double>(minFreqHz))));
        if (maxLag <= minLag)
            maxLag = std::min(windowSize / 2 - 2, minLag + 32);
    }

    void analyzeLatestWindow()
    {
        double sumSq = 0.0;
        int zcr = 0;
        float prevRaw = 0.0f;
        for (int i = 0; i < windowSize; ++i)
        {
            const float s = ringBuffer[static_cast<size_t>((writePos + i) % windowSize)];
            analysisFrame[static_cast<size_t>(i)] = s;
            sumSq += static_cast<double>(s) * static_cast<double>(s);
            if (i > 0 && ((s >= 0.0f) != (prevRaw >= 0.0f)))
                ++zcr;
            prevRaw = s;
        }

        const float rms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(windowSize)));
        if (rms < 0.0022f)
        {
            lastEstimate.voiced = false;
            lastEstimate.confidence = 0.0f;
            return;
        }

        const float zcrNorm = static_cast<float>(zcr) / static_cast<float>(windowSize);
        if (zcrNorm > 0.30f) // tight unvoiced sibilant/breath guard
        {
            lastEstimate.voiced = false;
            lastEstimate.confidence = 0.1f;
            return;
        }

        // Stateless vocal fundamental pre-filter (72 Hz rumble floor + active range)
        const float hpCut = std::max(72.0f, minFreqHz * 0.88f);
        const float lpCut = std::min(static_cast<float>(sampleRate * 0.42), maxFreqHz * 1.15f);
        const float hpAlpha = std::exp(-2.0f * 3.14159265f * hpCut / static_cast<float>(sampleRate));
        const float lpAlpha = 1.0f - std::exp(-2.0f * 3.14159265f * lpCut / static_cast<float>(sampleRate));
        float hpState = analysisFrame[0];
        float lpState = 0.0f;
        for (int i = 0; i < windowSize; ++i)
        {
            const float x = analysisFrame[static_cast<size_t>(i)];
            hpState = (1.0f - hpAlpha) * x + hpAlpha * hpState;
            const float hp = x - hpState;
            lpState += lpAlpha * (hp - lpState);
            analysisFrame[static_cast<size_t>(i)] = lpState;
        }

        const int halfSize = windowSize / 2;
        std::fill(yinBuffer.begin(), yinBuffer.end(), 0.0f);

        for (int tau = 1; tau <= maxLag; ++tau)
        {
            double diffSum = 0.0;
            for (int j = 0; j < halfSize; ++j)
            {
                const float d = analysisFrame[static_cast<size_t>(j)] - analysisFrame[static_cast<size_t>(j + tau)];
                diffSum += static_cast<double>(d) * static_cast<double>(d);
            }
            yinBuffer[static_cast<size_t>(tau)] = static_cast<float>(diffSum);
        }

        // Cumulative mean normalized difference function (CMNDF)
        yinBuffer[0] = 1.0f;
        double runningSum = 0.0;
        for (int tau = 1; tau <= maxLag; ++tau)
        {
            runningSum += static_cast<double>(yinBuffer[static_cast<size_t>(tau)]);
            if (runningSum > 1e-12)
                yinBuffer[static_cast<size_t>(tau)] = static_cast<float>(yinBuffer[static_cast<size_t>(tau)] * tau / runningSum);
            else
                yinBuffer[static_cast<size_t>(tau)] = 1.0f;
        }

        int bestTau = -1;
        const float yinThreshold = 0.15f;
        for (int tau = minLag; tau <= maxLag; ++tau)
        {
            if (yinBuffer[static_cast<size_t>(tau)] < yinThreshold)
            {
                while (tau + 1 <= maxLag && yinBuffer[static_cast<size_t>(tau + 1)] < yinBuffer[static_cast<size_t>(tau)])
                    ++tau;
                bestTau = tau;
                break;
            }
        }

        float minVal = 1.0f;
        if (bestTau < 0)
        {
            for (int tau = minLag; tau <= maxLag; ++tau)
            {
                if (yinBuffer[static_cast<size_t>(tau)] < minVal)
                {
                    minVal = yinBuffer[static_cast<size_t>(tau)];
                    bestTau = tau;
                }
            }
            if (minVal > 0.34f)
            {
                lastEstimate.voiced = false;
                lastEstimate.confidence = std::clamp(1.0f - minVal, 0.0f, 1.0f);
                ++unvoicedRunHops;
                if (unvoicedRunHops == 6 && stableRunHops >= 80 && stabAnchorMidi > 10.0f)
                {
                    const int lastPc = ((static_cast<int>(std::round(stabAnchorMidi)) % 12) + 12) % 12;
                    phraseEndChroma[static_cast<size_t>(lastPc)] += 2.5f;
                }
                if (unvoicedRunHops > 8)
                {
                    stableRunHops = 0;
                    stabAnchorMidi = 0.0f;
                }
                return;
            }
        }
        else
        {
            minVal = yinBuffer[static_cast<size_t>(bestTau)];
        }

        // Parabolic interpolation around bestTau
        float refinedTau = static_cast<float>(bestTau);
        if (bestTau > minLag && bestTau < maxLag)
        {
            const float s0 = yinBuffer[static_cast<size_t>(bestTau - 1)];
            const float s1 = yinBuffer[static_cast<size_t>(bestTau)];
            const float s2 = yinBuffer[static_cast<size_t>(bestTau + 1)];
            const float denom = 2.0f * (2.0f * s1 - s2 - s0);
            if (std::abs(denom) > 1e-7f)
                refinedTau += std::clamp((s2 - s0) / denom, -0.5f, 0.5f);
        }

        const float freq = static_cast<float>(sampleRate / static_cast<double>(refinedTau));
        if (freq < minFreqHz * 0.9f || freq > maxFreqHz * 1.1f || ! std::isfinite(freq))
        {
            lastEstimate.voiced = false;
            lastEstimate.confidence = 0.0f;
            return;
        }

        const float confidence = std::clamp(1.0f - minVal, 0.0f, 1.0f);
        float rawMidi = hzToMidi(freq);

        // 2-frame octave-jump guard
        if (lastStableVoicedMidi > 0.0f && confidence < 0.86f)
        {
            const float jump = std::abs(rawMidi - lastStableVoicedMidi);
            if (std::abs(jump - 12.0f) < 0.75f && octaveHoldCounter < 2)
            {
                rawMidi = lastStableVoicedMidi;
                ++octaveHoldCounter;
            }
            else
            {
                octaveHoldCounter = 0;
            }
        }
        else
        {
            octaveHoldCounter = 0;
        }

        // Fast 3-point median filter prevents note-onset lag while suppressing spikes
        medianRing[static_cast<size_t>(medianIdx)] = rawMidi;
        medianIdx = (medianIdx + 1) % 3;

        float stableMidi = rawMidi;
        int validCount = 0;
        std::array<float, 3> vals {};
        for (float v : medianRing)
        {
            if (v > 0.0f)
                vals[static_cast<size_t>(validCount++)] = v;
        }
        if (validCount == 3)
        {
            std::sort(vals.begin(), vals.end());
            stableMidi = vals[1];
        }

        lastEstimate.frequencyHz = midiToHz(stableMidi);
        lastEstimate.midiNote    = stableMidi;
        lastEstimate.confidence  = confidence;
        lastEstimate.voiced      = confidence > 0.58f;

        if (lastEstimate.voiced)
        {
            lastStableVoicedMidi = stableMidi;
            unvoicedRunHops = 0;
            if (confidence > 0.63f)
            {
                const float weight = confidence * std::min(rms * 4.0f, 1.0f);
                if (stabAnchorMidi > 10.0f && std::abs(stableMidi - stabAnchorMidi) <= 0.42f)
                {
                    ++stableRunHops;
                    stabAnchorMidi = stabAnchorMidi * 0.85f + stableMidi * 0.15f;
                    if (stableRunHops >= 8) // reject glides/slides; accumulate only steady pitched notes
                    {
                        const int pc = ((static_cast<int>(std::round(stabAnchorMidi)) % 12) + 12) % 12;
                        chromaHistogram[static_cast<size_t>(pc)] += weight;
                    }
                }
                else
                {
                    if (stableRunHops >= 75 && stabAnchorMidi > 10.0f)
                    {
                        const int prevPc = ((static_cast<int>(std::round(stabAnchorMidi)) % 12) + 12) % 12;
                        phraseEndChroma[static_cast<size_t>(prevPc)] += 1.5f;
                    }
                    stabAnchorMidi = stableMidi;
                    stableRunHops = 1;
                }
            }
        }
        else
        {
            ++unvoicedRunHops;
            if (unvoicedRunHops == 6 && stableRunHops >= 80 && stabAnchorMidi > 10.0f)
            {
                const int lastPc = ((static_cast<int>(std::round(stabAnchorMidi)) % 12) + 12) % 12;
                phraseEndChroma[static_cast<size_t>(lastPc)] += 2.5f;
            }
            if (unvoicedRunHops > 8)
            {
                stableRunHops = 0;
                stabAnchorMidi = 0.0f;
            }
        }
    }

    double sampleRate = 48000.0;
    int windowSize = 1920;
    int hopSize = 96;
    float minFreqHz = 58.0f;
    float maxFreqHz = 1120.0f;
    int minLag = 42;
    int maxLag = 850;
    std::atomic<int> voiceTypeAtomic { 0 };

    std::vector<float> ringBuffer;
    std::vector<float> analysisFrame;
    std::vector<float> yinBuffer;
    int writePos = 0;
    int samplesSinceHop = 0;

    std::array<float, 3> medianRing { 0.0f, 0.0f, 0.0f };
    int medianIdx = 0;
    float lastStableVoicedMidi = 0.0f;
    int octaveHoldCounter = 0;
    float stabAnchorMidi = 0.0f;
    int stableRunHops = 0;
    int unvoicedRunHops = 0;

    PitchEstimate lastEstimate;
    std::array<float, 12> chromaHistogram {};
    std::array<float, 12> phraseEndChroma {};
};

} // namespace voxcraft::dsp
