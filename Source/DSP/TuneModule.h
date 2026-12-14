#pragma once

#include "PitchDetector.h"
#include <signalsmith-stretch/signalsmith-stretch.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace voxcraft::dsp
{

struct TuneParams
{
    bool     active         = true;
    int      mode           = 1;     // 0 = Live (Signalsmith 22 ms Formant-Preserving), 1 = Studio (Signalsmith 64 ms 6x-Overlap HQ)
    int      keyIndex       = 0;     // 0..11 (C..B)
    int      scaleIndex     = 0;     // 0..10 (11 scales including Custom)
    float    retuneSpeed    = 28.0f; // 0..100 %
    float    humanize       = 48.0f; // 0..100 %
    float    flexTune       = 35.0f; // 0..100 %
    float    naturalVibrato = 65.0f; // 0..100 %
    float    correctionMix  = 85.0f; // 0..100 %
    float    voiceFormant   = 0.0f;  // -12..+12 st
    float    detuneCents    = 0.0f;  // -50..+50 ct
    int      voiceType      = 0;     // 0=Auto, 1=Soprano, 2=Alto/Tenor, 3=Low Male
    uint16_t noteMask       = 0x0FFFu;
    float    referenceA4Hz  = 440.0f;
    int      bendOctave     = 1;     // 0 = -1 Oct, 1 = Off, 2 = +1 Oct
    float    bendFormant    = 0.0f;  // -12..+12 semitones
    float    bendMix        = 0.0f;  // 0..100 %
};

struct PitchTracePoint
{
    float detectedMidi = 0.0f;
    float targetMidi   = 0.0f;
    bool  voiced       = false;
};

class TuneModule
{
public:
    static constexpr int kMaxChunk = 512;
    static constexpr int kTraceCapacity = 128;

    void prepare(double newSampleRate, int maxBlockSize)
    {
        sampleRate = std::max(8000.0, newSampleRate);
        const int bufLen = std::max(kMaxChunk, maxBlockSize);

        pitchDetector.prepare(sampleRate);

        // Live Mode: Low-latency spectral formant-preserving (~30 ms window, 4x overlap, clean fundamental tracking)
        const int liveBlock    = std::max(768, static_cast<int>(std::round(sampleRate * 0.030)));
        const int liveInterval = std::max(192, liveBlock / 4);
        liveStretch.configure(2, liveBlock, liveInterval, false);

        // Studio Mode: High-resolution post-recording & live-capable (~64 ms window, 6x overlap for silky vocal formants)
        const int studioBlock    = std::max(2048, static_cast<int>(std::round(sampleRate * 0.064)));
        const int studioInterval = std::max(256, studioBlock / 6);
        studioStretch.configure(2, studioBlock, studioInterval, false);

        // Octave Harmony Bend layer
        const int bendBlock    = std::max(1536, static_cast<int>(std::round(sampleRate * 0.048)));
        const int bendInterval = std::max(384, bendBlock / 4);
        bendStretch.configure(2, bendBlock, bendInterval, false);

        dryDelayLen = std::max(8192, studioStretch.inputLatency() + studioStretch.outputLatency() + 512);
        dryAlignDelay[0].assign(static_cast<size_t>(dryDelayLen), 0.0f);
        dryAlignDelay[1].assign(static_cast<size_t>(dryDelayLen), 0.0f);

        monoBuf.assign(static_cast<size_t>(bufLen), 0.0f);
        scratchIn.setSize(2, bufLen, false, true, true);
        scratchOut.setSize(2, bufLen, false, true, true);
        prevModeOut.setSize(2, bufLen, false, true, true);
        dryAligned.setSize(2, bufLen, false, true, true);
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
            std::fill(dryAlignDelay[0].begin(), dryAlignDelay[0].end(), 0.0f);
            std::fill(dryAlignDelay[1].begin(), dryAlignDelay[1].end(), 0.0f);
        }

        dryWritePos = 0;
        modeXfadeTotal = 0;
        modeXfadePos = 0;
        prevXfadeMode = -1;

        smoothedShiftSemitones = 0.0f;
        smoothedFormantSemitones = 0.0f;
        slowPitchCenterMidi = 0.0f;
        lastSnappedMidi = 0.0f;
        prevHeldSnappedMidi = 0.0f;
        noteHoldSec = 0.0f;
        voicingSmooth = 0.0f;
        wetBlendSmooth = 0.0f;
        lastMode = -1;
        wasActive = false;
        wasBendActive = false;

        detectedMidiAtomic.store(0.0f, std::memory_order_relaxed);
        targetMidiAtomic.store(0.0f, std::memory_order_relaxed);
        correctionCentsAtomic.store(0.0f, std::memory_order_relaxed);
        voicedAtomic.store(false, std::memory_order_relaxed);

        for (auto& pt : pitchTrace)
            pt = {};
        traceWriteIndex.store(0, std::memory_order_relaxed);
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

        pitchDetector.setVoiceType(p.voiceType);

        // Always feed pitch detector on dry mono sum so AI analyzer & UI stay live even if Tune is off
        const float* inL = stereoBuffer.getReadPointer(0);
        const float* inR = stereoBuffer.getReadPointer(stereoBuffer.getNumChannels() > 1 ? 1 : 0);
        for (int i = 0; i < numSamples; ++i)
            monoBuf[static_cast<size_t>(i)] = 0.5f * (inL[i] + inR[i]);

        pitchDetector.pushSamples(monoBuf.data(), numSamples);
        const PitchEstimate rawEst = pitchDetector.getEstimate();
        const float refA4 = std::clamp(p.referenceA4Hz, 415.0f, 465.0f);
        const float midiInRef = (rawEst.voiced && rawEst.frequencyHz > 52.0f)
            ? PitchDetector::hzToMidi(rawEst.frequencyHz, refA4)
            : 0.0f;
        voicedAtomic.store(rawEst.voiced, std::memory_order_relaxed);

        if (! p.active)
        {
            wasActive = false;
            wasBendActive = false;
            modeXfadeTotal = 0;
            modeXfadePos = 0;
            prevXfadeMode = -1;
            lastSnappedMidi = 0.0f;
            prevHeldSnappedMidi = 0.0f;
            noteHoldSec = 0.0f;
            slowPitchCenterMidi = rawEst.voiced ? midiInRef : 0.0f;
            detectedMidiAtomic.store(rawEst.voiced ? midiInRef : 0.0f, std::memory_order_relaxed);
            targetMidiAtomic.store(rawEst.voiced ? midiInRef : 0.0f, std::memory_order_relaxed);
            correctionCentsAtomic.store(0.0f, std::memory_order_relaxed);
            pushPitchTrace(rawEst.voiced ? midiInRef : 0.0f, rawEst.voiced ? midiInRef : 0.0f, rawEst.voiced);
            return;
        }

        const int mode = (p.mode == 0) ? 0 : 1;
        if (! wasActive)
        {
            liveStretch.reset();
            studioStretch.reset();
            bendStretch.reset();
            std::fill(dryAlignDelay[0].begin(), dryAlignDelay[0].end(), 0.0f);
            std::fill(dryAlignDelay[1].begin(), dryAlignDelay[1].end(), 0.0f);
            dryWritePos = 0;
            modeXfadeTotal = 0;
            modeXfadePos = 0;
            prevXfadeMode = -1;

            smoothedShiftSemitones = 0.0f;
            smoothedFormantSemitones = p.voiceFormant;
            slowPitchCenterMidi = rawEst.voiced ? midiInRef : 0.0f;
            lastSnappedMidi = 0.0f;
            prevHeldSnappedMidi = 0.0f;
            noteHoldSec = 0.0f;
            voicingSmooth = 0.0f;
            wetBlendSmooth = 0.0f;
            wasActive = true;
            lastMode = mode;
        }
        else if (mode != lastMode)
        {
            // Trigger smooth 35 ms click-free crossfade from previous engine into new engine
            if (mode == 0)
                liveStretch.reset();
            else
                studioStretch.reset();

            prevXfadeMode = lastMode;
            modeXfadeTotal = std::max(64, static_cast<int>(std::round(sampleRate * 0.035)));
            modeXfadePos = 0;
            lastMode = mode;
        }

        const int currentLat = std::clamp(getLatencySamples(true, mode), 0, dryDelayLen - 2);
        const int numInCh = stereoBuffer.getNumChannels();
        for (int i = 0; i < numSamples; ++i)
        {
            const float dL = stereoBuffer.getSample(0, i);
            const float dR = (numInCh > 1) ? stereoBuffer.getSample(1, i) : dL;
            scratchIn.setSample(0, i, dL);
            scratchIn.setSample(1, i, dR);

            dryAlignDelay[0][static_cast<size_t>(dryWritePos)] = dL;
            dryAlignDelay[1][static_cast<size_t>(dryWritePos)] = dR;
            const int rPos = (dryWritePos - currentLat + dryDelayLen) % dryDelayLen;
            dryAligned.setSample(0, i, dryAlignDelay[0][static_cast<size_t>(rPos)]);
            dryAligned.setSample(1, i, dryAlignDelay[1][static_cast<size_t>(rPos)]);
            dryWritePos = (dryWritePos + 1) % dryDelayLen;
        }

        const float speedNorm = std::clamp(p.retuneSpeed / 100.0f, 0.0f, 1.0f);
        const float blockDt   = static_cast<float>(numSamples) / static_cast<float>(sampleRate);

        // Smooth voicing gate so unvoiced consonants (S/T/P/breath) crossfade back cleanly
        const float vTarget = (rawEst.voiced && rawEst.frequencyHz > 52.0f) ? 1.0f : 0.0f;
        const float vTc = (vTarget > voicingSmooth) ? 0.008f : 0.025f;
        voicingSmooth += (1.0f - std::exp(-blockDt / vTc)) * (vTarget - voicingSmooth);

        float targetShift = 0.0f;
        float displayTargetMidi = midiInRef;

        if (rawEst.voiced && rawEst.frequencyHz > 52.0f)
        {
            const float snappedMidi = PitchDetector::snapMidiToScaleWithHysteresis(
                midiInRef, p.keyIndex, p.scaleIndex, p.noteMask, lastSnappedMidi, 0.16f);

            if (prevHeldSnappedMidi > 0.0f && std::abs(snappedMidi - prevHeldSnappedMidi) < 0.25f)
            {
                noteHoldSec = std::min(4.0f, noteHoldSec + blockDt);
            }
            else
            {
                prevHeldSnappedMidi = snappedMidi;
                noteHoldSec = 0.0f;
            }

            displayTargetMidi = snappedMidi + (p.detuneCents / 100.0f);

            // Track slow pitch center to preserve natural vibrato instead of crushing it flat
            if (slowPitchCenterMidi <= 0.0f || std::abs(midiInRef - slowPitchCenterMidi) > 2.0f)
                slowPitchCenterMidi = midiInRef;
            else
                slowPitchCenterMidi += (1.0f - std::exp(-blockDt / 0.135f)) * (midiInRef - slowPitchCenterMidi);

            const float vibOffset = std::clamp(midiInRef - slowPitchCenterMidi, -1.2f, 1.2f);
            const float vibKeep = std::clamp(p.naturalVibrato / 100.0f, 0.0f, 1.0f)
                                * (1.0f - 0.85f * std::max(0.0f, (speedNorm - 0.78f) / 0.22f));

            const float desiredMidi = displayTargetMidi + vibOffset * vibKeep;
            float err = std::clamp(desiredMidi - midiInRef, -6.0f, 6.0f);

            // Flex-Tune dead-zone leaves subtle pitch scoops & expressive movement natural
            const float dz = (std::clamp(p.flexTune, 0.0f, 100.0f) / 100.0f) * 0.45f;
            if (dz > 0.01f)
            {
                const float aErr = std::abs(err);
                if (aErr <= dz)
                {
                    const float u = aErr / dz;
                    err *= (u * u) * 0.20f;
                }
                else if (aErr < dz * 1.8f)
                {
                    const float blend = (aErr - dz) / (dz * 0.8f);
                    const float inner = dz * 0.20f;
                    const float signE = (err >= 0.0f) ? 1.0f : -1.0f;
                    err = signE * (inner + blend * (aErr - inner));
                }
            }

            const float pullStrength = 0.22f + 0.78f * std::pow(speedNorm, 0.58f);
            targetShift = (speedNorm < 0.005f) ? 0.0f : (err * pullStrength);
        }
        else
        {
            noteHoldSec = 0.0f;
            targetShift = 0.0f;
        }

        // Smooth natural time constant (420 ms gentle -> 2 ms hard-tune), scaled by Humanize on held notes
        const float baseTau = 0.002f + std::pow(1.0f - speedNorm, 2.2f) * 0.418f;
        const float humNorm = std::clamp(p.humanize / 100.0f, 0.0f, 1.0f);
        const float humFactor = 1.0f + 5.0f * humNorm * std::clamp((noteHoldSec - 0.085f) / 0.20f, 0.0f, 1.0f);
        const float timeConstSec = baseTau * humFactor;
        const float alpha = 1.0f - std::exp(-blockDt / std::max(0.001f, timeConstSec));

        smoothedShiftSemitones += alpha * (targetShift - smoothedShiftSemitones);
        if (! std::isfinite(smoothedShiftSemitones))
            smoothedShiftSemitones = 0.0f;

        smoothedFormantSemitones += (1.0f - std::exp(-blockDt / 0.025f)) * (p.voiceFormant - smoothedFormantSemitones);

        const float activeShift = std::clamp(smoothedShiftSemitones * voicingSmooth, -6.0f, 6.0f);
        const float activeFormant = std::clamp(smoothedFormantSemitones, -12.0f, 12.0f);

        detectedMidiAtomic.store(rawEst.voiced ? midiInRef : 0.0f, std::memory_order_relaxed);
        targetMidiAtomic.store(rawEst.voiced ? displayTargetMidi : 0.0f, std::memory_order_relaxed);
        correctionCentsAtomic.store(activeShift * 100.0f, std::memory_order_relaxed);
        pushPitchTrace(rawEst.voiced ? midiInRef : 0.0f, rawEst.voiced ? displayTargetMidi : 0.0f, rawEst.voiced);

        // Normalized fundamental frequency (cycles/sample) + 8 kHz vocal tonality limit!
        const float normF0 = (rawEst.voiced && rawEst.frequencyHz > 52.0f)
            ? std::clamp(rawEst.frequencyHz / static_cast<float>(sampleRate), 0.0005f, 0.20f)
            : 0.0f;
        const float tonalityLimit = std::min(0.45f, 8000.0f / static_cast<float>(sampleRate));

        auto& activeStretch = (mode == 0) ? liveStretch : studioStretch;
        activeStretch.setTransposeSemitones(activeShift, tonalityLimit);
        activeStretch.setFormantSemitones(activeFormant, true); // always preserve formants relative to pitch shift!
        activeStretch.setFormantBase(normF0);

        auto* inPtrs  = scratchIn.getArrayOfReadPointers();
        auto* outPtrs = scratchOut.getArrayOfWritePointers();
        activeStretch.process(inPtrs, numSamples, outPtrs, numSamples);

        // Smooth 35 ms crossfade if switching between Live and Studio on the fly
        if (modeXfadeTotal > 0 && modeXfadePos < modeXfadeTotal && prevXfadeMode >= 0)
        {
            auto& oldStretch = (prevXfadeMode == 0) ? liveStretch : studioStretch;
            oldStretch.setTransposeSemitones(activeShift, tonalityLimit);
            oldStretch.setFormantSemitones(activeFormant, true);
            oldStretch.setFormantBase(normF0);
            auto* oldPtrs = prevModeOut.getArrayOfWritePointers();
            oldStretch.process(inPtrs, numSamples, oldPtrs, numSamples);

            for (int i = 0; i < numSamples; ++i)
            {
                const float xf = std::clamp(static_cast<float>(modeXfadePos) / static_cast<float>(modeXfadeTotal), 0.0f, 1.0f);
                for (int ch = 0; ch < 2; ++ch)
                {
                    const float newS = scratchOut.getSample(ch, i);
                    const float oldS = prevModeOut.getSample(ch, i);
                    scratchOut.setSample(ch, i, oldS * (1.0f - xf) + newS * xf);
                }
                if (modeXfadePos < modeXfadeTotal)
                    ++modeXfadePos;
            }
            if (modeXfadePos >= modeXfadeTotal)
                prevXfadeMode = -1;
        }

        // Smooth Correction Mix blend against latency-aligned dry vocal
        const bool bypassCorrectionOnly = (p.retuneSpeed < 0.5f && std::abs(activeFormant) < 0.05f);
        const float targetWet = bypassCorrectionOnly ? 0.0f : std::clamp(p.correctionMix / 100.0f, 0.0f, 1.0f);
        const float mixAlpha = 1.0f - std::exp(-blockDt / 0.015f);
        wetBlendSmooth += mixAlpha * (targetWet - wetBlendSmooth);

        for (int ch = 0; ch < 2; ++ch)
        {
            const float* w = scratchOut.getReadPointer(ch);
            const float* d = dryAligned.getReadPointer(ch);
            float* dst = stereoBuffer.getWritePointer(ch);
            for (int i = 0; i < numSamples; ++i)
                dst[i] = d[i] * (1.0f - wetBlendSmooth) + w[i] * wetBlendSmooth;
        }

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
            bendStretch.setTransposeSemitones(octSemitones, tonalityLimit);
            bendStretch.setFormantSemitones(p.bendFormant, true);
            bendStretch.setFormantBase(normF0);

            for (int ch = 0; ch < 2; ++ch)
                scratchIn.copyFrom(ch, 0, stereoBuffer, ch, 0, numSamples);

            auto* bIn  = scratchIn.getArrayOfReadPointers();
            auto* bOut = bendOut.getArrayOfWritePointers();
            bendStretch.process(bIn, numSamples, bOut, numSamples);

            const float mix = std::clamp(p.bendMix / 100.0f, 0.0f, 1.0f);
            const float mainGain = 1.0f - 0.30f * mix;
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

    void readPitchHistory(PitchTracePoint* dest, int count) const noexcept
    {
        const int n = std::min(count, kTraceCapacity);
        const uint32_t endIdx = traceWriteIndex.load(std::memory_order_acquire);
        const uint32_t start = endIdx - static_cast<uint32_t>(n);
        for (int i = 0; i < n; ++i)
            dest[i] = pitchTrace[(start + static_cast<uint32_t>(i)) & (kTraceCapacity - 1)];
    }

private:
    void pushPitchTrace(float detMidi, float tgtMidi, bool voiced) noexcept
    {
        const uint32_t idx = traceWriteIndex.load(std::memory_order_relaxed);
        pitchTrace[idx & (kTraceCapacity - 1)] = { detMidi, tgtMidi, voiced };
        traceWriteIndex.store(idx + 1, std::memory_order_release);
    }

    double sampleRate = 48000.0;
    PitchDetector pitchDetector;

    signalsmith::stretch::SignalsmithStretch<float> liveStretch;
    signalsmith::stretch::SignalsmithStretch<float> studioStretch;
    signalsmith::stretch::SignalsmithStretch<float> bendStretch;

    int dryDelayLen = 8192;
    int dryWritePos = 0;
    std::array<std::vector<float>, 2> dryAlignDelay;

    std::vector<float> monoBuf;
    juce::AudioBuffer<float> scratchIn;
    juce::AudioBuffer<float> scratchOut;
    juce::AudioBuffer<float> prevModeOut;
    juce::AudioBuffer<float> dryAligned;
    juce::AudioBuffer<float> bendOut;

    int modeXfadeTotal = 0;
    int modeXfadePos = 0;
    int prevXfadeMode = -1;

    float smoothedShiftSemitones = 0.0f;
    float smoothedFormantSemitones = 0.0f;
    float slowPitchCenterMidi = 0.0f;
    float lastSnappedMidi = 0.0f;
    float prevHeldSnappedMidi = 0.0f;
    float noteHoldSec = 0.0f;
    float voicingSmooth = 0.0f;
    float wetBlendSmooth = 0.0f;
    int lastMode = -1;
    bool prepared = false;
    bool wasActive = false;
    bool wasBendActive = false;

    std::array<PitchTracePoint, kTraceCapacity> pitchTrace {};
    std::atomic<uint32_t> traceWriteIndex { 0 };

    std::atomic<float> detectedMidiAtomic { 0.0f };
    std::atomic<float> targetMidiAtomic { 0.0f };
    std::atomic<float> correctionCentsAtomic { 0.0f };
    std::atomic<bool>  voicedAtomic { false };
};

} // namespace voxcraft::dsp
