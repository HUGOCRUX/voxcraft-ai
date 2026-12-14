#pragma once

#include "PitchDetector.h"
#include <signalsmith-stretch/signalsmith-stretch.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace voxcraft::dsp
{

struct TuneParams
{
    bool  active       = true;
    int   mode         = 0;     // 0 = Live (Pitch-Sync Time-Domain), 1 = Studio (Spectral Formant-Preserving)
    int   keyIndex     = 0;     // 0..11 (C..B)
    int   scaleIndex   = 0;     // 0 = Chromatic, 1 = Major, 2 = Minor
    float retuneSpeed  = 35.0f; // 0..100 %
    int   bendOctave   = 1;     // 0 = -1 Oct, 1 = Off, 2 = +1 Oct
    float bendFormant  = 0.0f;  // -12..+12 semitones
    float bendMix      = 0.0f;  // 0..100 %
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
    static constexpr int kLiveBufSize = 8192;
    static constexpr int kLiveBufMask = kLiveBufSize - 1;
    static constexpr int kTraceCapacity = 128;

    void prepare(double newSampleRate, int maxBlockSize)
    {
        sampleRate = std::max(8000.0, newSampleRate);
        const int bufLen = std::max(kMaxChunk, maxBlockSize);

        pitchDetector.prepare(sampleRate);

        // Live mode: Pitch-Synchronous Dual-Tap OLA Time-Domain Shifter (~14 ms aligned latency)
        liveLatencySamples = std::max(128, static_cast<int>(std::round(sampleRate * 0.014)));
        for (int ch = 0; ch < 2; ++ch)
            liveDelayBuf[ch].assign(static_cast<size_t>(kLiveBufSize), 0.0f);

        // Studio mode: Signalsmith Stretch with calibrated 64 ms spectral window (~15.6 Hz bin resolution)
        const int studioBlock    = std::max(2048, static_cast<int>(std::round(sampleRate * 0.064)));
        const int studioInterval = std::max(512, studioBlock / 4);
        studioStretch.configure(2, studioBlock, studioInterval, true);

        const int bendBlock    = std::max(1536, static_cast<int>(std::round(sampleRate * 0.048)));
        const int bendInterval = std::max(384, bendBlock / 4);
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
            studioStretch.reset();
            bendStretch.reset();
            for (int ch = 0; ch < 2; ++ch)
                std::fill(liveDelayBuf[ch].begin(), liveDelayBuf[ch].end(), 0.0f);
        }

        liveWritePos = 0;
        livePhaseA = 0.0f;
        const float defGrain = std::clamp(static_cast<float>(sampleRate * 0.014), 120.0f,
                                          std::max(140.0f, 2.0f * static_cast<float>(liveLatencySamples - 32)));
        liveGrainLenA = defGrain;
        liveGrainLenB = defGrain;
        liveVoiceBlend = 0.0f;

        smoothedShiftSemitones = 0.0f;
        slowPitchCenterMidi = 0.0f;
        lastSnappedMidi = 0.0f;
        voicingSmooth = 0.0f;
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
            return liveLatencySamples;
        return studioStretch.inputLatency() + studioStretch.outputLatency();
    }

    const PitchDetector& getPitchDetector() const noexcept { return pitchDetector; }
    PitchDetector& getPitchDetectorMutable() noexcept { return pitchDetector; }

    void process(juce::AudioBuffer<float>& stereoBuffer, int numSamples, const TuneParams& p)
    {
        if (numSamples <= 0 || ! prepared)
            return;

        // Always feed pitch detector on dry mono sum so AI analyzer & UI stay live even if Tune is off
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
            lastSnappedMidi = 0.0f;
            slowPitchCenterMidi = est.voiced ? est.midiNote : 0.0f;
            detectedMidiAtomic.store(est.voiced ? est.midiNote : 0.0f, std::memory_order_relaxed);
            targetMidiAtomic.store(est.voiced ? est.midiNote : 0.0f, std::memory_order_relaxed);
            correctionCentsAtomic.store(0.0f, std::memory_order_relaxed);
            pushPitchTrace(est.voiced ? est.midiNote : 0.0f, est.voiced ? est.midiNote : 0.0f, est.voiced);
            return;
        }

        if (! wasActive)
        {
            studioStretch.reset();
            bendStretch.reset();
            for (int ch = 0; ch < 2; ++ch)
                std::fill(liveDelayBuf[ch].begin(), liveDelayBuf[ch].end(), 0.0f);
            liveWritePos = 0;
            livePhaseA = 0.0f;
            liveVoiceBlend = 0.0f;
            smoothedShiftSemitones = 0.0f;
            slowPitchCenterMidi = est.voiced ? est.midiNote : 0.0f;
            lastSnappedMidi = 0.0f;
            voicingSmooth = 0.0f;
            wasActive = true;
            lastMode = p.mode;
        }
        else if (p.mode != lastMode)
        {
            if (p.mode == 0)
            {
                for (int ch = 0; ch < 2; ++ch)
                    std::fill(liveDelayBuf[ch].begin(), liveDelayBuf[ch].end(), 0.0f);
                liveWritePos = 0;
                livePhaseA = 0.0f;
            }
            else
            {
                studioStretch.reset();
            }
            lastMode = p.mode;
        }

        const float speedNorm = std::clamp(p.retuneSpeed / 100.0f, 0.0f, 1.0f);
        const float blockDt   = static_cast<float>(numSamples) / static_cast<float>(sampleRate);

        // Smooth voicing gate so unvoiced consonants (S/T/P) crossfade back cleanly
        const float vTarget = (est.voiced && est.frequencyHz > 58.0f) ? 1.0f : 0.0f;
        const float vTc = (vTarget > voicingSmooth) ? 0.008f : 0.025f;
        voicingSmooth += (1.0f - std::exp(-blockDt / vTc)) * (vTarget - voicingSmooth);

        float targetShift = 0.0f;
        float targetMidi = est.midiNote;

        if (est.voiced && est.frequencyHz > 58.0f)
        {
            targetMidi = PitchDetector::snapMidiToScaleWithHysteresis(
                est.midiNote, p.keyIndex, p.scaleIndex, lastSnappedMidi, 0.18f);

            // Track slow pitch center to distinguish natural vibrato from real pitch drift
            if (slowPitchCenterMidi <= 0.0f || std::abs(est.midiNote - slowPitchCenterMidi) > 2.0f)
                slowPitchCenterMidi = est.midiNote;
            else
                slowPitchCenterMidi += (1.0f - std::exp(-blockDt / 0.110f)) * (est.midiNote - slowPitchCenterMidi);

            const float vibratoOffset = est.midiNote - slowPitchCenterMidi;
            // Preserve vibrato gently at speeds <= 75%, lock hard above 80%
            const float vibPreserve = std::clamp((0.80f - speedNorm) / 0.80f, 0.0f, 1.0f) * 0.72f;
            const float desiredMidi = targetMidi + vibratoOffset * vibPreserve;

            const float rawDelta = std::clamp(desiredMidi - est.midiNote, -5.0f, 5.0f);
            const float pullStrength = 0.30f + 0.70f * std::pow(speedNorm, 0.62f);
            targetShift = (speedNorm < 0.01f) ? 0.0f : (rawDelta * pullStrength);
        }
        else
        {
            targetShift = 0.0f;
        }

        // Smooth pitch correction trajectory: 140 ms (natural) -> 1.8 ms (hard-tune)
        const float timeConstSec = 0.0018f + (1.0f - speedNorm) * (1.0f - speedNorm) * 0.138f;
        const float alpha = 1.0f - std::exp(-blockDt / std::max(0.001f, timeConstSec));

        smoothedShiftSemitones += alpha * (targetShift - smoothedShiftSemitones);
        if (! std::isfinite(smoothedShiftSemitones))
            smoothedShiftSemitones = 0.0f;

        const float activeShift = std::clamp(smoothedShiftSemitones * voicingSmooth, -6.0f, 6.0f);

        detectedMidiAtomic.store(est.voiced ? est.midiNote : 0.0f, std::memory_order_relaxed);
        targetMidiAtomic.store(est.voiced ? targetMidi : 0.0f, std::memory_order_relaxed);
        correctionCentsAtomic.store(activeShift * 100.0f, std::memory_order_relaxed);
        pushPitchTrace(est.voiced ? est.midiNote : 0.0f, est.voiced ? targetMidi : 0.0f, est.voiced);

        if (p.mode == 0)
        {
            processLivePitchSync(stereoBuffer, numSamples, activeShift, est);
        }
        else
        {
            for (int ch = 0; ch < 2; ++ch)
                scratchIn.copyFrom(ch, 0, stereoBuffer, ch, 0, numSamples);

            studioStretch.setTransposeSemitones(activeShift);
            studioStretch.setFormantSemitones(0.0f, true);
            studioStretch.setFormantBase(est.voiced ? est.frequencyHz : 0.0f);

            auto* inPtrs  = scratchIn.getArrayOfReadPointers();
            auto* outPtrs = scratchOut.getArrayOfWritePointers();
            studioStretch.process(inPtrs, numSamples, outPtrs, numSamples);

            for (int ch = 0; ch < 2; ++ch)
                stereoBuffer.copyFrom(ch, 0, scratchOut, ch, 0, numSamples);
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
            bendStretch.setTransposeSemitones(octSemitones);
            bendStretch.setFormantSemitones(p.bendFormant, true);
            bendStretch.setFormantBase(est.voiced ? est.frequencyHz : 0.0f);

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

    inline float readLiveTap(int ch, float delaySamp) const noexcept
    {
        const float maxD = static_cast<float>(kLiveBufSize - 4);
        const float d = std::clamp(delaySamp, 2.0f, maxD);
        float rp = static_cast<float>(liveWritePos) - d;
        while (rp < 0.0f) rp += static_cast<float>(kLiveBufSize);
        const int i0 = static_cast<int>(rp) & kLiveBufMask;
        const int i1 = (i0 + 1) & kLiveBufMask;
        const float frac = rp - std::floor(rp);
        const auto& buf = liveDelayBuf[static_cast<size_t>(ch)];
        return buf[static_cast<size_t>(i0)] * (1.0f - frac) + buf[static_cast<size_t>(i1)] * frac;
    }

    void processLivePitchSync(juce::AudioBuffer<float>& buffer, int numSamples, float shiftSemitones, const PitchEstimate& est) noexcept
    {
        const int numCh = std::min(2, buffer.getNumChannels());
        float* ch0 = buffer.getWritePointer(0);
        float* ch1 = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;

        // Lock grain length to an EVEN multiple (2*m) of pitch period T0 so Tap A & Tap B (separated by 0.5*grain)
        // are an exact integer multiple of T0 apart and sum coherently in phase with zero hollowing!
        const float maxGrain = std::max(140.0f, 2.0f * static_cast<float>(liveLatencySamples - 32));
        const float minGrain = std::min(maxGrain * 0.7f, static_cast<float>(sampleRate * 0.0075));
        float targetGrainLen = std::clamp(static_cast<float>(sampleRate * 0.014), minGrain, maxGrain);

        if (est.voiced && est.frequencyHz > 58.0f)
        {
            const float periodT0 = static_cast<float>(sampleRate) / est.frequencyHz;
            int evenMult = 2;
            while (static_cast<float>(evenMult) * periodT0 < minGrain && static_cast<float>(evenMult + 2) * periodT0 <= maxGrain)
                evenMult += 2;
            targetGrainLen = std::clamp(static_cast<float>(evenMult) * periodT0, minGrain, maxGrain);
        }

        const float pitchRatio = std::pow(2.0f, std::clamp(shiftSemitones, -6.0f, 6.0f) / 12.0f);
        const float blendTarget = (est.voiced && std::abs(shiftSemitones) > 0.015f) ? 1.0f : 0.0f;
        const float blendAtk = 1.0f - std::exp(-1.0f / (0.008f * static_cast<float>(sampleRate)));
        const float blendRel = 1.0f - std::exp(-1.0f / (0.022f * static_cast<float>(sampleRate)));
        const float baseDelay = static_cast<float>(liveLatencySamples);
        constexpr float kPi = 3.1415926535f;

        for (int i = 0; i < numSamples; ++i)
        {
            const float inL = ch0[i];
            const float inR = ch1 ? ch1[i] : inL;

            liveDelayBuf[0][static_cast<size_t>(liveWritePos)] = inL;
            liveDelayBuf[1][static_cast<size_t>(liveWritePos)] = inR;

            const float dryDelayedL = liveDelayBuf[0][static_cast<size_t>((liveWritePos - liveLatencySamples + kLiveBufSize) & kLiveBufMask)];
            const float dryDelayedR = liveDelayBuf[1][static_cast<size_t>((liveWritePos - liveLatencySamples + kLiveBufSize) & kLiveBufMask)];

            const float prevPhaseA = livePhaseA;
            float prevPhaseB = prevPhaseA + 0.5f;
            if (prevPhaseB >= 1.0f) prevPhaseB -= 1.0f;

            const float avgGrain = 0.5f * (liveGrainLenA + liveGrainLenB);
            const float phaseInc = (1.0f - pitchRatio) / std::max(64.0f, avgGrain);

            livePhaseA += phaseInc;
            if (livePhaseA >= 1.0f)
            {
                livePhaseA -= 1.0f;
                liveGrainLenA = targetGrainLen;
            }
            else if (livePhaseA < 0.0f)
            {
                livePhaseA += 1.0f;
                liveGrainLenA = targetGrainLen;
            }

            float phaseB = livePhaseA + 0.5f;
            if (phaseB >= 1.0f) phaseB -= 1.0f;

            // Update grainLenB cleanly only when Tap B passes zero-weight boundary
            if ((phaseInc > 0.0f && phaseB < prevPhaseB) || (phaseInc < 0.0f && phaseB > prevPhaseB))
                liveGrainLenB = targetGrainLen;

            const float sinA = std::sin(kPi * livePhaseA);
            const float sinB = std::sin(kPi * phaseB);
            const float wA = sinA * sinA;
            const float wB = sinB * sinB;

            const float delayA = baseDelay + (livePhaseA - 0.5f) * liveGrainLenA;
            const float delayB = baseDelay + (phaseB - 0.5f) * liveGrainLenB;

            const float wetL = readLiveTap(0, delayA) * wA + readLiveTap(0, delayB) * wB;
            const float wetR = ch1 ? (readLiveTap(1, delayA) * wA + readLiveTap(1, delayB) * wB) : wetL;

            liveVoiceBlend += ((blendTarget > liveVoiceBlend) ? blendAtk : blendRel) * (blendTarget - liveVoiceBlend);

            ch0[i] = dryDelayedL * (1.0f - liveVoiceBlend) + wetL * liveVoiceBlend;
            if (ch1) ch1[i] = dryDelayedR * (1.0f - liveVoiceBlend) + wetR * liveVoiceBlend;

            liveWritePos = (liveWritePos + 1) & kLiveBufMask;
        }
    }

    double sampleRate = 48000.0;
    PitchDetector pitchDetector;

    std::array<std::vector<float>, 2> liveDelayBuf;
    int liveWritePos = 0;
    int liveLatencySamples = 672;
    float livePhaseA = 0.0f;
    float liveGrainLenA = 672.0f;
    float liveGrainLenB = 672.0f;
    float liveVoiceBlend = 0.0f;

    signalsmith::stretch::SignalsmithStretch<float> studioStretch;
    signalsmith::stretch::SignalsmithStretch<float> bendStretch;

    std::vector<float> monoBuf;
    juce::AudioBuffer<float> scratchIn;
    juce::AudioBuffer<float> scratchOut;
    juce::AudioBuffer<float> bendOut;

    float smoothedShiftSemitones = 0.0f;
    float slowPitchCenterMidi = 0.0f;
    float lastSnappedMidi = 0.0f;
    float voicingSmooth = 0.0f;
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
