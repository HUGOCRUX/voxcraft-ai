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
    int      mode           = 1;     // 0 = Live Ultra-Low Latency (~5 ms TD-PSOLA), 1 = Studio HQ (Signalsmith 64 ms 8x-Overlap)
    int      keyIndex       = 0;     // 0..11 (C..B)
    int      scaleIndex     = 0;     // 0..10 (11 scales including Custom)
    float    retuneSpeed    = 28.0f; // 0..100 %
    float    humanize       = 48.0f; // 0..100 %
    float    flexTune       = 35.0f; // 0..100 %
    float    naturalVibrato = 65.0f; // 0..100 %
    float    correctionMix  = 100.0f;// 0..100 % pitch pull intensity (series, zero dry/wet phasing)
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

// Pitch-synchronous dual-grain time-domain shifter for ~5 ms Live tracking (and aligned Live Octave Bend)
class LivePsolaShifter
{
public:
    void prepare(double newSampleRate)
    {
        sampleRate = std::max(8000.0, newSampleRate);
        baseLatencySamples = std::clamp(static_cast<int>(std::round(sampleRate * 0.0055)), 96, 360);
        ringLen = 8192;
        ring[0].assign(static_cast<size_t>(ringLen), 0.0f);
        ring[1].assign(static_cast<size_t>(ringLen), 0.0f);
        reset();
    }

    void reset() noexcept
    {
        std::fill(ring[0].begin(), ring[0].end(), 0.0f);
        std::fill(ring[1].begin(), ring[1].end(), 0.0f);
        writePos = 0;
        phaseMain = 0.5f;
        phaseBend = 0.5f;
        periodSmooth = static_cast<float>(sampleRate / 200.0);
        ratioSmooth = 1.0f;
    }

    int getLatencySamples() const noexcept { return baseLatencySamples; }

    void process(const juce::AudioBuffer<float>& inBuf,
                 juce::AudioBuffer<float>& outMainBuf,
                 juce::AudioBuffer<float>& outBendBuf,
                 int numSamples,
                 float shiftSemitones,
                 float estFreqHz,
                 bool bendEnabled,
                 int bendOctave,
                 float bendMixNorm)
    {
        const float targetRatio = std::pow(2.0f, std::clamp(shiftSemitones, -6.0f, 6.0f) / 12.0f);
        const float sr = static_cast<float>(sampleRate);
        const float minPeriod = sr / 900.0f;
        const float maxPeriod = sr / 72.0f;
        const float targetPeriod = (estFreqHz > 65.0f && estFreqHz < 950.0f)
            ? std::clamp(sr / estFreqHz, minPeriod, maxPeriod)
            : std::clamp(sr / 200.0f, minPeriod, maxPeriod);

        const float bendSemitones = (bendOctave == 0) ? -12.0f : 12.0f;
        const float bendRatio = std::pow(2.0f, std::clamp(shiftSemitones + bendSemitones, -18.0f, 18.0f) / 12.0f);

        const int inCh = inBuf.getNumChannels();
        const float* inL = inBuf.getReadPointer(0);
        const float* inR = inBuf.getReadPointer(inCh > 1 ? 1 : 0);
        float* mainL = outMainBuf.getWritePointer(0);
        float* mainR = outMainBuf.getWritePointer(1);
        float* bendL = bendEnabled ? outBendBuf.getWritePointer(0) : nullptr;
        float* bendR = bendEnabled ? outBendBuf.getWritePointer(1) : nullptr;

        const float ratioAlpha  = 1.0f - std::exp(-1.0f / (0.003f * sr));
        const float periodAlpha = 1.0f - std::exp(-1.0f / (0.035f * sr));
        constexpr float dMin = 4.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            ring[0][static_cast<size_t>(writePos)] = inL[i];
            ring[1][static_cast<size_t>(writePos)] = inR[i];

            ratioSmooth  += ratioAlpha * (targetRatio - ratioSmooth);
            periodSmooth += periodAlpha * (targetPeriod - periodSmooth);

            const float span = 2.0f * periodSmooth;
            const float dPhase = (1.0f - ratioSmooth) / std::max(32.0f, span);
            phaseMain += dPhase;
            phaseMain -= std::floor(phaseMain);
            const float phaseB = phaseMain + 0.5f - std::floor(phaseMain + 0.5f);

            const float delayA = std::clamp(dMin + phaseMain * span, 3.0f, static_cast<float>(ringLen - 6));
            const float delayB = std::clamp(dMin + phaseB    * span, 3.0f, static_cast<float>(ringLen - 6));

            const float wA = 0.5f - 0.5f * std::cos(6.283185307f * phaseMain);
            const float wB = 1.0f - wA;

            mainL[i] = readCubic(0, delayA) * wA + readCubic(0, delayB) * wB;
            mainR[i] = readCubic(1, delayA) * wA + readCubic(1, delayB) * wB;

            // Parallel period-aligned Octave Bend layer
            if (bendEnabled && bendMixNorm > 0.001f)
            {
                const float dPhaseBend = (1.0f - bendRatio) / std::max(32.0f, span);
                phaseBend += dPhaseBend;
                phaseBend -= std::floor(phaseBend);
                const float phaseBendB = phaseBend + 0.5f - std::floor(phaseBend + 0.5f);

                const float bDelayA = std::clamp(dMin + phaseBend  * span, 3.0f, static_cast<float>(ringLen - 6));
                const float bDelayB = std::clamp(dMin + phaseBendB * span, 3.0f, static_cast<float>(ringLen - 6));

                const float bwA = 0.5f - 0.5f * std::cos(6.283185307f * phaseBend);
                const float bwB = 1.0f - bwA;
                bendL[i] = readCubic(0, bDelayA) * bwA + readCubic(0, bDelayB) * bwB;
                bendR[i] = readCubic(1, bDelayA) * bwA + readCubic(1, bDelayB) * bwB;
            }

            writePos = (writePos + 1) % ringLen;
        }
    }

