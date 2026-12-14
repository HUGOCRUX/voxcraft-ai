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
        windowSize = 1024 * scale;
        hopSize    = 128 * scale;

        ringBuffer.assign(static_cast<size_t>(windowSize), 0.0f);
        analysisFrame.assign(static_cast<size_t>(windowSize), 0.0f);
        yinBuffer.assign(static_cast<size_t>(windowSize / 2), 0.0f);

        minLag = std::max(4, static_cast<int>(std::floor(sampleRate / 1100.0)));
        maxLag = std::min(windowSize / 2 - 2, static_cast<int>(std::ceil(sampleRate / 65.0)));

        reset();
    }

    void reset()
    {
        std::fill(ringBuffer.begin(), ringBuffer.end(), 0.0f);
        writePos = 0;
        samplesSinceHop = 0;
        medianRing = { 0.0f, 0.0f, 0.0f };
        medianIdx = 0;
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

private:
    void analyzeLatestWindow()
    {
        // Linearize circular buffer and compute RMS + zero-crossing rate (helps reject unvoiced sibilance)
        double sumSq = 0.0;
        int zcr = 0;
        float prev = 0.0f;
        for (int i = 0; i < windowSize; ++i)
        {
            const float s = ringBuffer[static_cast<size_t>((writePos + i) % windowSize)];
            analysisFrame[static_cast<size_t>(i)] = s;
            sumSq += static_cast<double>(s) * static_cast<double>(s);
            if (i > 0 && ((s >= 0.0f) != (prev >= 0.0f)))
                ++zcr;
            prev = s;
        }

        const float rms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(windowSize)));
        if (rms < 0.0025f) // -52 dBFS silence floor
        {
            lastEstimate.voiced = false;
            lastEstimate.confidence = 0.0f;
            return;
        }

        const float zcrNorm = static_cast<float>(zcr) / static_cast<float>(windowSize);
        if (zcrNorm > 0.38f) // High-frequency fricative / unvoiced breath
        {
            lastEstimate.voiced = false;
            lastEstimate.confidence = 0.1f;
            return;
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
        const float yinThreshold = 0.17f;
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

        // Fallback to global minimum if no dip crossed strict threshold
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
            if (minVal > 0.35f)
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
        if (freq < 65.0f || freq > 1100.0f || ! std::isfinite(freq))
        {
            lastEstimate.voiced = false;
            lastEstimate.confidence = 0.0f;
            return;
        }

        const float rawMidi = hzToMidi(freq);
        medianRing[static_cast<size_t>(medianIdx)] = rawMidi;
        medianIdx = (medianIdx + 1) % 3;

        float stableMidi = rawMidi;
        if (medianRing[0] > 0.0f && medianRing[1] > 0.0f && medianRing[2] > 0.0f)
        {
            std::array<float, 3> sorted = medianRing;
            std::sort(sorted.begin(), sorted.end());
            stableMidi = sorted[1];
        }

        const float confidence = std::clamp(1.0f - minVal, 0.0f, 1.0f);
        lastEstimate.frequencyHz = midiToHz(stableMidi);
        lastEstimate.midiNote    = stableMidi;
        lastEstimate.confidence  = confidence;
        lastEstimate.voiced      = confidence > 0.55f;

        if (lastEstimate.voiced)
        {
            const int pc = ((static_cast<int>(std::round(stableMidi)) % 12) + 12) % 12;
            const float weight = confidence * std::min(rms * 4.0f, 1.0f);
            chromaHistogram[static_cast<size_t>(pc)] += weight;
        }
    }

    double sampleRate = 48000.0;
    int windowSize = 1024;
    int hopSize = 128;
    int minLag = 40;
    int maxLag = 500;

    std::vector<float> ringBuffer;
    std::vector<float> analysisFrame;
    std::vector<float> yinBuffer;
    int writePos = 0;
    int samplesSinceHop = 0;

    std::array<float, 3> medianRing { 0.0f, 0.0f, 0.0f };
    int medianIdx = 0;
    PitchEstimate lastEstimate;
    std::array<float, 12> chromaHistogram {};
};

} // namespace voxcraft::dsp
