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

        smoothedSpectrum.fill(-90.0f);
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

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour(palette::bgInput);
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(palette::border);
        g.drawRoundedRectangle(b.reduced(0.5f), 8.0f, 1.0f);

        auto plot = b.reduced(8.0f, 10.0f);
        g.saveState();
        g.reduceClipRegion(plot.toNearestInt());

        // Grid frequencies & dB lines
        static constexpr std::array<float, 8> gridFreqs { 50.0f, 100.0f, 250.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f };
        g.setFont(makeFont(10.0f));
        for (float f : gridFreqs)
        {
            const float x = freqToX(f, plot);
            g.setColour(palette::border.withAlpha(0.45f));
            g.drawVerticalLine(static_cast<int>(x), plot.getY(), plot.getBottom());
            g.setColour(palette::textDim);
            const juce::String txt = (f >= 1000.0f) ? (juce::String(static_cast<int>(f / 1000.0f)) + "k") : juce::String(static_cast<int>(f));
            g.drawText(txt, static_cast<int>(x) - 14, static_cast<int>(plot.getBottom()) - 13, 28, 12, juce::Justification::centred);
        }

        for (float db : { -12.0f, -6.0f, 0.0f, 6.0f, 12.0f })
        {
            const float y = dbToY(db, plot);
            g.setColour(db == 0.0f ? palette::borderLight.withAlpha(0.65f) : palette::border.withAlpha(0.35f));
            g.drawHorizontalLine(static_cast<int>(y), plot.getX(), plot.getRight());
        }

        // 1. Live vocal FFT spectrum filled area
        juce::Path specPath;
        const int numPts = 120;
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

        juce::ColourGradient specGrad(palette::accentTune.withAlpha(0.28f), plot.getX(), plot.getY(),
                                      palette::accentTune.withAlpha(0.02f), plot.getX(), plot.getBottom(), false);
        g.setGradientFill(specGrad);
        g.fillPath(specFill);
        g.setColour(palette::accentTune.withAlpha(0.42f));
        g.strokePath(specPath, juce::PathStrokeType(1.2f));

        // 2. Live EQ Curve drawn over the voice
        const bool toneOn = apvts.getRawParameterValue(voxcraft::params::ids::toneOn)->load() >= 0.5f;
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

        const auto eqCol = toneOn ? palette::accentTone : palette::textDim;
        g.setColour(eqCol.withAlpha(0.24f));
        g.strokePath(eqPath, juce::PathStrokeType(4.5f));
        g.setColour(eqCol);
        g.strokePath(eqPath, juce::PathStrokeType(2.0f));

        // 3. Draggable control handles: Low (175 Hz), Mid (mid_freq), High (5.4 kHz)
        if (toneOn)
        {
            const float lowG  = apvts.getRawParameterValue(voxcraft::params::ids::eqLowGain)->load();
            const float midF  = apvts.getRawParameterValue(voxcraft::params::ids::eqMidFreq)->load();
            const float midG  = apvts.getRawParameterValue(voxcraft::params::ids::eqMidGain)->load();
            const float highG = apvts.getRawParameterValue(voxcraft::params::ids::eqHighGain)->load();

            drawNode(g, freqToX(175.0f, plot),  dbToY(lowG, plot),  "L", draggingNode == 0);
            drawNode(g, freqToX(midF, plot),    dbToY(midG, plot),  "M", draggingNode == 1);
            drawNode(g, freqToX(5400.0f, plot), dbToY(highG, plot), "H", draggingNode == 2);
        }

        g.restoreState();
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        auto plot = getLocalBounds().toFloat().reduced(8.0f, 10.0f);
        const float lowG  = apvts.getRawParameterValue(voxcraft::params::ids::eqLowGain)->load();
        const float midF  = apvts.getRawParameterValue(voxcraft::params::ids::eqMidFreq)->load();
        const float midG  = apvts.getRawParameterValue(voxcraft::params::ids::eqMidGain)->load();
        const float highG = apvts.getRawParameterValue(voxcraft::params::ids::eqHighGain)->load();

        std::array<juce::Point<float>, 3> pts {{
            { freqToX(175.0f, plot),  dbToY(lowG, plot) },
            { freqToX(midF, plot),    dbToY(midG, plot) },
            { freqToX(5400.0f, plot), dbToY(highG, plot) }
        }};

        draggingNode = -1;
        float bestD = 22.0f;
        for (int i = 0; i < 3; ++i)
        {
            const float d = pts[static_cast<size_t>(i)].getDistanceFrom(e.position);
            if (d < bestD)
            {
                bestD = d;
                draggingNode = i;
            }
        }

        if (draggingNode >= 0)
            beginGesture(draggingNode);
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (draggingNode < 0)
            return;

        auto plot = getLocalBounds().toFloat().reduced(8.0f, 10.0f);
        const float gainDb = std::clamp(yToDb(e.position.y, plot), -12.0f, 12.0f);

        if (draggingNode == 0)
            setParam(voxcraft::params::ids::eqLowGain, gainDb);
        else if (draggingNode == 1)
        {
            const float freq = std::clamp(xToFreq(e.position.x, plot), 250.0f, 5000.0f);
            setParam(voxcraft::params::ids::eqMidFreq, freq);
            setParam(voxcraft::params::ids::eqMidGain, gainDb);
        }
        else if (draggingNode == 2)
            setParam(voxcraft::params::ids::eqHighGain, gainDb);
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        if (draggingNode >= 0)
            endGesture(draggingNode);
        draggingNode = -1;
    }

    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        if (auto* p = apvts.getParameter(voxcraft::params::ids::eqMidQ))
        {
            const float curQ = apvts.getRawParameterValue(voxcraft::params::ids::eqMidQ)->load();
            const float nextQ = std::clamp(curQ + wheel.deltaY * 1.5f, 0.4f, 6.0f);
            p->beginChangeGesture();
            p->setValueNotifyingHost(p->convertTo0to1(nextQ));
            p->endChangeGesture();
        }
    }