private:
    inline float readCubic(int ch, float delaySamp) const noexcept
    {
        const auto& buf = ring[static_cast<size_t>(ch)];
        float rp = static_cast<float>(writePos) - delaySamp;
        while (rp < 0.0f) rp += static_cast<float>(ringLen);
        const int i1 = static_cast<int>(rp) % ringLen;
        const int i0 = (i1 - 1 + ringLen) % ringLen;
        const int i2 = (i1 + 1) % ringLen;
        const int i3 = (i1 + 2) % ringLen;
        const float t = rp - std::floor(rp);

        const float y0 = buf[static_cast<size_t>(i0)];
        const float y1 = buf[static_cast<size_t>(i1)];
        const float y2 = buf[static_cast<size_t>(i2)];
        const float y3 = buf[static_cast<size_t>(i3)];

        const float c0 = y1;
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + c0;
    }

    double sampleRate = 48000.0;
    int baseLatencySamples = 264; // ~5.5 ms @ 48 kHz
    int ringLen = 8192;
    std::array<std::vector<float>, 2> ring;
    int writePos = 0;

    float phaseMain = 0.5f;
    float phaseBend = 0.5f;
    float periodSmooth = 240.0f;
    float ratioSmooth = 1.0f;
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

        // Live Mode: Ultra-low-latency (~5 ms) pitch-synchronous time-domain shifter
        liveShifter.prepare(sampleRate);

        // Studio HQ Mode: 64 ms window, 8x overlap Signalsmith Stretch (with identical aligned Bend stretcher!)
        const int studioBlock    = std::max(2048, static_cast<int>(std::round(sampleRate * 0.064)));
        const int studioInterval = std::max(256, studioBlock / 8);
        studioStretch.configure(2, studioBlock, studioInterval, false);
        bendStretch.configure(2, studioBlock, studioInterval, false);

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
            liveShifter.reset();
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
        smoothedNormF0 = 0.0f;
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
            return liveShifter.getLatencySamples();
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
            liveShifter.reset();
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
            smoothedNormF0 = 0.0f;
            slowPitchCenterMidi = rawEst.voiced ? midiInRef : 0.0f;
            lastSnappedMidi = 0.0f;
            prevHeldSnappedMidi = 0.0f;
            noteHoldSec = 0.0f;
            voicingSmooth = 0.0f;
            wetBlendSmooth = 1.0f;
            wasActive = true;
            lastMode = mode;
        }
        else if (mode != lastMode)
        {
            if (mode == 0)
                liveShifter.reset();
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

        const float speedNorm    = std::clamp(p.retuneSpeed / 100.0f, 0.0f, 1.0f);
        const float intensityNorm = std::clamp(p.correctionMix / 100.0f, 0.0f, 1.0f);
        const float blockDt      = static_cast<float>(numSamples) / static_cast<float>(sampleRate);

        // Smooth voicing gate so unvoiced consonants crossfade cleanly without phase artifacts
        const float vTarget = (rawEst.voiced && rawEst.frequencyHz > 52.0f) ? 1.0f : 0.0f;
        const float vTc = (vTarget > voicingSmooth) ? 0.008f : 0.024f;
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

            // Track slow pitch center to preserve expressive vibrato smoothly up to high speeds
            if (slowPitchCenterMidi <= 0.0f || std::abs(midiInRef - slowPitchCenterMidi) > 2.0f)
                slowPitchCenterMidi = midiInRef;
            else
                slowPitchCenterMidi += (1.0f - std::exp(-blockDt / 0.135f)) * (midiInRef - slowPitchCenterMidi);

            const float vibOffset = std::clamp(midiInRef - slowPitchCenterMidi, -1.2f, 1.2f);
            // Only crush vibrato into hard robotic lock above ~86% Retune Speed
            const float vibKeep = std::clamp(p.naturalVibrato / 100.0f, 0.0f, 1.0f)
                                * (1.0f - 0.85f * std::max(0.0f, (speedNorm - 0.84f) / 0.16f));

            const float desiredMidi = displayTargetMidi + vibOffset * vibKeep;
            float err = std::clamp(desiredMidi - midiInRef, -6.0f, 6.0f);

            // Flex-Tune dead-zone keeps soulful note-scoops & human expression natural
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

            // correctionMix scales pitch pull strength cleanly (100% series, ZERO double-voice dry/wet blend!)
            const float pullStrength = (0.24f + 0.76f * std::pow(speedNorm, 0.56f)) * intensityNorm;
            targetShift = (speedNorm < 0.005f || intensityNorm < 0.005f) ? 0.0f : (err * pullStrength);
        }
        else
        {
            noteHoldSec = 0.0f;
            targetShift = 0.0f;
        }

        const float baseTau = 0.002f + std::pow(1.0f - speedNorm, 2.0f) * 0.390f;
        const float humNorm = std::clamp(p.humanize / 100.0f, 0.0f, 1.0f);
        const float humFactor = 1.0f + 4.8f * humNorm * std::clamp((noteHoldSec - 0.085f) / 0.20f, 0.0f, 1.0f);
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

        // Smooth F0 anchor so FormantBase never abruptly drops to 0 mid-syllable
        if (rawEst.voiced && rawEst.frequencyHz > 52.0f)
        {
            const float f0Ratio = std::clamp(rawEst.frequencyHz / static_cast<float>(sampleRate), 0.0005f, 0.20f);
            if (smoothedNormF0 <= 0.0f)
                smoothedNormF0 = f0Ratio;
            else
                smoothedNormF0 += (1.0f - std::exp(-blockDt / 0.045f)) * (f0Ratio - smoothedNormF0);
        }
        const float tonalityLimit = std::min(0.45f, 8000.0f / static_cast<float>(sampleRate));

        const bool bendEnabled = (p.bendOctave != 1) && (p.bendMix > 0.05f);
        const float bendMixNorm = std::clamp(p.bendMix / 100.0f, 0.0f, 1.0f);

        if (mode == 0)
        {
            // LIVE Ultra-Low-Latency (~5 ms) Time-Domain Pitch-Synchronous Processing + Aligned Bend
            liveShifter.process(scratchIn, scratchOut, bendOut, numSamples,
                                activeShift, rawEst.voiced ? rawEst.frequencyHz : 200.0f,
                                bendEnabled, p.bendOctave, bendMixNorm);
        }
        else
        {
            // STUDIO HQ (~64 ms, 8x overlap) Signalsmith Formant-Preserving Engine
            studioStretch.setTransposeSemitones(activeShift, tonalityLimit);
            studioStretch.setFormantSemitones(activeFormant, true);
            studioStretch.setFormantBase(smoothedNormF0);

            auto* inPtrs  = scratchIn.getArrayOfReadPointers();
            auto* outPtrs = scratchOut.getArrayOfWritePointers();
            studioStretch.process(inPtrs, numSamples, outPtrs, numSamples);

            // Parallel aligned Octave Bend in Studio HQ (0.00 ms offset against lead vocal!)
            if (bendEnabled)
            {
                if (! wasBendActive)
                {
                    bendStretch.reset();
                    wasBendActive = true;
                }
                const float octSemitones = (p.bendOctave == 0) ? -12.0f : 12.0f;
                bendStretch.setTransposeSemitones(activeShift + octSemitones, tonalityLimit);
                bendStretch.setFormantSemitones(p.bendFormant, true);
                bendStretch.setFormantBase(smoothedNormF0);

                auto* bOut = bendOut.getArrayOfWritePointers();
                bendStretch.process(inPtrs, numSamples, bOut, numSamples);
            }
            else
            {
                wasBendActive = false;
            }
        }

        // Smooth 35 ms crossfade if switching between Live and Studio on the fly
        if (modeXfadeTotal > 0 && modeXfadePos < modeXfadeTotal && prevXfadeMode >= 0)
        {
            if (prevXfadeMode == 0)
            {
                liveShifter.process(scratchIn, prevModeOut, bendOut, numSamples,
                                    activeShift, rawEst.voiced ? rawEst.frequencyHz : 200.0f,
                                    false, 1, 0.0f);
            }
            else
            {
                studioStretch.setTransposeSemitones(activeShift, tonalityLimit);
                studioStretch.setFormantSemitones(activeFormant, true);
                studioStretch.setFormantBase(smoothedNormF0);
                auto* inPtrs  = scratchIn.getArrayOfReadPointers();
                auto* oldPtrs = prevModeOut.getArrayOfWritePointers();
                studioStretch.process(inPtrs, numSamples, oldPtrs, numSamples);
            }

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

        // 100% Series Pitch Correction Output (only bypasses cleanly to dryAligned when completely off or unvoiced consonant)
        const bool isEffectivelyOff = ((p.retuneSpeed < 0.5f || intensityNorm < 0.005f) && std::abs(activeFormant) < 0.05f);
        const bool unvoicedPass = (voicingSmooth < 0.06f && std::abs(activeShift) < 0.02f && std::abs(activeFormant) < 0.05f);
        const float targetWet = (isEffectivelyOff || unvoicedPass) ? 0.0f : 1.0f;
        const float mixAlpha = 1.0f - std::exp(-blockDt / 0.012f);
        wetBlendSmooth += mixAlpha * (targetWet - wetBlendSmooth);

        for (int ch = 0; ch < 2; ++ch)
        {
            const float* w = scratchOut.getReadPointer(ch);
            const float* d = dryAligned.getReadPointer(ch);
            float* dst = stereoBuffer.getWritePointer(ch);
            for (int i = 0; i < numSamples; ++i)
                dst[i] = d[i] * (1.0f - wetBlendSmooth) + w[i] * wetBlendSmooth;
        }

        // Sum zero-offset parallel Octave Bend layer cleanly
        if (bendEnabled)
        {
            const float mainGain = 1.0f - 0.28f * bendMixNorm;
            for (int ch = 0; ch < 2; ++ch)
            {
                float* dst = stereoBuffer.getWritePointer(ch);
                const float* b = bendOut.getReadPointer(ch);
                for (int i = 0; i < numSamples; ++i)
                    dst[i] = dst[i] * mainGain + b[i] * bendMixNorm;
            }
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

    LivePsolaShifter liveShifter;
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
    float smoothedNormF0 = 0.0f;
    float slowPitchCenterMidi = 0.0f;
    float lastSnappedMidi = 0.0f;
    float prevHeldSnappedMidi = 0.0f;
    float noteHoldSec = 0.0f;
    float voicingSmooth = 0.0f;
    float wetBlendSmooth = 1.0f;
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
