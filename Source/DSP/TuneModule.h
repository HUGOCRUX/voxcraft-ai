#pragma once

#include "PitchDetector.h"
#include <signalsmith-stretch/signalsmith-stretch.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>

namespace voxcraft::dsp
{

struct TuneParams
{
    bool  active       = true;
    int   mode         = 0;     // 0 = Live, 1 = Studio
    int   keyIndex     = 0;     // 0..11 (C..B)
    int   scaleIndex   = 0;     // 0 = Chromatic, 1 = Major, 2 = Minor
    float retuneSpeed  = 35.0f; // 0..100 %
    int   bendOctave   = 1;     // 0 = -1 Oct, 1 = Off, 2 = +1 Oct
    float bendFormant  = 0.0f;  // -12..+12 semitones
    float bendMix      = 0.0f;  // 0..100 %
};

class TuneModule
{
public:
    static constexpr int kMaxChunk = 512;

    void prepare(double newSampleRate, int maxBlockSize)
    {
        sampleRate = std::max(8000.0, newSampleRate);
        const int bufLen = std::max(kMaxChunk, maxBlockSize);

        pitchDetector.prepare(sampleRate);

        const int liveBlock    = std::max(512, static_cast<int>(std::round(sampleRate * 0.014)));
        const int liveInterval = std::max(128, liveBlock / 4);
        liveStretch.configure(2, liveBlock, liveInterval, true);

        studioStretch.presetDefault(2, static_cast<float>(sampleRate), true);

        const int bendBlock    = std::max(1024, static_cast<int>(std::round(sampleRate * 0.045)));
        const int bendInterval = std::max(256, bendBlock / 4);
        bendStretch.configure(2, bendBlock, bendInterval, true);

        monoBuf.assign(static_cast<size_t>(bufLen), 0.0f);
        scratchIn.setSize(2, bufLen, false, true, true);
        scratchOut.setSize(2, bufLen, false, true, true);
        bendOut.setSize(2, bufLen, false, true, true);

        prepared = true;
        reset();
    }

    void reset()
    {
        pitchDetector.reset();
        if (prepared)
        {
            liveStretch.reset();
            studioStretch.reset();
            bendStretch.reset();
        }
        smoothedShiftSemitones = 0.0f;
        lastMode = -1;
        wasActive = false;
        wasBendActive = false;
        detectedMidiAtomic.store(0.0f, std::memory_order_relaxed);
        targetMidiAtomic.store(0.0f, std::memory_order_relaxed);
        correctionCentsAtomic.store(0.0f, std::memory_order_relaxed);
        voicedAtomic.store(false, std::memory_order_relaxed);
    }

    int getLatencySamples(bool tuneOn, int mode) const noexcept
    {
        if (! tuneOn || ! prepared)
            return 0;

        if (mode == 0)
            return liveStretch.inputLatency() + liveStretch.outputLatency();
        return studioStretch.inputLatency() + studioStretch.outputLatency();
    }

    const PitchDetector& getPitchDetector() const noexcept { return pitchDetector; }
    PitchDetector& getPitchDetectorMutable() noexcept { return pitchDetector; }

