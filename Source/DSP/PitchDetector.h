#pragma once

#include <algorithm>
#include <array>
#include <cmath>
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
        windowSize = 2048 * scale;
        hopSize    = 128 * scale;

        ringBuffer.assign(static_cast<size_t>(windowSize), 0.0f);
        analysisFrame.assign(static_cast<size_t>(windowSize), 0.0f);
        yinBuffer.assign(static_cast<size_t>(windowSize / 2), 0.0f);

        minLag = std::max(4, static_cast<int>(std::floor(sampleRate / 1150.0)));
        maxLag = std::min(windowSize / 2 - 2, static_cast<int>(std::ceil(sampleRate / 58.0)));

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
        chromaHistogram.fill(0.0f);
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

    void resetChromaHistogram() noexcept { chromaHistogram.fill(0.0f); }

    static float hzToMidi(float hz) noexcept
    {
        if (hz <= 10.0f)
            return 0.0f;
        return 69.0f + 12.0f * std::log2(hz / 440.0f);
    }

    static float midiToHz(float midi) noexcept
    {
        return 440.0f * std::pow(2.0f, (midi - 69.0f) / 12.0f);
    }

    static float snapMidiToScale(float midiNote, int keyIndex, int scaleIndex) noexcept
    {
        if (midiNote <= 0.0f)
            return midiNote;

        // scaleIndex: 0 = Chromatic, 1 = Major, 2 = Minor
        static constexpr std::array<int, 7> majorIntervals { 0, 2, 4, 5, 7, 9, 11 };
        static constexpr std::array<int, 7> minorIntervals { 0, 2, 3, 5, 7, 8, 10 };

        if (scaleIndex == 0)
            return std::round(midiNote);

        const auto& intervals = (scaleIndex == 1) ? majorIntervals : minorIntervals;
        const int baseNote = static_cast<int>(std::floor(midiNote));

        float bestMidi = midiNote;
        float bestDist = 100.0f;

        for (int candidate = baseNote - 3; candidate <= baseNote + 3; ++candidate)
        {
            int pc = ((candidate - keyIndex) % 12 + 12) % 12;
            bool inScale = false;
            for (int iv : intervals)
            {
                if (pc == iv)
                {
                    inScale = true;
                    break;
                }
            }
            if (inScale)
            {
                float d = std::abs(static_cast<float>(candidate) - midiNote);
                if (d < bestDist)
                {
                    bestDist = d;
                    bestMidi = static_cast<float>(candidate);
                }
            }
        }
        return bestMidi;
    }

    static bool isMidiInScale(int midiInt, int keyIndex, int scaleIndex) noexcept
    {
        if (scaleIndex == 0)
            return true;
        static constexpr std::array<int, 7> majorIntervals { 0, 2, 4, 5, 7, 9, 11 };
        static constexpr std::array<int, 7> minorIntervals { 0, 2, 3, 5, 7, 8, 10 };
        const auto& intervals = (scaleIndex == 1) ? majorIntervals : minorIntervals;
        const int pc = ((midiInt - keyIndex) % 12 + 12) % 12;
        for (int iv : intervals)
            if (pc == iv) return true;
        return false;
    }

    static float snapMidiToScaleWithHysteresis(float midiNote,
                                               int keyIndex,
                                               int scaleIndex,
                                               float& lastSnappedMidi,
                                               float hysteresisSemitones = 0.18f) noexcept
    {
        if (midiNote <= 0.0f)
            return midiNote;

        const float bestMidi = snapMidiToScale(midiNote, keyIndex, scaleIndex);
        if (lastSnappedMidi <= 0.0f
            || std::abs(midiNote - lastSnappedMidi) > 2.5f
            || ! isMidiInScale(static_cast<int>(std::round(lastSnappedMidi)), keyIndex, scaleIndex))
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

private:
    void analyzeLatestWindow()
    {
        // Linearize circular buffer and compute RMS + ZCR before fundamental pre-filtering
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
        if (rms < 0.0022f) // silence floor
        {
            lastEstimate.voiced = false;
            lastEstimate.confidence = 0.0f;
            return;
        }

        const float zcrNorm = static_cast<float>(zcr) / static_cast<float>(windowSize);
        if (zcrNorm > 0.36f) // high-frequency unvoiced sibilance / breath
        {
            lastEstimate.voiced = false;
            lastEstimate.confidence = 0.1f;
            return;
        }

        // Stateless per-window vocal fundamental pre-filter (50 Hz HPF + 1250 Hz LPF)
        // Reduces sub-rumble & harmonic confusion inside YIN without altering audio buffer
        const float hpAlpha = std::exp(-2.0f * 3.14159265f * 50.0f / static_cast<float>(sampleRate));
        const float lpAlpha = 1.0f - std::exp(-2.0f * 3.14159265f * 1250.0f / static_cast<float>(sampleRate));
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
        const float yinThreshold = 0.16f;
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

        // Fallback to global minimum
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
            if (minVal > 0.36f)
            {
                lastEstimate.voiced = false;
                lastEstimate.confidence = std::clamp(1.0f - minVal, 0.0f, 1.0f);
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
        if (freq < 58.0f || freq > 1150.0f || ! std::isfinite(freq))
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

        medianRing[static_cast<size_t>(medianIdx)] = rawMidi;
        medianIdx = (medianIdx + 1) % 5;

        float stableMidi = rawMidi;
        int validCount = 0;
        std::array<float, 5> vals {};
        for (float v : medianRing)
        {
            if (v > 0.0f)
                vals[static_cast<size_t>(validCount++)] = v;
        }
        if (validCount >= 3)
        {
            std::sort(vals.begin(), vals.begin() + validCount);
            stableMidi = vals[static_cast<size_t>(validCount / 2)];
        }

        lastEstimate.frequencyHz = midiToHz(stableMidi);
        lastEstimate.midiNote    = stableMidi;
        lastEstimate.confidence  = confidence;
        lastEstimate.voiced      = confidence > 0.54f;

        if (lastEstimate.voiced)
        {
            lastStableVoicedMidi = stableMidi;
            const int pc = ((static_cast<int>(std::round(stableMidi)) % 12) + 12) % 12;
            const float weight = confidence * std::min(rms * 4.0f, 1.0f);
            chromaHistogram[static_cast<size_t>(pc)] += weight;
        }
    }

    double sampleRate = 48000.0;
    int windowSize = 2048;
    int hopSize = 128;
    int minLag = 40;
    int maxLag = 850;

    std::vector<float> ringBuffer;
    std::vector<float> analysisFrame;
    std::vector<float> yinBuffer;
    int writePos = 0;
    int samplesSinceHop = 0;

    std::array<float, 5> medianRing { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    int medianIdx = 0;
    float lastStableVoicedMidi = 0.0f;
    int octaveHoldCounter = 0;

    PitchEstimate lastEstimate;
    std::array<float, 12> chromaHistogram {};
};

} // namespace voxcraft::dsp
