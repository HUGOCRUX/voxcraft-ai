#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>

namespace voxcraft::dsp
{

struct ToneParams
{
    bool  active      = true;
    int   eqCharacter = 0;       // 0..7: Natural, Modern, Clarity, Classic, Clean, Tube, Uptown, Contour
    float lowCutHz    = 85.0f;   // 20..250 Hz
    float highCutHz   = 18500.0f;// 6000..20000 Hz
    float lowGainDb   = 0.0f;    // -12..+12 dB
    float midFreqHz   = 1400.0f; // 250..5000 Hz
    float midGainDb   = 0.0f;    // -12..+12 dB
    float midQ        = 1.2f;    // 0.4..6.0
    float highGainDb  = 1.5f;    // -12..+12 dB
    float airPct      = 20.0f;   // 0..100 %
};

class ToneModule
{
public:
    void prepare(double newSampleRate)
    {
        sampleRate = std::max(8000.0, newSampleRate);
        reset();
    }

    void reset()
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            hpf1[ch].reset();
            hpf2[ch].reset();
            lpf[ch].reset();
            lowShelf[ch].reset();
            midBell[ch].reset();
            highShelf[ch].reset();
            charBell1[ch].reset();
            charBell2[ch].reset();
            airShelf[ch].reset();
            harshDet[ch].reset();
        }
        harshEnv = 0.0f;
        dynamicAirDb = 0.0f;
        smoothedParams = {};
        hasSmoothed = false;
        lastApplied = {};
        forceUpdate = true;
    }

    void process(juce::AudioBuffer<float>& buffer, int numSamples, const ToneParams& p)
    {
        if (numSamples <= 0)
            return;

        updateSnapshot(p);

        if (! p.active)
        {
            hasSmoothed = false;
            return;
        }

        if (! hasSmoothed)
        {
            smoothedParams = p;
            hasSmoothed = true;
            forceUpdate = true;
        }

        const int numCh = std::min(2, buffer.getNumChannels());
        const bool harmonicChar = (p.eqCharacter == 3 || p.eqCharacter == 5);
        const float satDrive = (p.eqCharacter == 5) ? 0.24f : 0.14f;

        const float sr = static_cast<float>(sampleRate);
        const float airNorm = std::clamp(p.airPct / 100.0f, 0.0f, 1.0f);
        const float atk = 1.0f - std::exp(-1.0f / (0.004f * sr));
        const float rel = 1.0f - std::exp(-1.0f / (0.080f * sr));
        const float subAlpha = 1.0f - std::exp(-32.0f / (0.022f * sr));

        float* ch0 = buffer.getWritePointer(0);
        float* ch1 = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;

        for (int i = 0; i < numSamples; ++i)
        {
            if ((i & 31) == 0)
            {
                smoothedParams.active      = p.active;
                smoothedParams.eqCharacter = p.eqCharacter;
                smoothedParams.lowCutHz   += subAlpha * (p.lowCutHz   - smoothedParams.lowCutHz);
                smoothedParams.highCutHz  += subAlpha * (p.highCutHz  - smoothedParams.highCutHz);
                smoothedParams.lowGainDb  += subAlpha * (p.lowGainDb  - smoothedParams.lowGainDb);
                smoothedParams.midFreqHz  += subAlpha * (p.midFreqHz  - smoothedParams.midFreqHz);
                smoothedParams.midGainDb  += subAlpha * (p.midGainDb  - smoothedParams.midGainDb);
                smoothedParams.midQ       += subAlpha * (p.midQ       - smoothedParams.midQ);
                smoothedParams.highGainDb += subAlpha * (p.highGainDb - smoothedParams.highGainDb);
                smoothedParams.airPct     += subAlpha * (p.airPct     - smoothedParams.airPct);
                updateFiltersIfNeeded(smoothedParams);
            }

            float sL = ch0[i];
            float sR = ch1 ? ch1[i] : sL;

            sL = hpf1[0].process(sL);
            sL = hpf2[0].process(sL);
            sL = lpf[0].process(sL);
            sL = lowShelf[0].process(sL);
            sL = midBell[0].process(sL);
            sL = highShelf[0].process(sL);
            sL = charBell1[0].process(sL);
            sL = charBell2[0].process(sL);

            if (ch1)
            {
                sR = hpf1[1].process(sR);
                sR = hpf2[1].process(sR);
                sR = lpf[1].process(sR);
                sR = lowShelf[1].process(sR);
                sR = midBell[1].process(sR);
                sR = highShelf[1].process(sR);
                sR = charBell1[1].process(sR);
                sR = charBell2[1].process(sR);
            }

            if (harmonicChar)
            {
                sL = subtleTubeColor(sL, satDrive);
                if (ch1) sR = subtleTubeColor(sR, satDrive);
            }

            // Dynamic Air @ 12 kHz (smooth 6.5 dB ceiling, backs off when 7.5 kHz harsh energy spikes)
            const float harshBand = std::abs(harshDet[0].process(0.5f * (sL + sR)));
            harshEnv += ((harshBand > harshEnv) ? atk : rel) * (harshBand - harshEnv);

            if ((i & 15) == 0)
            {
                const float maxAirDb = 6.5f * airNorm;
                const float backoff = std::clamp((harshEnv - 0.040f) * 42.0f, 0.0f, 0.78f);
                const float targetAirDb = maxAirDb * (1.0f - backoff);
                dynamicAirDb += 0.25f * (targetAirDb - dynamicAirDb);
                for (int ch = 0; ch < numCh; ++ch)
                    airShelf[ch].setHighShelf(sampleRate, 11800.0, 0.65, dynamicAirDb);
            }

            if (airNorm > 0.005f)
            {
                sL = airShelf[0].process(sL);
                if (ch1) sR = airShelf[1].process(sR);
            }

            ch0[i] = sL;
            if (ch1) ch1[i] = sR;
        }
    }

    // Thread-safe curve evaluation for the live EQ spectrum UI
    float getMagnitudeDb(float freqHz) const noexcept
    {
        if (! snapActive.load(std::memory_order_relaxed))
            return 0.0f;

        ToneParams p;
        p.active      = true;
        p.eqCharacter = snapChar.load(std::memory_order_relaxed);
        p.lowCutHz    = snapLowCut.load(std::memory_order_relaxed);
        p.highCutHz   = snapHighCut.load(std::memory_order_relaxed);
        p.lowGainDb   = snapLowGain.load(std::memory_order_relaxed);
        p.midFreqHz   = snapMidFreq.load(std::memory_order_relaxed);
        p.midGainDb   = snapMidGain.load(std::memory_order_relaxed);
        p.midQ        = snapMidQ.load(std::memory_order_relaxed);
        p.highGainDb  = snapHighGain.load(std::memory_order_relaxed);
        p.airPct      = snapAir.load(std::memory_order_relaxed);

        const double sr = sampleRate;
        Biquad hp1, hp2, lp, ls, mb, hs, cb1, cb2, air;
        configureFilterSet(sr, p, hp1, hp2, lp, ls, mb, hs, cb1, cb2);
        air.setHighShelf(sr, 11800.0, 0.65, 6.5 * std::clamp(static_cast<double>(p.airPct) / 100.0, 0.0, 1.0));

        const double omega = 2.0 * 3.14159265358979323846 * static_cast<double>(freqHz) / sr;
        double mag = 1.0;
        mag *= hp1.magnitudeAt(omega);
        mag *= hp2.magnitudeAt(omega);
        mag *= lp.magnitudeAt(omega);
        mag *= ls.magnitudeAt(omega);
        mag *= mb.magnitudeAt(omega);
        mag *= hs.magnitudeAt(omega);
        mag *= cb1.magnitudeAt(omega);
        mag *= cb2.magnitudeAt(omega);
        if (p.airPct > 0.5f)
            mag *= air.magnitudeAt(omega);

        return static_cast<float>(20.0 * std::log10(std::max(1e-5, mag)));
    }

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

        double magnitudeAt(double omega) const noexcept
        {
            const std::complex<double> ejw = std::polar(1.0, -omega);
            const std::complex<double> ej2w = ejw * ejw;
            const std::complex<double> num = b0 + b1 * ejw + b2 * ej2w;
            const std::complex<double> den = 1.0 + a1 * ejw + a2 * ej2w;
            return std::abs(num) / std::max(1e-9, std::abs(den));
        }

        void setIdentity() noexcept
        {
            b0 = 1.0; b1 = b2 = a1 = a2 = 0.0;
        }

        void setFirstOrderHPF(double sr, double freq) noexcept
        {
            if (freq <= 20.5) { setIdentity(); return; }
            const double wc = std::tan(3.14159265358979323846 * std::clamp(freq, 20.0, sr * 0.45) / sr);
            const double k = 1.0 / (1.0 + wc);
            b0 = k;
            b1 = -k;
            b2 = 0.0;
            a1 = (wc - 1.0) * k;
            a2 = 0.0;
        }

        void setHighPass(double sr, double freq, double q) noexcept
        {
            if (freq <= 20.5) { setIdentity(); return; }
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

        void setLowPass(double sr, double freq, double q) noexcept
        {
            if (freq >= 19800.0 && sr >= 44100.0) { setIdentity(); return; }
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
            if (std::abs(gainDb) < 0.02) { setIdentity(); return; }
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

        void setLowShelf(double sr, double freq, double slopeQ, double gainDb) noexcept
        {
            if (std::abs(gainDb) < 0.02) { setIdentity(); return; }
            const double A = std::pow(10.0, gainDb / 40.0);
            const double w0 = 2.0 * 3.14159265358979323846 * std::clamp(freq, 20.0, sr * 0.45) / sr;
            const double cs = std::cos(w0);
            const double sn = std::sin(w0);
            const double alpha = sn / (2.0 * slopeQ);
            const double sqA = std::sqrt(A);
            const double a0 = (A + 1.0) + (A - 1.0) * cs + 2.0 * sqA * alpha;
            b0 = (A * ((A + 1.0) - (A - 1.0) * cs + 2.0 * sqA * alpha)) / a0;
            b1 = (2.0 * A * ((A - 1.0) - (A + 1.0) * cs)) / a0;
            b2 = (A * ((A + 1.0) - (A - 1.0) * cs - 2.0 * sqA * alpha)) / a0;
            a1 = (-2.0 * ((A - 1.0) + (A + 1.0) * cs)) / a0;
            a2 = ((A + 1.0) + (A - 1.0) * cs - 2.0 * sqA * alpha) / a0;
        }

        void setHighShelf(double sr, double freq, double slopeQ, double gainDb) noexcept
        {
            if (std::abs(gainDb) < 0.02) { setIdentity(); return; }
            const double A = std::pow(10.0, gainDb / 40.0);
            const double w0 = 2.0 * 3.14159265358979323846 * std::clamp(freq, 20.0, sr * 0.45) / sr;
            const double cs = std::cos(w0);
            const double sn = std::sin(w0);
            const double alpha = sn / (2.0 * slopeQ);
            const double sqA = std::sqrt(A);
            const double a0 = (A + 1.0) - (A - 1.0) * cs + 2.0 * sqA * alpha;
            b0 = (A * ((A + 1.0) + (A - 1.0) * cs + 2.0 * sqA * alpha)) / a0;
            b1 = (-2.0 * A * ((A - 1.0) + (A + 1.0) * cs)) / a0;
            b2 = (A * ((A + 1.0) + (A - 1.0) * cs - 2.0 * sqA * alpha)) / a0;
            a1 = (2.0 * ((A - 1.0) - (A + 1.0) * cs)) / a0;
            a2 = ((A + 1.0) - (A - 1.0) * cs - 2.0 * sqA * alpha) / a0;
        }
    };

    static inline float subtleTubeColor(float x, float drive) noexcept
    {
        return x + drive * 0.08f * (x * x - 0.5f * x * x * x);
    }

    static void configureFilterSet(double sr, const ToneParams& p,
                                   Biquad& hp1, Biquad& hp2, Biquad& lp,
                                   Biquad& ls, Biquad& mb, Biquad& hs,
                                   Biquad& cb1, Biquad& cb2) noexcept
    {
        hp1.setFirstOrderHPF(sr, p.lowCutHz);
        hp2.setHighPass(sr, p.lowCutHz, 1.0); // Combined 18 dB/oct Butterworth-like HPF
        lp.setLowPass(sr, p.highCutHz, 0.707);

        // Character curve modifiers (0=Natural, 1=Modern, 2=Clarity, 3=Classic, 4=Clean, 5=Tube, 6=Uptown, 7=Contour)
        double lsFreq = 175.0, hsFreq = 5400.0;
        double cb1Freq = 320.0, cb1Q = 0.85, cb1Gain = 0.0;
        double cb2Freq = 3200.0, cb2Q = 0.90, cb2Gain = 0.0;

        switch (p.eqCharacter)
        {
            case 1: // Modern: tight mud dip + crisp presence lift
                cb1Freq = 310.0;  cb1Q = 1.1;  cb1Gain = -1.6;
                cb2Freq = 3800.0; cb2Q = 0.85; cb2Gain = +2.0;
                break;
            case 2: // Clarity: forward intelligibility, gentle low-mid trim
                cb1Freq = 260.0;  cb1Q = 1.0;  cb1Gain = -1.8;
                cb2Freq = 2900.0; cb2Q = 0.9;  cb2Gain = +2.6;
                break;
            case 3: // Classic: vintage Pultec/Neve warmth + gentle mid smoothness
                lsFreq = 140.0;   hsFreq = 6200.0;
                cb1Freq = 210.0;  cb1Q = 0.75; cb1Gain = +1.8;
                cb2Freq = 4500.0; cb2Q = 0.7;  cb2Gain = +1.3;
                break;
            case 4: // Clean: surgical boxiness cleanup
                cb1Freq = 420.0;  cb1Q = 1.3;  cb1Gain = -2.0;
                cb2Freq = 2500.0; cb2Q = 1.0;  cb2Gain = +0.8;
                break;
            case 5: // Tube: rich 160 Hz body + smooth top
                lsFreq = 160.0;   hsFreq = 7200.0;
                cb1Freq = 180.0;  cb1Q = 0.8;  cb1Gain = +2.2;
                cb2Freq = 5800.0; cb2Q = 0.7;  cb2Gain = +1.4;
                break;
            case 6: // Uptown: glossy pop sheen & scooped 350 Hz
                cb1Freq = 350.0;  cb1Q = 1.0;  cb1Gain = -2.2;
                cb2Freq = 4800.0; cb2Q = 0.8;  cb2Gain = +2.8;
                break;
            case 7: // Contour: radio-ready midrange focus
                cb1Freq = 180.0;  cb1Q = 0.8;  cb1Gain = +1.2;
                cb2Freq = 2200.0; cb2Q = 1.1;  cb2Gain = +1.7;
                break;
            default: // Natural
                break;
        }

        ls.setLowShelf(sr, lsFreq, 0.707, p.lowGainDb);
        mb.setBell(sr, p.midFreqHz, p.midQ, p.midGainDb);
        hs.setHighShelf(sr, hsFreq, 0.707, p.highGainDb);
        cb1.setBell(sr, cb1Freq, cb1Q, cb1Gain);
        cb2.setBell(sr, cb2Freq, cb2Q, cb2Gain);
    }

    void updateFiltersIfNeeded(const ToneParams& p)
    {
        if (! forceUpdate
            && p.eqCharacter == lastApplied.eqCharacter
            && std::abs(p.lowCutHz   - lastApplied.lowCutHz)   < 0.2f
            && std::abs(p.highCutHz  - lastApplied.highCutHz)  < 2.0f
            && std::abs(p.lowGainDb  - lastApplied.lowGainDb)  < 0.02f
            && std::abs(p.midFreqHz  - lastApplied.midFreqHz)  < 1.0f
            && std::abs(p.midGainDb  - lastApplied.midGainDb)  < 0.02f
            && std::abs(p.midQ       - lastApplied.midQ)       < 0.01f
            && std::abs(p.highGainDb - lastApplied.highGainDb) < 0.02f)
            return;

        forceUpdate = false;
        lastApplied = p;

        for (int ch = 0; ch < 2; ++ch)
        {
            configureFilterSet(sampleRate, p,
                               hpf1[ch], hpf2[ch], lpf[ch],
                               lowShelf[ch], midBell[ch], highShelf[ch],
                               charBell1[ch], charBell2[ch]);
            harshDet[ch].setBandPass(sampleRate, 7500.0, 1.4);
        }
    }

    void updateSnapshot(const ToneParams& p) noexcept
    {
        snapActive.store(p.active, std::memory_order_relaxed);
        snapChar.store(p.eqCharacter, std::memory_order_relaxed);
        snapLowCut.store(p.lowCutHz, std::memory_order_relaxed);
        snapHighCut.store(p.highCutHz, std::memory_order_relaxed);
        snapLowGain.store(p.lowGainDb, std::memory_order_relaxed);
        snapMidFreq.store(p.midFreqHz, std::memory_order_relaxed);
        snapMidGain.store(p.midGainDb, std::memory_order_relaxed);
        snapMidQ.store(p.midQ, std::memory_order_relaxed);
        snapHighGain.store(p.highGainDb, std::memory_order_relaxed);
        snapAir.store(p.airPct, std::memory_order_relaxed);
    }

    double sampleRate = 48000.0;
    ToneParams smoothedParams;
    bool hasSmoothed = false;
    ToneParams lastApplied;
    bool forceUpdate = true;

    std::array<Biquad, 2> hpf1, hpf2, lpf, lowShelf, midBell, highShelf, charBell1, charBell2, airShelf, harshDet;
    float harshEnv = 0.0f;
    float dynamicAirDb = 0.0f;

    std::atomic<bool>  snapActive { true };
    std::atomic<int>   snapChar { 0 };
    std::atomic<float> snapLowCut { 85.0f };
    std::atomic<float> snapHighCut { 18500.0f };
    std::atomic<float> snapLowGain { 0.0f };
    std::atomic<float> snapMidFreq { 1400.0f };
    std::atomic<float> snapMidGain { 0.0f };
    std::atomic<float> snapMidQ { 1.2f };
    std::atomic<float> snapHighGain { 1.5f };
    std::atomic<float> snapAir { 20.0f };
};

} // namespace voxcraft::dsp