    void process(juce::AudioBuffer<float>& stereoBuffer, int numSamples, const TuneParams& p)
    {
        if (numSamples <= 0 || ! prepared)
            return;

        // Always feed pitch detector on dry mono sum so AI analyzer & UI stay live even if Tune is bypassed
        const float* inL = stereoBuffer.getReadPointer(0);
        const float* inR = stereoBuffer.getReadPointer(stereoBuffer.getNumChannels() > 1 ? 1 : 0);
        for (int i = 0; i < numSamples; ++i)
            monoBuf[static_cast<size_t>(i)] = 0.5f * (inL[i] + inR[i]);

        pitchDetector.pushSamples(monoBuf.data(), numSamples);
        const PitchEstimate est = pitchDetector.getEstimate();
        voicedAtomic.store(est.voiced, std::memory_order_relaxed);

        if (! p.active)
        {
            wasActive = false;
            wasBendActive = false;
            detectedMidiAtomic.store(est.voiced ? est.midiNote : 0.0f, std::memory_order_relaxed);
            targetMidiAtomic.store(est.voiced ? est.midiNote : 0.0f, std::memory_order_relaxed);
            correctionCentsAtomic.store(0.0f, std::memory_order_relaxed);
            return;
        }

        if (! wasActive)
        {
            liveStretch.reset();
            studioStretch.reset();
            bendStretch.reset();
            smoothedShiftSemitones = 0.0f;
            wasActive = true;
            lastMode = p.mode;
        }
        else if (p.mode != lastMode)
        {
            if (p.mode == 0)
                liveStretch.reset();
            else
                studioStretch.reset();
            lastMode = p.mode;
        }

        const float speedNorm = std::clamp(p.retuneSpeed / 100.0f, 0.0f, 1.0f);

        float targetShift = 0.0f;
        float targetMidi = est.midiNote;

        if (est.voiced && est.frequencyHz > 65.0f)
        {
            targetMidi = PitchDetector::snapMidiToScale(est.midiNote, p.keyIndex, p.scaleIndex);
            const float rawDelta = std::clamp(targetMidi - est.midiNote, -5.0f, 5.0f);

            // At low retuneSpeed, preserve natural vibrato/expression (soft pull); at high speed, full lock
            const float pullStrength = 0.25f + 0.75f * std::pow(speedNorm, 0.65f);
            targetShift = rawDelta * pullStrength;
            if (speedNorm < 0.01f)
                targetShift = 0.0f;
        }
        else
        {
            // Gently decay shift toward 0 during unvoiced consonants/silence
            targetShift = 0.0f;
        }

        // Time-constant smoothing based on retune speed: 150 ms (natural) down to 2 ms (hard-tune)
        const float timeConstSec = 0.002f + (1.0f - speedNorm) * (1.0f - speedNorm) * 0.148f;
        const float blockDt = static_cast<float>(numSamples) / static_cast<float>(sampleRate);
        const float alpha = 1.0f - std::exp(-blockDt / std::max(0.001f, timeConstSec));

        smoothedShiftSemitones += alpha * (targetShift - smoothedShiftSemitones);
        if (! std::isfinite(smoothedShiftSemitones))
            smoothedShiftSemitones = 0.0f;
        smoothedShiftSemitones = std::clamp(smoothedShiftSemitones, -6.0f, 6.0f);

        detectedMidiAtomic.store(est.voiced ? est.midiNote : 0.0f, std::memory_order_relaxed);
        targetMidiAtomic.store(est.voiced ? targetMidi : 0.0f, std::memory_order_relaxed);
        correctionCentsAtomic.store(smoothedShiftSemitones * 100.0f, std::memory_order_relaxed);

        // Copy input to non-aliasing scratchIn
        for (int ch = 0; ch < 2; ++ch)
            scratchIn.copyFrom(ch, 0, stereoBuffer, ch, 0, numSamples);

        auto& activeStretch = (p.mode == 0) ? liveStretch : studioStretch;
        activeStretch.setTransposeSemitones(smoothedShiftSemitones);
        activeStretch.setFormantSemitones(0.0f, true);
        activeStretch.setFormantBase(est.voiced ? est.frequencyHz : 0.0f);

        auto* inPtrs  = scratchIn.getArrayOfReadPointers();
        auto* outPtrs = scratchOut.getArrayOfWritePointers();
        activeStretch.process(inPtrs, numSamples, outPtrs, numSamples);

        for (int ch = 0; ch < 2; ++ch)
            stereoBuffer.copyFrom(ch, 0, scratchOut, ch, 0, numSamples);

        // Optional Octave Bend layer (-1 Oct or +1 Oct with independent Formant & Mix)
        const bool bendEnabled = (p.bendOctave != 1) && (p.bendMix > 0.05f);
        if (bendEnabled)
        {
            if (! wasBendActive)
            {
                bendStretch.reset();
                wasBendActive = true;
            }
            const float octSemitones = (p.bendOctave == 0) ? -12.0f : 12.0f;
            bendStretch.setTransposeSemitones(octSemitones);
            bendStretch.setFormantSemitones(p.bendFormant, true);
            bendStretch.setFormantBase(est.voiced ? est.frequencyHz : 0.0f);

            // Feed tuned signal into bendStretch
            for (int ch = 0; ch < 2; ++ch)
                scratchIn.copyFrom(ch, 0, stereoBuffer, ch, 0, numSamples);

            auto* bIn  = scratchIn.getArrayOfReadPointers();
            auto* bOut = bendOut.getArrayOfWritePointers();
            bendStretch.process(bIn, numSamples, bOut, numSamples);

            const float mix = std::clamp(p.bendMix / 100.0f, 0.0f, 1.0f);
            const float mainGain = 1.0f - 0.35f * mix;
            for (int ch = 0; ch < 2; ++ch)
            {
                float* dst = stereoBuffer.getWritePointer(ch);
                const float* b = bendOut.getReadPointer(ch);
                for (int i = 0; i < numSamples; ++i)
                    dst[i] = dst[i] * mainGain + b[i] * mix;
            }
        }
        else
        {
            wasBendActive = false;
        }
    }

    float getDetectedMidi() const noexcept    { return detectedMidiAtomic.load(std::memory_order_relaxed); }
    float getTargetMidi() const noexcept      { return targetMidiAtomic.load(std::memory_order_relaxed); }
    float getCorrectionCents() const noexcept { return correctionCentsAtomic.load(std::memory_order_relaxed); }
    bool  isVoiced() const noexcept           { return voicedAtomic.load(std::memory_order_relaxed); }

private:
    double sampleRate = 48000.0;
    PitchDetector pitchDetector;

    signalsmith::stretch::SignalsmithStretch<float> liveStretch;
    signalsmith::stretch::SignalsmithStretch<float> studioStretch;
    signalsmith::stretch::SignalsmithStretch<float> bendStretch;

    std::vector<float> monoBuf;
    juce::AudioBuffer<float> scratchIn;
    juce::AudioBuffer<float> scratchOut;
    juce::AudioBuffer<float> bendOut;

    float smoothedShiftSemitones = 0.0f;
    int lastMode = -1;
    bool prepared = false;
    bool wasActive = false;
    bool wasBendActive = false;

    std::atomic<float> detectedMidiAtomic { 0.0f };
    std::atomic<float> targetMidiAtomic { 0.0f };
    std::atomic<float> correctionCentsAtomic { 0.0f };
    std::atomic<bool>  voicedAtomic { false };
};

} // namespace voxcraft::dsp