private:
    void timerCallback() override
    {
        std::array<float, kFftSize> latest {};
        vocalChain.getSpectrumTap().readLatest(latest.data(), kFftSize);

        for (int i = 0; i < kFftSize; ++i)
            fftData[static_cast<size_t>(i)] = latest[static_cast<size_t>(i)] * window[static_cast<size_t>(i)];
        std::fill(fftData.begin() + kFftSize, fftData.end(), 0.0f);

        fft.performFrequencyOnlyForwardTransform(fftData.data());

        const float norm = 2.0f / static_cast<float>(kFftSize);
        for (int b = 0; b < kFftSize / 2; ++b)
        {
            const float mag = fftData[static_cast<size_t>(b)] * norm;
            const float db = 20.0f * std::log10(std::max(1e-5f, mag));
            const float prev = smoothedSpectrum[static_cast<size_t>(b)];
            const float c = (db > prev) ? 0.55f : 0.22f;
            smoothedSpectrum[static_cast<size_t>(b)] = prev + c * (db - prev);
        }
        repaint();
    }

    void beginGesture(int node)
    {
        if (node == 0) { if (auto* p = apvts.getParameter(voxcraft::params::ids::eqLowGain)) p->beginChangeGesture(); }
        else if (node == 1)
        {
            if (auto* p1 = apvts.getParameter(voxcraft::params::ids::eqMidFreq)) p1->beginChangeGesture();
            if (auto* p2 = apvts.getParameter(voxcraft::params::ids::eqMidGain)) p2->beginChangeGesture();
        }
        else if (node == 2) { if (auto* p = apvts.getParameter(voxcraft::params::ids::eqHighGain)) p->beginChangeGesture(); }
    }

    void endGesture(int node)
    {
        if (node == 0) { if (auto* p = apvts.getParameter(voxcraft::params::ids::eqLowGain)) p->endChangeGesture(); }
        else if (node == 1)
        {
            if (auto* p1 = apvts.getParameter(voxcraft::params::ids::eqMidFreq)) p1->endChangeGesture();
            if (auto* p2 = apvts.getParameter(voxcraft::params::ids::eqMidGain)) p2->endChangeGesture();
        }
        else if (node == 2) { if (auto* p = apvts.getParameter(voxcraft::params::ids::eqHighGain)) p->endChangeGesture(); }
    }

    void setParam(const char* pid, float val)
    {
        if (auto* p = apvts.getParameter(pid))
            p->setValueNotifyingHost(p->convertTo0to1(val));
    }

    static float freqToX(float f, juce::Rectangle<float> plot) noexcept
    {
        const float t = std::log(std::clamp(f, 30.0f, 20000.0f) / 30.0f) / std::log(20000.0f / 30.0f);
        return plot.getX() + t * plot.getWidth();
    }

    static float xToFreq(float x, juce::Rectangle<float> plot) noexcept
    {
        const float t = std::clamp((x - plot.getX()) / std::max(1.0f, plot.getWidth()), 0.0f, 1.0f);
        return 30.0f * std::pow(20000.0f / 30.0f, t);
    }

    static float dbToY(float db, juce::Rectangle<float> plot) noexcept
    {
        const float t = (db + 16.0f) / 32.0f;
        return plot.getBottom() - std::clamp(t, 0.0f, 1.0f) * plot.getHeight();
    }

    static float yToDb(float y, juce::Rectangle<float> plot) noexcept
    {
        const float t = (plot.getBottom() - y) / std::max(1.0f, plot.getHeight());
        return t * 32.0f - 16.0f;
    }

    static void drawNode(juce::Graphics& g, float x, float y, const char* txt, bool active)
    {
        const float r = active ? 8.5f : 7.0f;
        g.setColour(palette::accentTone.withAlpha(active ? 0.45f : 0.25f));
        g.fillEllipse(x - r - 3.0f, y - r - 3.0f, (r + 3.0f) * 2.0f, (r + 3.0f) * 2.0f);
        g.setColour(active ? juce::Colours::white : palette::accentTone);
        g.fillEllipse(x - r, y - r, r * 2.0f, r * 2.0f);
        g.setColour(palette::bgDark);
        g.setFont(makeFont(9.5f, true));
        g.drawText(txt, static_cast<int>(x - r), static_cast<int>(y - r), static_cast<int>(r * 2.0f), static_cast<int>(r * 2.0f), juce::Justification::centred);
    }

    static constexpr int kFftOrder = 10;
    static constexpr int kFftSize  = 1 << kFftOrder;

    juce::AudioProcessorValueTreeState& apvts;
    const voxcraft::dsp::VocalChain& vocalChain;
    juce::dsp::FFT fft;
    double sampleRate = 48000.0;

    std::vector<float> fftData;
    std::vector<float> window;
    std::array<float, kFftSize / 2> smoothedSpectrum {};
    int draggingNode = -1;
};

} // namespace voxcraft::ui
