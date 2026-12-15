#pragma once

#include "VoxCraftLookAndFeel.h"
#include "../Parameters.h"
#include "../DSP/VocalChain.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>
#include <vector>

namespace voxcraft::ui
{

class SpectrumEqComponent : public juce::Component,
                            private juce::Timer
{
public:
    SpectrumEqComponent(juce::AudioProcessorValueTreeState& state,
                        const voxcraft::dsp::VocalChain& chainRef,
                        double sampleRateHint)
        : apvts(state),
          vocalChain(chainRef),
          fft(kFftOrder),
          sampleRate(std::max(8000.0, sampleRateHint))
    {
        fftData.assign(static_cast<size_t>(kFftSize * 2), 0.0f);
        window.assign(static_cast<size_t>(kFftSize), 0.0f);
        for (int i = 0; i < kFftSize; ++i)
            window[static_cast<size_t>(i)] = 0.5f - 0.5f * std::cos(2.0f * 3.14159265f * static_cast<float>(i) / static_cast<float>(kFftSize - 1));

        preSmoothedSpectrum.fill(-90.0f);
        smoothedSpectrum.fill(-90.0f);
        setMouseCursor(juce::MouseCursor::CrosshairCursor);
        startTimerHz(30);
    }

    ~SpectrumEqComponent() override
    {
        stopTimer();
    }

    void setSampleRate(double sr) noexcept
    {
        if (sr > 8000.0)
            sampleRate = sr;
    }

    void setOnInteract(std::function<void(juce::Component&)> cb) { onInteract = std::move(cb); }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto b = getLocalBounds().toFloat();
        juce::ColourGradient bg(th.bgInput.brighter(0.03f), b.getX(), b.getY(),
                                th.bgDeep, b.getX(), b.getBottom(), false);
        g.setGradientFill(bg);
        g.fillRoundedRectangle(b, 9.0f);
        g.setColour(th.borderLight.withAlpha(0.7f));
        g.drawRoundedRectangle(b.reduced(0.5f), 9.0f, 1.0f);

        auto plot = b.reduced(10.0f, 12.0f);
        g.saveState();
        g.reduceClipRegion(plot.toNearestInt());

        // Grid frequencies & dB lines
        static constexpr std::array<float, 8> gridFreqs { 50.0f, 100.0f, 250.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f };
        g.setFont(makeFont(9.5f));
        for (float f : gridFreqs)
        {
            const float x = freqToX(f, plot);
            g.setColour(th.border.withAlpha(0.45f));
            g.drawVerticalLine(static_cast<int>(x), plot.getY(), plot.getBottom());
            g.setColour(th.textDim);
            const juce::String txt = (f >= 1000.0f) ? (juce::String(static_cast<int>(f / 1000.0f)) + "k") : juce::String(static_cast<int>(f));
            g.drawText(txt, static_cast<int>(x) - 14, static_cast<int>(plot.getBottom()) - 12, 28, 12, juce::Justification::centred);
        }

        for (float db : { -12.0f, -6.0f, 0.0f, 6.0f, 12.0f })
        {
            const float y = dbToY(db, plot);
            g.setColour(db == 0.0f ? th.borderLight.withAlpha(0.75f) : th.border.withAlpha(0.32f));
            g.drawHorizontalLine(static_cast<int>(y), plot.getX(), plot.getRight());
            if (db != -12.0f)
            {
                g.setColour(th.textDim.withAlpha(0.75f));
                g.drawText((db > 0.0f ? "+" : "") + juce::String(static_cast<int>(db)),
                           static_cast<int>(plot.getX()) + 2, static_cast<int>(y) - 11, 24, 11, juce::Justification::left);
            }
        }

        const int numPts = 136;

        // 1A. Pre-EQ ghost spectrum curve
        {
            juce::Path prePath;
            for (int i = 0; i < numPts; ++i)
            {
                const float t = static_cast<float>(i) / static_cast<float>(numPts - 1);
                const float freq = 30.0f * std::pow(20000.0f / 30.0f, t);
                const float binF = freq / static_cast<float>(sampleRate / static_cast<double>(kFftSize));
                const int b0 = std::clamp(static_cast<int>(binF), 1, kFftSize / 2 - 2);
                const float frac = binF - std::floor(binF);
                const float db = preSmoothedSpectrum[static_cast<size_t>(b0)] * (1.0f - frac)
                               + preSmoothedSpectrum[static_cast<size_t>(b0 + 1)] * frac;

                const float specNorm = std::clamp((db + 76.0f) / 68.0f, 0.0f, 1.0f);
                const float x = plot.getX() + t * plot.getWidth();
                const float y = plot.getBottom() - specNorm * plot.getHeight();
                if (i == 0) prePath.startNewSubPath(x, y);
                else        prePath.lineTo(x, y);
            }
            g.setColour(th.textMuted.withAlpha(0.24f));
            g.strokePath(prePath, juce::PathStrokeType(1.1f));
        }

        // 1B. Live Post-EQ vocal FFT spectrum filled area
        {
            juce::Path specPath;
            for (int i = 0; i < numPts; ++i)
            {
                const float t = static_cast<float>(i) / static_cast<float>(numPts - 1);
                const float freq = 30.0f * std::pow(20000.0f / 30.0f, t);
                const float binF = freq / static_cast<float>(sampleRate / static_cast<double>(kFftSize));
                const int b0 = std::clamp(static_cast<int>(binF), 1, kFftSize / 2 - 2);
                const float frac = binF - std::floor(binF);
                const float db = smoothedSpectrum[static_cast<size_t>(b0)] * (1.0f - frac)
                               + smoothedSpectrum[static_cast<size_t>(b0 + 1)] * frac;

                const float specNorm = std::clamp((db + 76.0f) / 68.0f, 0.0f, 1.0f);
                const float x = plot.getX() + t * plot.getWidth();
                const float y = plot.getBottom() - specNorm * plot.getHeight();
                if (i == 0) specPath.startNewSubPath(x, y);
                else        specPath.lineTo(x, y);
            }

            juce::Path specFill = specPath;
            specFill.lineTo(plot.getRight(), plot.getBottom());
            specFill.lineTo(plot.getX(), plot.getBottom());
            specFill.closeSubPath();

            juce::ColourGradient specGrad(th.accentTune.withAlpha(0.32f), plot.getX(), plot.getY(),
                                          th.accentTune.withAlpha(0.02f), plot.getX(), plot.getBottom(), false);
            g.setGradientFill(specGrad);
            g.fillPath(specFill);
            g.setColour(th.accentTune.withAlpha(0.55f));
            g.strokePath(specPath, juce::PathStrokeType(1.4f));
        }

        // 1C. Subtle CRT glass scanlines
        g.setColour(juce::Colours::black.withAlpha(0.11f));
        for (int sy = static_cast<int>(plot.getY()) + 2; sy < static_cast<int>(plot.getBottom()); sy += 4)
            g.drawHorizontalLine(sy, plot.getX(), plot.getRight());

        // 2. Live EQ Curve with glowing translucent fill toward 0 dB center line
        const bool toneOn = apvts.getRawParameterValue(voxcraft::params::ids::toneOn)->load() >= 0.5f;
        const float zeroY = dbToY(0.0f, plot);
        juce::Path eqPath;
        for (int i = 0; i < numPts; ++i)
        {
            const float t = static_cast<float>(i) / static_cast<float>(numPts - 1);
            const float freq = 30.0f * std::pow(20000.0f / 30.0f, t);
            const float db = toneOn ? vocalChain.getToneModule().getMagnitudeDb(freq) : 0.0f;
            const float x = plot.getX() + t * plot.getWidth();
            const float y = dbToY(std::clamp(db, -18.0f, 18.0f), plot);
            if (i == 0) eqPath.startNewSubPath(x, y);
            else        eqPath.lineTo(x, y);
        }

        const auto eqCol = toneOn ? th.accentTone : th.textDim;
        juce::Path eqFill = eqPath;
        eqFill.lineTo(plot.getRight(), zeroY);
        eqFill.lineTo(plot.getX(), zeroY);
        eqFill.closeSubPath();
        g.setColour(eqCol.withAlpha(toneOn ? 0.16f : 0.05f));
        g.fillPath(eqFill);

        g.setColour(eqCol.withAlpha(toneOn ? 0.16f : 0.06f));
        g.strokePath(eqPath, juce::PathStrokeType(9.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(eqCol.withAlpha(toneOn ? 0.34f : 0.12f));
        g.strokePath(eqPath, juce::PathStrokeType(5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(eqCol.brighter(0.15f));
        g.strokePath(eqPath, juce::PathStrokeType(2.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // 3. Draggable control handles: Low (175 Hz), Mid (mid_freq), High (5.4 kHz)
        if (toneOn)
        {
            const float lowG  = apvts.getRawParameterValue(voxcraft::params::ids::eqLowGain)->load();
            const float midF  = apvts.getRawParameterValue(voxcraft::params::ids::eqMidFreq)->load();
            const float midG  = apvts.getRawParameterValue(voxcraft::params::ids::eqMidGain)->load();
            const float highG = apvts.getRawParameterValue(voxcraft::params::ids::eqHighGain)->load();

            drawNode(g, freqToX(175.0f, plot),  dbToY(lowG, plot),  "L", draggingNode == 0 || hoverNode == 0);
            drawNode(g, freqToX(midF, plot),    dbToY(midG, plot),  "M", draggingNode == 1 || hoverNode == 1);
            drawNode(g, freqToX(5400.0f, plot), dbToY(highG, plot), "H", draggingNode == 2 || hoverNode == 2);

            // Live node readout pill when dragging or hovering
            const int activeNode = (draggingNode >= 0) ? draggingNode : hoverNode;
            if (activeNode >= 0)
            {
                juce::String tip;
                float nx = 0.0f, ny = 0.0f;
                if (activeNode == 0)
                {
                    tip = "LOW 175 Hz  " + juce::String(lowG >= 0 ? "+" : "") + juce::String(lowG, 1) + " dB";
                    nx = freqToX(175.0f, plot); ny = dbToY(lowG, plot);
                }
                else if (activeNode == 1)
                {
                    const juce::String fTxt = (midF >= 1000.0f) ? (juce::String(midF / 1000.0f, 2) + " kHz") : (juce::String(static_cast<int>(midF)) + " Hz");
                    tip = "MID " + fTxt + "  " + juce::String(midG >= 0 ? "+" : "") + juce::String(midG, 1) + " dB";
                    nx = freqToX(midF, plot); ny = dbToY(midG, plot);
                }
                else
                {
                    tip = "HIGH 5.4 kHz  " + juce::String(highG >= 0 ? "+" : "") + juce::String(highG, 1) + " dB";
                    nx = freqToX(5400.0f, plot); ny = dbToY(highG, plot);
                }

                const float pillW = 142.0f;
                const float pillX = std::clamp(nx - pillW * 0.5f, plot.getX() + 4.0f, plot.getRight() - pillW - 4.0f);
                const float pillY = (ny > plot.getY() + 34.0f) ? (ny - 32.0f) : (ny + 15.0f);
                juce::Rectangle<float> pill(pillX, pillY, pillW, 21.0f);
                g.setColour(th.bgDeep.withAlpha(0.95f));
                g.fillRoundedRectangle(pill, 7.5f);
                g.setColour(th.accentTone.withAlpha(0.88f));
                g.drawRoundedRectangle(pill, 7.5f, 1.15f);
                g.setColour(th.textMain);
                g.setFont(makeFont(10.0f, true));
                g.drawText(tip, pill, juce::Justification::centred);
            }
        }

        // Top-right micro legend
        g.setFont(makeFont(9.5f, true));
        g.setColour(th.textMuted.withAlpha(0.65f));
        g.drawText("PRE", static_cast<int>(plot.getRight()) - 96, static_cast<int>(plot.getY()), 30, 12, juce::Justification::right);
        g.setColour(th.accentTune.withAlpha(0.85f));
        g.drawText("POST", static_cast<int>(plot.getRight()) - 60, static_cast<int>(plot.getY()), 32, 12, juce::Justification::right);
        g.setColour(th.accentTone.withAlpha(0.95f));
        g.drawText("EQ", static_cast<int>(plot.getRight()) - 24, static_cast<int>(plot.getY()), 22, 12, juce::Justification::right);

        g.restoreState();
    }

    void mouseMove(const juce::MouseEvent& e) override
    {
        auto plot = getLocalBounds().toFloat().reduced(10.0f, 12.0f);
        const int prev = hoverNode;
        hoverNode = findClosestNode(e.position, plot, 16.0f);
        if (hoverNode != prev)
            repaint();
    }

    void mouseExit(const juce::MouseEvent&) override
    {
        if (hoverNode >= 0)
        {
            hoverNode = -1;
            repaint();
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        auto plot = getLocalBounds().toFloat().reduced(10.0f, 12.0f);
        draggingNode = findClosestNode(e.position, plot, 22.0f);
        if (draggingNode >= 0)
        {
            if (draggingNode == 0) beginParam(voxcraft::params::ids::eqLowGain);
            else if (draggingNode == 1)
            {
                beginParam(voxcraft::params::ids::eqMidFreq);
                beginParam(voxcraft::params::ids::eqMidGain);
            }
            else if (draggingNode == 2) beginParam(voxcraft::params::ids::eqHighGain);
            repaint();
        }
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (draggingNode < 0)
            return;

        auto plot = getLocalBounds().toFloat().reduced(10.0f, 12.0f);
        const float db = std::clamp(yToDb(e.position.y, plot), -12.0f, 12.0f);

        if (draggingNode == 0)
            setParam(voxcraft::params::ids::eqLowGain, db);
        else if (draggingNode == 1)
        {
            const float freq = std::clamp(xToFreq(e.position.x, plot), 250.0f, 5000.0f);
            setParam(voxcraft::params::ids::eqMidFreq, freq);
            setParam(voxcraft::params::ids::eqMidGain, db);
        }
        else if (draggingNode == 2)
            setParam(voxcraft::params::ids::eqHighGain, db);

        if (onInteract)
            onInteract(*this);
        repaint();
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        if (draggingNode == 0) endParam(voxcraft::params::ids::eqLowGain);
        else if (draggingNode == 1)
        {
            endParam(voxcraft::params::ids::eqMidFreq);
            endParam(voxcraft::params::ids::eqMidGain);
        }
        else if (draggingNode == 2) endParam(voxcraft::params::ids::eqHighGain);
        draggingNode = -1;
        repaint();
    }

private:
    static constexpr int kFftOrder = 10;
    static constexpr int kFftSize  = 1 << kFftOrder;

    int findClosestNode(juce::Point<float> pt, juce::Rectangle<float> plot, float maxDist) const
    {
        const float lowG  = apvts.getRawParameterValue(voxcraft::params::ids::eqLowGain)->load();
        const float midF  = apvts.getRawParameterValue(voxcraft::params::ids::eqMidFreq)->load();
        const float midG  = apvts.getRawParameterValue(voxcraft::params::ids::eqMidGain)->load();
        const float highG = apvts.getRawParameterValue(voxcraft::params::ids::eqHighGain)->load();

        std::array<juce::Point<float>, 3> pts {{
            { freqToX(175.0f, plot),  dbToY(lowG, plot) },
            { freqToX(midF, plot),    dbToY(midG, plot) },
            { freqToX(5400.0f, plot), dbToY(highG, plot) }
        }};

        int best = -1;
        float bestD = maxDist;
        for (int i = 0; i < 3; ++i)
        {
            const float d = pt.getDistanceFrom(pts[static_cast<size_t>(i)]);
            if (d < bestD)
            {
                bestD = d;
                best = i;
            }
        }
        return best;
    }

    void computeSpectrumInto(const voxcraft::dsp::SpectrumTap& tap, std::array<float, kFftSize / 2>& dest, float riseAlpha, float fallAlpha)
    {
        tap.readLatest(fftData.data(), kFftSize);
        for (int i = 0; i < kFftSize; ++i)
            fftData[static_cast<size_t>(i)] *= window[static_cast<size_t>(i)];
        std::fill(fftData.begin() + kFftSize, fftData.end(), 0.0f);

        fft.performFrequencyOnlyForwardTransform(fftData.data());

        const float normScale = 1.0f / static_cast<float>(kFftSize * 0.25f);
        for (int b = 1; b < kFftSize / 2; ++b)
        {
            const float mag = fftData[static_cast<size_t>(b)] * normScale;
            const float db = 20.0f * std::log10(std::max(1e-5f, mag));
            auto& s = dest[static_cast<size_t>(b)];
            s = (db > s) ? (s * riseAlpha + db * (1.0f - riseAlpha)) : (s * fallAlpha + db * (1.0f - fallAlpha));
        }
    }

    void timerCallback() override
    {
        computeSpectrumInto(vocalChain.getPreEqSpectrumTap(), preSmoothedSpectrum, 0.40f, 0.85f);
        computeSpectrumInto(vocalChain.getSpectrumTap(),      smoothedSpectrum,    0.35f, 0.82f);
        repaint();
    }

    static float freqToX(float hz, juce::Rectangle<float> plot) noexcept
    {
        const float ratio = std::log(std::clamp(hz, 30.0f, 20000.0f) / 30.0f) / std::log(20000.0f / 30.0f);
        return plot.getX() + ratio * plot.getWidth();
    }

    static float xToFreq(float x, juce::Rectangle<float> plot) noexcept
    {
        const float ratio = std::clamp((x - plot.getX()) / std::max(1.0f, plot.getWidth()), 0.0f, 1.0f);
        return 30.0f * std::pow(20000.0f / 30.0f, ratio);
    }

    static float dbToY(float db, juce::Rectangle<float> plot) noexcept
    {
        const float norm = (std::clamp(db, -18.0f, 18.0f) + 18.0f) / 36.0f;
        return plot.getBottom() - norm * plot.getHeight();
    }

    static float yToDb(float y, juce::Rectangle<float> plot) noexcept
    {
        const float norm = 1.0f - std::clamp((y - plot.getY()) / std::max(1.0f, plot.getHeight()), 0.0f, 1.0f);
        return -18.0f + norm * 36.0f;
    }

    static void drawNode(juce::Graphics& g, float cx, float cy, const char* txt, bool active)
    {
        const auto th = currentTheme();
        const float r = active ? 10.5f : 8.5f;
        g.setColour(th.accentTone.withAlpha(active ? 0.42f : 0.22f));
        g.fillEllipse(cx - (r + 4.0f), cy - (r + 4.0f), (r + 4.0f) * 2.0f, (r + 4.0f) * 2.0f);
        g.setColour(active ? th.accentTone.brighter(0.25f) : th.bgCard);
        g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);
        g.setColour(th.accentTone);
        g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, 2.0f);
        g.setColour(active ? th.bgDeep : th.textMain);
        g.setFont(makeFont(9.5f, true));
        g.drawText(txt, static_cast<int>(cx - r), static_cast<int>(cy - r),
                   static_cast<int>(r * 2.0f), static_cast<int>(r * 2.0f), juce::Justification::centred);
    }

    void beginParam(const char* pid)
    {
        if (auto* p = apvts.getParameter(pid)) p->beginChangeGesture();
    }

    void setParam(const char* pid, float raw)
    {
        if (auto* p = apvts.getParameter(pid)) p->setValueNotifyingHost(p->convertTo0to1(raw));
    }

    void endParam(const char* pid)
    {
        if (auto* p = apvts.getParameter(pid)) p->endChangeGesture();
    }

    juce::AudioProcessorValueTreeState& apvts;
    const voxcraft::dsp::VocalChain& vocalChain;
    juce::dsp::FFT fft;
    double sampleRate;

    std::vector<float> fftData;
    std::vector<float> window;
    std::array<float, kFftSize / 2> preSmoothedSpectrum {};
    std::array<float, kFftSize / 2> smoothedSpectrum {};
    std::function<void(juce::Component&)> onInteract;
    int draggingNode = -1;
    int hoverNode = -1;
};

} // namespace voxcraft::ui
