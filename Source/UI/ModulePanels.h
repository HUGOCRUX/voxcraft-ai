#pragma once

#include "VoxCraftLookAndFeel.h"
#include "SpectrumEqComponent.h"
#include "../Parameters.h"
#include "../PluginProcessor.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <memory>

namespace voxcraft::ui
{

// Reusable module selector tab with LED bypass button + live mini status readout
class ModuleTabCard : public juce::Component
{
public:
    ModuleTabCard(juce::AudioProcessorValueTreeState& apvts,
                  const char* onParamId,
                  const juce::String& nameText,
                  juce::Colour accent,
                  std::function<void()> onSelect)
        : title(nameText),
          accentCol(accent),
          selectCb(std::move(onSelect))
    {
        powerBtn.setClickingTogglesState(true);
        powerBtn.setButtonText("");
        addAndMakeVisible(powerBtn);
        powerAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, onParamId, powerBtn);
    }

    void setSelected(bool sel)
    {
        if (selected != sel)
        {
            selected = sel;
            repaint();
        }
    }

    void setMeterInfo(const juce::String& info, float activityNorm)
    {
        meterText = info;
        activity = std::clamp(activityNorm, 0.0f, 1.0f);
        repaint();
    }

    void mouseDown(const juce::MouseEvent&) override
    {
        if (selectCb)
            selectCb();
    }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced(1.0f);
        const bool isOn = powerBtn.getToggleState();

        drawGlassCard(g, b, 9.0f, isOn ? accentCol : palette::textDim, selected);

        // Top luminous strip when enabled
        if (isOn)
        {
            g.setColour(accentCol.withAlpha(selected ? 0.98f : 0.42f));
            g.fillRoundedRectangle(b.getX() + 7.0f, b.getY() + 2.0f, b.getWidth() - 14.0f, 2.5f, 1.2f);
        }

        // LED dot inside powerBtn hit target
        auto pBounds = powerBtn.getBounds().toFloat();
        if (isOn)
        {
            g.setColour(accentCol.withAlpha(0.32f));
            g.fillEllipse(pBounds.getCentreX() - 8.0f, pBounds.getCentreY() - 8.0f, 16.0f, 16.0f);
        }
        g.setColour(isOn ? accentCol : palette::textDim.withAlpha(0.4f));
        g.fillEllipse(pBounds.getCentreX() - 4.2f, pBounds.getCentreY() - 4.2f, 8.4f, 8.4f);

        // Title + live telemetry text
        g.setColour(isOn ? palette::textMain : palette::textDim);
        g.setFont(makeFont(11.5f, true));
        g.drawText(title, static_cast<int>(b.getX()) + 26, static_cast<int>(b.getY()) + 8,
                   static_cast<int>(b.getWidth()) - 32, 16, juce::Justification::left);

        g.setColour(isOn ? accentCol.brighter(0.15f) : palette::textDim);
        g.setFont(makeFont(9.8f));
        g.drawText(meterText, static_cast<int>(b.getX()) + 8, static_cast<int>(b.getBottom()) - 22,
                   static_cast<int>(b.getWidth()) - 16, 14, juce::Justification::left, true);

        // Glowing activity bar
        if (activity > 0.01f && isOn)
        {
            g.setColour(accentCol.withAlpha(0.85f));
            g.fillRoundedRectangle(b.getX() + 8.0f, b.getBottom() - 6.0f,
                                   (b.getWidth() - 16.0f) * activity, 2.5f, 1.2f);
        }
    }

    void resized() override
    {
        powerBtn.setBounds(4, 4, 22, 22);
        powerBtn.setAlpha(0.0f);
    }

private:
    juce::String title;
    juce::String meterText { "Active" };
    juce::Colour accentCol;
    bool selected = false;
    float activity = 0.0f;
    std::function<void()> selectCb;

    juce::TextButton powerBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> powerAtt;
};

// -------------------- 1. TUNE DECK (PITCH GRAPH + LIVE/STUDIO + OCTAVE BEND) --------------------
class TuneDeck : public juce::Component
{
public:
    TuneDeck(juce::AudioProcessorValueTreeState& apvts, const voxcraft::dsp::VocalChain& chain)
        : vocalChain(chain),
          retuneKnob(apvts, voxcraft::params::ids::tuneRetuneSpeed, "RETUNE SPEED", palette::accentTune, "%"),
          formantKnob(apvts, voxcraft::params::ids::tuneBendFormant, "BEND FORMANT", palette::accentTune, " st", true),
          bendMixKnob(apvts, voxcraft::params::ids::tuneBendMix, "BEND MIX", palette::accentTune, "%")
    {
        addCombo(apvts, voxcraft::params::ids::tuneMode, modeBox, modeAtt, "MOTOR", modeLbl);
        addCombo(apvts, voxcraft::params::ids::tuneKey, keyBox, keyAtt, "TOM (KEY)", keyLbl);
        addCombo(apvts, voxcraft::params::ids::tuneScale, scaleBox, scaleAtt, "ESCALA", scaleLbl);
        addCombo(apvts, voxcraft::params::ids::tuneBendOctave, bendBox, bendAtt, "OCTAVE BEND", bendLbl);

        addAndMakeVisible(retuneKnob);
        addAndMakeVisible(formantKnob);
        addAndMakeVisible(bendMixKnob);
    }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        drawGlassCard(g, b, 11.0f, palette::accentTune, false);

        // Top section subcards
        auto area = getLocalBounds().reduced(14);
        auto monitor = area.removeFromBottom(110).toFloat();
        area.removeFromBottom(10);

        auto topLeft  = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.52f)).toFloat();
        area.removeFromLeft(10);
        auto topRight = area.toFloat();

        auto paintSub = [&](juce::Rectangle<float> r, const juce::String& hdr)
        {
            g.setColour(palette::bgInput.withAlpha(0.72f));
            g.fillRoundedRectangle(r, 8.0f);
            g.setColour(palette::border.withAlpha(0.85f));
            g.drawRoundedRectangle(r.reduced(0.5f), 8.0f, 1.0f);
            g.setColour(palette::accentTune.withAlpha(0.85f));
            g.setFont(makeFont(9.5f, true));
            g.drawText(hdr, static_cast<int>(r.getX()) + 10, static_cast<int>(r.getY()) + 6,
                       static_cast<int>(r.getWidth()) - 20, 14, juce::Justification::left);
        };
        paintSub(topLeft,  voxcraft::u8("AFINA\xc3\x87\xc3\x83O PRINCIPAL"));
        paintSub(topRight, "HARMONY / OCTAVE BEND");

        // Live Pitch Trace & Cents Monitor at bottom
        g.setColour(palette::bgDeep);
        g.fillRoundedRectangle(monitor, 9.0f);
        g.setColour(palette::borderLight.withAlpha(0.65f));
        g.drawRoundedRectangle(monitor.reduced(0.5f), 9.0f, 1.0f);

        const auto& tune = vocalChain.getTuneModule();
        const bool voiced = tune.isVoiced();
        const float detMidi = tune.getDetectedMidi();
        const float tgtMidi = tune.getTargetMidi();
        const float cents   = tune.getCorrectionCents();

        auto hdrRow = monitor.reduced(12.0f, 6.0f).removeFromTop(20.0f);
        g.setFont(makeFont(12.0f, true));
        g.setColour(voiced ? palette::accentTune : palette::textDim);
        const juce::String noteTxt = voiced
            ? ("Voz: " + midiToName(detMidi) + "   ->   Nota Alvo: " + midiToName(tgtMidi)
               + "   (" + juce::String(cents >= 0 ? "+" : "") + juce::String(cents, 0) + " cents)")
            : voxcraft::u8("Reproduz ou canta para visualizar a afina\xc3\xa7\xc3\xa3o em tempo real");
        g.drawText(noteTxt, hdrRow, juce::Justification::left);

        // Bipolar Cents Bar on top right of monitor
        auto bar = hdrRow.removeFromRight(180.0f).reduced(0.0f, 4.0f);
        g.setColour(palette::bgCard);
        g.fillRoundedRectangle(bar, 4.0f);
        const float midX = bar.getCentreX();
        g.setColour(palette::borderLight);
        g.drawVerticalLine(static_cast<int>(midX), bar.getY(), bar.getBottom());
        if (voiced)
        {
            const float normCents = std::clamp(cents / 100.0f, -1.0f, 1.0f);
            const float fillW = std::abs(normCents) * (bar.getWidth() * 0.48f);
            const float x0 = (normCents >= 0.0f) ? midX : (midX - fillW);
            g.setColour(palette::accentTune);
            g.fillRoundedRectangle(x0, bar.getY() + 1.0f, std::max(3.0f, fillW), bar.getHeight() - 2.0f, 3.0f);
        }

        // Scrolling 128-point Pitch Trace Canvas
        auto plot = monitor.reduced(12.0f, 8.0f).withTrimmedTop(24.0f);
        g.saveState();
        g.reduceClipRegion(plot.toNearestInt());

        std::array<voxcraft::dsp::PitchTracePoint, voxcraft::dsp::TuneModule::kTraceCapacity> trace {};
        tune.readPitchHistory(trace.data(), static_cast<int>(trace.size()));

        float centerMidi = 57.0f;
        int vCount = 0;
        double sumMidi = 0.0;
        for (const auto& pt : trace)
        {
            if (pt.voiced && pt.targetMidi > 24.0f)
            {
                sumMidi += static_cast<double>(pt.targetMidi);
                ++vCount;
            }
        }
        if (vCount > 0)
            centerMidi = static_cast<float>(sumMidi / static_cast<double>(vCount));

        // Horizontal semitone grid
        for (int semi = -6; semi <= 6; semi += 2)
        {
            const float normY = 0.5f - static_cast<float>(semi) / 14.0f;
            const float y = plot.getY() + normY * plot.getHeight();
            g.setColour(semi == 0 ? palette::borderLight.withAlpha(0.45f) : palette::border.withAlpha(0.28f));
            g.drawHorizontalLine(static_cast<int>(y), plot.getX(), plot.getRight());
        }

        auto midiToPlotY = [&](float m) -> float
        {
            const float norm = std::clamp(0.5f - (m - centerMidi) / 14.0f, 0.05f, 0.95f);
            return plot.getY() + norm * plot.getHeight();
        };

        // Raw detected curve (amber/coral) & Corrected target line (bright cyan)
        juce::Path rawPath, tgtPath;
        bool rawOpen = false, tgtOpen = false;
        const int cap = static_cast<int>(trace.size());
        for (int i = 0; i < cap; ++i)
        {
            const auto& pt = trace[static_cast<size_t>(i)];
            const float x = plot.getX() + (static_cast<float>(i) / static_cast<float>(cap - 1)) * plot.getWidth();
            if (pt.voiced && pt.detectedMidi > 24.0f)
            {
                const float yR = midiToPlotY(pt.detectedMidi);
                const float yT = midiToPlotY(pt.targetMidi);
                if (! rawOpen) { rawPath.startNewSubPath(x, yR); rawOpen = true; }
                else           rawPath.lineTo(x, yR);
                if (! tgtOpen) { tgtPath.startNewSubPath(x, yT); tgtOpen = true; }
                else           tgtPath.lineTo(x, yT);
            }
            else
            {
                rawOpen = false;
                tgtOpen = false;
            }
        }

        g.setColour(palette::amberWarn.withAlpha(0.65f));
        g.strokePath(rawPath, juce::PathStrokeType(1.6f));
        g.setColour(palette::accentTune.withAlpha(0.32f));
        g.strokePath(tgtPath, juce::PathStrokeType(4.5f));
        g.setColour(palette::accentTune);
        g.strokePath(tgtPath, juce::PathStrokeType(2.2f));

        g.restoreState();
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(14);
        area.removeFromBottom(120); // space for pitch trace monitor

        auto topLeft  = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.52f)).reduced(10, 8);
        area.removeFromLeft(10);
        auto topRight = area.reduced(10, 8);

        topLeft.removeFromTop(18);
        auto combosL = topLeft.removeFromTop(48);
        const int cwL = (combosL.getWidth() - 12) / 3;
        auto placeC = [](juce::Rectangle<int> r, juce::Label& l, juce::ComboBox& c)
        {
            l.setBounds(r.removeFromTop(15));
            c.setBounds(r.removeFromTop(26));
        };
        placeC(combosL.removeFromLeft(cwL), modeLbl, modeBox);
        combosL.removeFromLeft(6);
        placeC(combosL.removeFromLeft(cwL), keyLbl, keyBox);
        combosL.removeFromLeft(6);
        placeC(combosL, scaleLbl, scaleBox);

        topLeft.removeFromTop(8);
        retuneKnob.setBounds(topLeft.withSizeKeepingCentre(135, std::min(145, topLeft.getHeight())));

        topRight.removeFromTop(18);
        auto bendRow = topRight.removeFromTop(48);
        placeC(bendRow.removeFromLeft(std::min(170, bendRow.getWidth())), bendLbl, bendBox);
        topRight.removeFromTop(8);
        const int kw = (topRight.getWidth() - 10) / 2;
        formantKnob.setBounds(topRight.getX(), topRight.getY(), kw, std::min(145, topRight.getHeight()));
        bendMixKnob.setBounds(topRight.getX() + kw + 10, topRight.getY(), kw, std::min(145, topRight.getHeight()));
    }

private:
    void addCombo(juce::AudioProcessorValueTreeState& apvts, const char* pid,
                  juce::ComboBox& box, std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>& att,
                  const juce::String& title, juce::Label& lbl)
    {
        lbl.setText(title, juce::dontSendNotification);
        lbl.setFont(makeFont(9.8f, true));
        lbl.setColour(juce::Label::textColourId, palette::textMuted);
        addAndMakeVisible(lbl);

        if (const auto* spec = voxcraft::params::findSpec(pid))
        {
            int idx = 1;
            for (const char* opt : spec->choices)
                box.addItem(opt, idx++);
        }
        addAndMakeVisible(box);
        att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, pid, box);
    }

    static juce::String midiToName(float midi)
    {
        if (midi <= 0.0f) return "--";
        static constexpr std::array<const char*, 12> names {
            "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
        };
        const int n = static_cast<int>(std::round(midi));
        const int pc = ((n % 12) + 12) % 12;
        const int oct = (n / 12) - 1;
        return juce::String(names[static_cast<size_t>(pc)]) + juce::String(oct);
    }

    const voxcraft::dsp::VocalChain& vocalChain;
    juce::Label modeLbl, keyLbl, scaleLbl, bendLbl;
    juce::ComboBox modeBox, keyBox, scaleBox, bendBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modeAtt, keyAtt, scaleAtt, bendAtt;
    LabeledKnob retuneKnob, formantKnob, bendMixKnob;
};

// -------------------- 2. CLEANUP DECK --------------------
class CleanupDeck : public juce::Component
{
public:
    CleanupDeck(juce::AudioProcessorValueTreeState& apvts, const voxcraft::dsp::VocalChain& chain)
        : vocalChain(chain),
          deessAmt(apvts, voxcraft::params::ids::deesserAmount, "DE-ESSER", palette::accentClean, "%"),
          deessFocus(apvts, voxcraft::params::ids::deesserFocus, "FOCUS HZ", palette::accentClean, " Hz"),
          gateThresh(apvts, voxcraft::params::ids::gateThreshold, "GATE THRESH", palette::accentTune, " dB"),
          gateAmt(apvts, voxcraft::params::ids::gateAmount, "GATE DEPTH", palette::accentTune, "%"),
          gateRel(apvts, voxcraft::params::ids::gateRelease, "RELEASE", palette::accentTune, " ms")
    {
        addAndMakeVisible(deessAmt);
        addAndMakeVisible(deessFocus);
        addAndMakeVisible(gateThresh);
        addAndMakeVisible(gateAmt);
        addAndMakeVisible(gateRel);
    }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        drawGlassCard(g, b, 11.0f, palette::accentClean, false);

        auto area = getLocalBounds().reduced(14);
        auto meterArea = area.removeFromBottom(64).toFloat();
        area.removeFromBottom(10);

        auto leftBox  = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.40f)).toFloat();
        area.removeFromLeft(10);
        auto rightBox = area.toFloat();

        auto paintSub = [&](juce::Rectangle<float> r, const char* hdr, juce::Colour c)
        {
            g.setColour(palette::bgInput.withAlpha(0.72f));
            g.fillRoundedRectangle(r, 8.0f);
            g.setColour(palette::border.withAlpha(0.85f));
            g.drawRoundedRectangle(r.reduced(0.5f), 8.0f, 1.0f);
            g.setColour(c.withAlpha(0.85f));
            g.setFont(makeFont(9.5f, true));
            g.drawText(hdr, static_cast<int>(r.getX()) + 10, static_cast<int>(r.getY()) + 6,
                       static_cast<int>(r.getWidth()) - 20, 14, juce::Justification::left);
        };
        paintSub(leftBox,  "SURGICAL DE-ESSER", palette::accentClean);
        paintSub(rightBox, "BREATH & NOISE GATE", palette::accentTune);

        g.setColour(palette::bgDeep);
        g.fillRoundedRectangle(meterArea, 8.0f);
        g.setColour(palette::border);
        g.drawRoundedRectangle(meterArea, 8.0f, 1.0f);

        const float dGr = vocalChain.getCleanupModule().getDeesserGrDb();
        const float gGr = vocalChain.getCleanupModule().getGateGrDb();

        auto topBar = meterArea.reduced(14, 9).removeFromTop(19);
        auto botBar = meterArea.reduced(14, 9).removeFromBottom(19);
        drawGrBar(g, topBar, "DE-ESS GR", dGr, 14.0f, palette::accentClean);
        drawGrBar(g, botBar, "GATE GR",   gGr, 32.0f, palette::accentTune);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(14);
        area.removeFromBottom(74);

        auto leftBox = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.40f)).reduced(10, 12);
        area.removeFromLeft(10);
        auto rightBox = area.reduced(10, 12);

        leftBox.removeFromTop(16);
        const int kwL = (leftBox.getWidth() - 8) / 2;
        const int khL = std::min(160, leftBox.getHeight());
        deessAmt.setBounds(leftBox.getX(), leftBox.getCentreY() - khL / 2, kwL, khL);
        deessFocus.setBounds(leftBox.getX() + kwL + 8, leftBox.getCentreY() - khL / 2, kwL, khL);

        rightBox.removeFromTop(16);
        const int kwR = (rightBox.getWidth() - 16) / 3;
        const int khR = std::min(160, rightBox.getHeight());
        gateThresh.setBounds(rightBox.getX(), rightBox.getCentreY() - khR / 2, kwR, khR);
        gateAmt.setBounds(rightBox.getX() + kwR + 8, rightBox.getCentreY() - khR / 2, kwR, khR);
        gateRel.setBounds(rightBox.getX() + 2 * (kwR + 8), rightBox.getCentreY() - khR / 2, kwR, khR);
    }

private:
    static void drawGrBar(juce::Graphics& g, juce::Rectangle<float> r, const char* lbl,
                          float grDb, float maxDb, juce::Colour col)
    {
        g.setFont(makeFont(10.5f, true));
        g.setColour(palette::textMuted);
        g.drawText(lbl, r.removeFromLeft(84), juce::Justification::left);

        auto valBox = r.removeFromRight(62);
        g.setColour(col);
        g.drawText("-" + juce::String(grDb, 1) + " dB", valBox, juce::Justification::right);

        auto track = r.reduced(6, 4);
        g.setColour(palette::bgCard);
        g.fillRoundedRectangle(track, 3.0f);
        const float frac = std::clamp(grDb / maxDb, 0.0f, 1.0f);
        if (frac > 0.005f)
        {
            g.setColour(col.withAlpha(0.32f));
            g.fillRoundedRectangle(track.getX(), track.getY() - 1.0f, track.getWidth() * frac, track.getHeight() + 2.0f, 3.0f);
            g.setColour(col);
            g.fillRoundedRectangle(track.getX(), track.getY(), track.getWidth() * frac, track.getHeight(), 3.0f);
        }
    }

    const voxcraft::dsp::VocalChain& vocalChain;
    LabeledKnob deessAmt, deessFocus, gateThresh, gateAmt, gateRel;
};

// -------------------- 3. TONE DECK --------------------
class ToneDeck : public juce::Component
{
public:
    ToneDeck(juce::AudioProcessorValueTreeState& apvts, const voxcraft::dsp::VocalChain& chain, double sr)
        : spectrum(apvts, chain, sr),
          lowCut(apvts, voxcraft::params::ids::eqLowCut, "LOW CUT", palette::accentTone, " Hz"),
          highCut(apvts, voxcraft::params::ids::eqHighCut, "HIGH CUT", palette::accentTone, " Hz"),
          lowGain(apvts, voxcraft::params::ids::eqLowGain, "LOW", palette::accentTone, " dB", true),
          midFreq(apvts, voxcraft::params::ids::eqMidFreq, "MID FREQ", palette::accentTone, " Hz"),
          midGain(apvts, voxcraft::params::ids::eqMidGain, "MID GAIN", palette::accentTone, " dB", true),
          midQ(apvts, voxcraft::params::ids::eqMidQ, "MID Q", palette::accentTone),
          highGain(apvts, voxcraft::params::ids::eqHighGain, "HIGH", palette::accentTone, " dB", true),
          airKnob(apvts, voxcraft::params::ids::eqAir, "DYN AIR", palette::accentAI, "%")
    {
        addAndMakeVisible(spectrum);

        charLbl.setText("EQ CHARACTER", juce::dontSendNotification);
        charLbl.setFont(makeFont(9.8f, true));
        charLbl.setColour(juce::Label::textColourId, palette::textMuted);
        addAndMakeVisible(charLbl);

        if (const auto* spec = voxcraft::params::findSpec(voxcraft::params::ids::eqCharacter))
        {
            int idx = 1;
            for (const char* opt : spec->choices)
                charBox.addItem(opt, idx++);
        }
        addAndMakeVisible(charBox);
        charAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            apvts, voxcraft::params::ids::eqCharacter, charBox);

        addAndMakeVisible(lowCut);
        addAndMakeVisible(highCut);
        addAndMakeVisible(lowGain);
        addAndMakeVisible(midFreq);
        addAndMakeVisible(midGain);
        addAndMakeVisible(midQ);
        addAndMakeVisible(highGain);
        addAndMakeVisible(airKnob);
    }

    void setSampleRate(double sr) { spectrum.setSampleRate(sr); }

    void paint(juce::Graphics& g) override
    {
        drawGlassCard(g, getLocalBounds().toFloat(), 11.0f, palette::accentTone, false);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(12);
        auto specH = static_cast<int>(area.getHeight() * 0.50f);
        spectrum.setBounds(area.removeFromTop(specH));
        area.removeFromTop(8);

        auto charCol = area.removeFromLeft(112);
        charLbl.setBounds(charCol.removeFromTop(18));
        charBox.setBounds(charCol.removeFromTop(28));
        area.removeFromLeft(8);

        const int kw = (area.getWidth() - 21) / 8;
        const int kh = area.getHeight();
        lowCut.setBounds(area.getX(), area.getY(), kw, kh);
        lowGain.setBounds(area.getX() + (kw + 3), area.getY(), kw, kh);
        midFreq.setBounds(area.getX() + 2 * (kw + 3), area.getY(), kw, kh);
        midGain.setBounds(area.getX() + 3 * (kw + 3), area.getY(), kw, kh);
        midQ.setBounds(area.getX() + 4 * (kw + 3), area.getY(), kw, kh);
        highGain.setBounds(area.getX() + 5 * (kw + 3), area.getY(), kw, kh);
        highCut.setBounds(area.getX() + 6 * (kw + 3), area.getY(), kw, kh);
        airKnob.setBounds(area.getX() + 7 * (kw + 3), area.getY(), kw, kh);
    }

private:
    SpectrumEqComponent spectrum;
    juce::Label charLbl;
    juce::ComboBox charBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> charAtt;
    LabeledKnob lowCut, highCut, lowGain, midFreq, midGain, midQ, highGain, airKnob;
};

// -------------------- 4. DYNAMICS DECK --------------------
class DynamicsDeck : public juce::Component
{
public:
    DynamicsDeck(juce::AudioProcessorValueTreeState& apvts, const voxcraft::dsp::VocalChain& chain)
        : vocalChain(chain),
          compKnob(apvts, voxcraft::params::ids::compAmount, "COMPRESSOR", palette::accentDyn, "%"),
          glueKnob(apvts, voxcraft::params::ids::glueAmount, "MAGIC GLUE", palette::accentDyn, "%"),
          tapeKnob(apvts, voxcraft::params::ids::tapeAmount, "TAPE 2X OS", palette::accentTone, "%"),
          exciterKnob(apvts, voxcraft::params::ids::exciterAmount, "EXCITER 2X", palette::accentTone, "%")
    {
        charLbl.setText("COMP CHARACTER", juce::dontSendNotification);
        charLbl.setFont(makeFont(9.8f, true));
        charLbl.setColour(juce::Label::textColourId, palette::textMuted);
        addAndMakeVisible(charLbl);

        if (const auto* spec = voxcraft::params::findSpec(voxcraft::params::ids::compCharacter))
        {
            int idx = 1;
            for (const char* opt : spec->choices)
                charBox.addItem(opt, idx++);
        }
        addAndMakeVisible(charBox);
        charAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            apvts, voxcraft::params::ids::compCharacter, charBox);

        addAndMakeVisible(compKnob);
        addAndMakeVisible(glueKnob);
        addAndMakeVisible(tapeKnob);
        addAndMakeVisible(exciterKnob);
    }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        drawGlassCard(g, b, 11.0f, palette::accentDyn, false);

        auto area = getLocalBounds().reduced(14);
        auto meterArea = area.removeFromBottom(64).toFloat();
        area.removeFromBottom(10);

        auto leftBox  = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.50f)).toFloat();
        area.removeFromLeft(10);
        auto rightBox = area.toFloat();

        auto paintSub = [&](juce::Rectangle<float> r, const char* hdr, juce::Colour c)
        {
            g.setColour(palette::bgInput.withAlpha(0.72f));
            g.fillRoundedRectangle(r, 8.0f);
            g.setColour(palette::border.withAlpha(0.85f));
            g.drawRoundedRectangle(r.reduced(0.5f), 8.0f, 1.0f);
            g.setColour(c.withAlpha(0.85f));
            g.setFont(makeFont(9.5f, true));
            g.drawText(hdr, static_cast<int>(r.getX()) + 10, static_cast<int>(r.getY()) + 6,
                       static_cast<int>(r.getWidth()) - 20, 14, juce::Justification::left);
        };
        paintSub(leftBox,  "COMPRESSOR + OPTO GLUE", palette::accentDyn);
        paintSub(rightBox, "ANALOG TAPE & HARMONICS", palette::accentTone);

        g.setColour(palette::bgDeep);
        g.fillRoundedRectangle(meterArea, 8.0f);
        g.setColour(palette::border);
        g.drawRoundedRectangle(meterArea, 8.0f, 1.0f);

        const float cGr = vocalChain.getDynamicsModule().getCompGrDb();
        const float gGr = vocalChain.getDynamicsModule().getGlueGrDb();

        auto topBar = meterArea.reduced(14, 9).removeFromTop(19);
        auto botBar = meterArea.reduced(14, 9).removeFromBottom(19);
        drawGrBar(g, topBar, "COMP GR", cGr, 18.0f, palette::accentDyn);
        drawGrBar(g, botBar, "GLUE GR", gGr, 12.0f, palette::accentTone);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(14);
        area.removeFromBottom(74);

        auto leftBox = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.50f)).reduced(10, 10);
        area.removeFromLeft(10);
        auto rightBox = area.reduced(10, 10);

        leftBox.removeFromTop(18);
        auto top = leftBox.removeFromTop(44);
        charLbl.setBounds(top.removeFromTop(15));
        charBox.setBounds(top.removeFromTop(26).removeFromLeft(190));

        leftBox.removeFromTop(8);
        const int kwL = (leftBox.getWidth() - 10) / 2;
        const int khL = std::min(150, leftBox.getHeight());
        compKnob.setBounds(leftBox.getX(), leftBox.getY(), kwL, khL);
        glueKnob.setBounds(leftBox.getX() + kwL + 10, leftBox.getY(), kwL, khL);

        rightBox.removeFromTop(18);
        const int kwR = (rightBox.getWidth() - 10) / 2;
        const int khR = std::min(165, rightBox.getHeight());
        tapeKnob.setBounds(rightBox.getX(), rightBox.getCentreY() - khR / 2, kwR, khR);
        exciterKnob.setBounds(rightBox.getX() + kwR + 10, rightBox.getCentreY() - khR / 2, kwR, khR);
    }

private:
    static void drawGrBar(juce::Graphics& g, juce::Rectangle<float> r, const char* lbl,
                          float grDb, float maxDb, juce::Colour col)
    {
        g.setFont(makeFont(10.5f, true));
        g.setColour(palette::textMuted);
        g.drawText(lbl, r.removeFromLeft(84), juce::Justification::left);

        auto valBox = r.removeFromRight(62);
        g.setColour(col);
        g.drawText("-" + juce::String(grDb, 1) + " dB", valBox, juce::Justification::right);

        auto track = r.reduced(6, 4);
        g.setColour(palette::bgCard);
        g.fillRoundedRectangle(track, 3.0f);
        const float frac = std::clamp(grDb / maxDb, 0.0f, 1.0f);
        if (frac > 0.005f)
        {
            g.setColour(col.withAlpha(0.32f));
            g.fillRoundedRectangle(track.getX(), track.getY() - 1.0f, track.getWidth() * frac, track.getHeight() + 2.0f, 3.0f);
            g.setColour(col);
            g.fillRoundedRectangle(track.getX(), track.getY(), track.getWidth() * frac, track.getHeight(), 3.0f);
        }
    }

    const voxcraft::dsp::VocalChain& vocalChain;
    juce::Label charLbl;
    juce::ComboBox charBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> charAtt;
    LabeledKnob compKnob, glueKnob, tapeKnob, exciterKnob;
};

// -------------------- 5. SPACE DECK --------------------
class SpaceDeck : public juce::Component
{
public:
    SpaceDeck(juce::AudioProcessorValueTreeState& apvts, const voxcraft::dsp::VocalChain& chain)
        : vocalChain(chain),
          revMix(apvts, voxcraft::params::ids::reverbMix, "REV MIX", palette::accentSpace, "%"),
          revTime(apvts, voxcraft::params::ids::reverbTime, "REV TIME", palette::accentSpace, " s"),
          revTone(apvts, voxcraft::params::ids::reverbTone, "REV TONE", palette::accentSpace, "%", true),
          delMix(apvts, voxcraft::params::ids::delayMix, "DLY MIX", palette::accentTune, "%"),
          delFb(apvts, voxcraft::params::ids::delayFeedback, "FEEDBACK", palette::accentTune, "%"),
          delTone(apvts, voxcraft::params::ids::delayTone, "DLY TONE", palette::accentTune, "%", true),
          duckKnob(apvts, voxcraft::params::ids::spaceDuck, "VOCAL DUCK", palette::accentAI, "%")
    {
        revLbl.setText("ALGORITMO REVERB (ABBEY ROAD EQ)", juce::dontSendNotification);
        revLbl.setFont(makeFont(9.5f, true));
        revLbl.setColour(juce::Label::textColourId, palette::accentSpace);
        addAndMakeVisible(revLbl);

        if (const auto* spec = voxcraft::params::findSpec(voxcraft::params::ids::reverbType))
        {
            int idx = 1;
            for (const char* opt : spec->choices)
                revBox.addItem(opt, idx++);
        }
        addAndMakeVisible(revBox);
        revAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            apvts, voxcraft::params::ids::reverbType, revBox);

        delayToggle.setButtonText("DELAY ON");
        delayToggle.setClickingTogglesState(true);
        delayToggle.setColour(juce::TextButton::buttonOnColourId, palette::accentTune.withAlpha(0.32f));
        addAndMakeVisible(delayToggle);
        delayOnAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            apvts, voxcraft::params::ids::delayOn, delayToggle);

        if (const auto* spec = voxcraft::params::findSpec(voxcraft::params::ids::delaySyncDiv))
        {
            int idx = 1;
            for (const char* opt : spec->choices)
                syncBox.addItem(opt, idx++);
        }
        addAndMakeVisible(syncBox);
        syncAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            apvts, voxcraft::params::ids::delaySyncDiv, syncBox);

        addAndMakeVisible(revMix);
        addAndMakeVisible(revTime);
        addAndMakeVisible(revTone);
        addAndMakeVisible(delMix);
        addAndMakeVisible(delFb);
        addAndMakeVisible(delTone);
        addAndMakeVisible(duckKnob);
    }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        drawGlassCard(g, b, 11.0f, palette::accentSpace, false);

        auto area = getLocalBounds().reduced(14);
        auto meterArea = area.removeFromBottom(36).toFloat();
        area.removeFromBottom(8);

        auto leftBox  = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.43f)).toFloat();
        area.removeFromLeft(8);
        auto rightBox = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.77f)).toFloat();

        auto paintSub = [&](juce::Rectangle<float> r)
        {
            g.setColour(palette::bgInput.withAlpha(0.72f));
            g.fillRoundedRectangle(r, 8.0f);
            g.setColour(palette::border.withAlpha(0.85f));
            g.drawRoundedRectangle(r.reduced(0.5f), 8.0f, 1.0f);
        };
        paintSub(leftBox);
        paintSub(rightBox);

        g.setColour(palette::bgDeep);
        g.fillRoundedRectangle(meterArea, 7.0f);
        g.setColour(palette::border);
        g.drawRoundedRectangle(meterArea, 7.0f, 1.0f);

        const float dGr = vocalChain.getSpaceModule().getDuckGrDb();
        auto r = meterArea.reduced(12, 7);
        g.setFont(makeFont(10.5f, true));
        g.setColour(palette::textMuted);
        g.drawText("SPACE DUCKING", r.removeFromLeft(114), juce::Justification::left);
        g.setColour(palette::accentSpace);
        g.drawText("-" + juce::String(dGr, 1) + " dB", r.removeFromRight(60), juce::Justification::right);

        auto track = r.reduced(6, 5);
        g.setColour(palette::bgCard);
        g.fillRoundedRectangle(track, 3.0f);
        const float frac = std::clamp(dGr / 18.0f, 0.0f, 1.0f);
        if (frac > 0.005f)
        {
            g.setColour(palette::accentSpace);
            g.fillRoundedRectangle(track.getX(), track.getY(), track.getWidth() * frac, track.getHeight(), 3.0f);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(14);
        area.removeFromBottom(44);

        auto leftBox = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.43f)).reduced(8, 8);
        area.removeFromLeft(8);
        auto rightBox = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.77f)).reduced(8, 8);
        area.removeFromLeft(8);
        auto duckArea = area;

        revLbl.setBounds(leftBox.removeFromTop(15));
        revBox.setBounds(leftBox.removeFromTop(26));
        leftBox.removeFromTop(8);
        const int kwL = (leftBox.getWidth() - 8) / 3;
        const int khL = std::min(160, leftBox.getHeight());
        revMix.setBounds(leftBox.getX(), leftBox.getY(), kwL, khL);
        revTime.setBounds(leftBox.getX() + kwL + 4, leftBox.getY(), kwL, khL);
        revTone.setBounds(leftBox.getX() + 2 * (kwL + 4), leftBox.getY(), kwL, khL);

        auto delHdr = rightBox.removeFromTop(41);
        delHdr.removeFromTop(13);
        delayToggle.setBounds(delHdr.removeFromLeft(90).withHeight(26));
        delHdr.removeFromLeft(6);
        syncBox.setBounds(delHdr.removeFromLeft(110).withHeight(26));
        rightBox.removeFromTop(8);
        const int kwR = (rightBox.getWidth() - 8) / 3;
        const int khR = std::min(160, rightBox.getHeight());
        delMix.setBounds(rightBox.getX(), rightBox.getY(), kwR, khR);
        delFb.setBounds(rightBox.getX() + kwR + 4, rightBox.getY(), kwR, khR);
        delTone.setBounds(rightBox.getX() + 2 * (kwR + 4), rightBox.getY(), kwR, khR);

        duckKnob.setBounds(duckArea.withSizeKeepingCentre(duckArea.getWidth(), std::min(160, duckArea.getHeight())));
    }

private:
    const voxcraft::dsp::VocalChain& vocalChain;
    juce::Label revLbl;
    juce::ComboBox revBox, syncBox;
    juce::TextButton delayToggle;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> revAtt, syncAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> delayOnAtt;
    LabeledKnob revMix, revTime, revTone, delMix, delFb, delTone, duckKnob;
};

// -------------------- 6. FX DECK --------------------
class FxDeck : public juce::Component
{
public:
    explicit FxDeck(juce::AudioProcessorValueTreeState& apvts)
        : fx1Amt(apvts, voxcraft::params::ids::fx1Amount, "FX 1 AMOUNT", palette::accentFx, "%"),
          fx2Amt(apvts, voxcraft::params::ids::fx2Amount, "FX 2 AMOUNT", palette::accentFx, "%")
    {
        setupSlot(apvts, "FX RACK SLOT 1", voxcraft::params::ids::fx1Type, voxcraft::params::ids::fx1PostSpace,
                  lbl1, box1, post1, att1, postAtt1);
        setupSlot(apvts, "FX RACK SLOT 2", voxcraft::params::ids::fx2Type, voxcraft::params::ids::fx2PostSpace,
                  lbl2, box2, post2, att2, postAtt2);
        addAndMakeVisible(fx1Amt);
        addAndMakeVisible(fx2Amt);
    }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        drawGlassCard(g, b, 11.0f, palette::accentFx, false);

        auto area = getLocalBounds().reduced(16);
        auto left  = area.removeFromLeft(area.getWidth() / 2 - 8).toFloat();
        area.removeFromLeft(16);
        auto right = area.toFloat();

        for (const auto& box : { left, right })
        {
            g.setColour(palette::bgInput.withAlpha(0.72f));
            g.fillRoundedRectangle(box, 9.0f);
            g.setColour(palette::border.withAlpha(0.85f));
            g.drawRoundedRectangle(box.reduced(0.5f), 9.0f, 1.0f);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(16);
        auto left = area.removeFromLeft(area.getWidth() / 2 - 8).reduced(14);
        area.removeFromLeft(16);
        auto right = area.reduced(14);

        auto layoutSlot = [](juce::Rectangle<int> r, juce::Label& l, juce::ComboBox& c,
                             juce::TextButton& post, LabeledKnob& k)
        {
            l.setBounds(r.removeFromTop(18));
            auto topRow = r.removeFromTop(30);
            post.setBounds(topRow.removeFromRight(88));
            topRow.removeFromRight(8);
            c.setBounds(topRow);
            r.removeFromTop(14);
            k.setBounds(r.withSizeKeepingCentre(145, std::min(165, r.getHeight())));
        };

        layoutSlot(left, lbl1, box1, post1, fx1Amt);
        layoutSlot(right, lbl2, box2, post2, fx2Amt);
    }

private:
    void setupSlot(juce::AudioProcessorValueTreeState& apvts,
                   const juce::String& title, const char* typeId, const char* postId,
                   juce::Label& lbl, juce::ComboBox& box, juce::TextButton& postBtn,
                   std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>& boxAtt,
                   std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>& postAtt)
    {
        lbl.setText(title, juce::dontSendNotification);
        lbl.setFont(makeFont(10.5f, true));
        lbl.setColour(juce::Label::textColourId, palette::accentFx);
        addAndMakeVisible(lbl);

        if (const auto* spec = voxcraft::params::findSpec(typeId))
        {
            int idx = 1;
            for (const char* opt : spec->choices)
                box.addItem(opt, idx++);
        }
        addAndMakeVisible(box);
        boxAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, typeId, box);

        postBtn.setButtonText("+ SPACE");
        postBtn.setTooltip(voxcraft::u8("OFF = Apenas Voz | ON = Processa tamb\xc3\xa9m Reverb e Delay"));
        postBtn.setClickingTogglesState(true);
        postBtn.setColour(juce::TextButton::buttonOnColourId, palette::accentFx.withAlpha(0.32f));
        addAndMakeVisible(postBtn);
        postAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, postId, postBtn);
    }

    juce::Label lbl1, lbl2;
    juce::ComboBox box1, box2;
    juce::TextButton post1, post2;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> att1, att2;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> postAtt1, postAtt2;
    LabeledKnob fx1Amt, fx2Amt;
};

// -------------------- MODULE CONTAINER WITH 6 SIGNAL-FLOW TABS --------------------
class ModuleRackComponent : public juce::Component,
                            private juce::Timer
{
public:
    explicit ModuleRackComponent(VoxCraftAudioProcessor& proc)
        : processor(proc),
          tuneDeck(proc.getAPVTS(), proc.getVocalChain()),
          cleanupDeck(proc.getAPVTS(), proc.getVocalChain()),
          toneDeck(proc.getAPVTS(), proc.getVocalChain(), proc.getSampleRate()),
          dynamicsDeck(proc.getAPVTS(), proc.getVocalChain()),
          spaceDeck(proc.getAPVTS(), proc.getVocalChain()),
          fxDeck(proc.getAPVTS())
    {
        auto& apvts = processor.getAPVTS();

        tabs[0] = std::make_unique<ModuleTabCard>(apvts, voxcraft::params::ids::tuneOn,     "TUNE",     palette::accentTune,  [this] { selectTab(0); });
        tabs[1] = std::make_unique<ModuleTabCard>(apvts, voxcraft::params::ids::cleanupOn,  "CLEANUP",  palette::accentClean, [this] { selectTab(1); });
        tabs[2] = std::make_unique<ModuleTabCard>(apvts, voxcraft::params::ids::toneOn,     "TONE",     palette::accentTone,  [this] { selectTab(2); });
        tabs[3] = std::make_unique<ModuleTabCard>(apvts, voxcraft::params::ids::dynamicsOn, "DYNAMICS", palette::accentDyn,   [this] { selectTab(3); });
        tabs[4] = std::make_unique<ModuleTabCard>(apvts, voxcraft::params::ids::spaceOn,    "SPACE",    palette::accentSpace, [this] { selectTab(4); });
        tabs[5] = std::make_unique<ModuleTabCard>(apvts, voxcraft::params::ids::fxOn,       "FX",       palette::accentFx,    [this] { selectTab(5); });

        for (auto& t : tabs)
            addAndMakeVisible(*t);

        addChildComponent(tuneDeck);
        addChildComponent(cleanupDeck);
        addChildComponent(toneDeck);
        addChildComponent(dynamicsDeck);
        addChildComponent(spaceDeck);
        addChildComponent(fxDeck);

        selectTab(2); // Open on Tone (Spectrum EQ) by default
        startTimerHz(24);
    }

    ~ModuleRackComponent() override
    {
        stopTimer();
    }

    void selectTab(int idx)
    {
        activeIndex = std::clamp(idx, 0, 5);
        for (int i = 0; i < 6; ++i)
            tabs[static_cast<size_t>(i)]->setSelected(i == activeIndex);

        tuneDeck.setVisible(activeIndex == 0);
        cleanupDeck.setVisible(activeIndex == 1);
        toneDeck.setVisible(activeIndex == 2);
        dynamicsDeck.setVisible(activeIndex == 3);
        spaceDeck.setVisible(activeIndex == 4);
        fxDeck.setVisible(activeIndex == 5);
        repaint();
    }

    juce::Colour getActiveAccentColour() const noexcept
    {
        static const std::array<juce::Colour, 6> cols {
            palette::accentTune, palette::accentClean, palette::accentTone,
            palette::accentDyn, palette::accentSpace, palette::accentFx
        };
        return cols[static_cast<size_t>(std::clamp(activeIndex, 0, 5))];
    }

    void paint(juce::Graphics& g) override
    {
        // Draw glowing signal-flow arrows between the 6 tabs
        g.setFont(makeFont(12.0f, true));
        for (int i = 0; i < 5; ++i)
        {
            const auto r1 = tabs[static_cast<size_t>(i)]->getBounds();
            const auto r2 = tabs[static_cast<size_t>(i + 1)]->getBounds();
            const int gapX = r1.getRight();
            const int gapW = std::max(4, r2.getX() - gapX);
            g.setColour((i == activeIndex || i + 1 == activeIndex) ? palette::textMuted : palette::textDim.withAlpha(0.6f));
            g.drawText(">", gapX, r1.getY(), gapW, r1.getHeight(), juce::Justification::centred);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds();
        auto tabStrip = area.removeFromTop(58);
        const int gap = 12;
        const int tw = (tabStrip.getWidth() - gap * 5) / 6;
        for (int i = 0; i < 6; ++i)
            tabs[static_cast<size_t>(i)]->setBounds(tabStrip.getX() + i * (tw + gap), tabStrip.getY(), tw, 58);

        area.removeFromTop(8);
        tuneDeck.setBounds(area);
        cleanupDeck.setBounds(area);
        toneDeck.setBounds(area);
        dynamicsDeck.setBounds(area);
        spaceDeck.setBounds(area);
        fxDeck.setBounds(area);
    }

private:
    void timerCallback() override
    {
        const auto& chain = processor.getVocalChain();
        const auto& apvts = processor.getAPVTS();

        const bool voiced = chain.getTuneModule().isVoiced();
        const int spd = static_cast<int>(apvts.getRawParameterValue(voxcraft::params::ids::tuneRetuneSpeed)->load());
        const int tMode = static_cast<int>(apvts.getRawParameterValue(voxcraft::params::ids::tuneMode)->load());
        tabs[0]->setMeterInfo(juce::String(tMode == 0 ? "Live " : "Studio ") + juce::String(spd) + "%",
                              voiced ? std::min(1.0f, std::abs(chain.getTuneModule().getCorrectionCents()) / 50.0f) : 0.0f);

        const float dGr = chain.getCleanupModule().getDeesserGrDb();
        const float gGr = chain.getCleanupModule().getGateGrDb();
        tabs[1]->setMeterInfo(dGr > 0.3f ? ("De-Ess -" + juce::String(dGr, 1) + "dB") : "De-Ess + Gate",
                              std::clamp(std::max(dGr / 10.0f, gGr / 24.0f), 0.0f, 1.0f));

        const int eqIdx = static_cast<int>(apvts.getRawParameterValue(voxcraft::params::ids::eqCharacter)->load());
        const auto& eqNames = voxcraft::params::eqCharacterChoices();
        tabs[2]->setMeterInfo(eqNames[static_cast<size_t>(std::clamp(eqIdx, 0, 7))],
                              std::clamp(chain.getInputPeak() * 1.3f, 0.0f, 1.0f));
        toneDeck.setSampleRate(processor.getSampleRate());

        const float cGr = chain.getDynamicsModule().getCompGrDb();
        const int cIdx = static_cast<int>(apvts.getRawParameterValue(voxcraft::params::ids::compCharacter)->load());
        const auto& compNames = voxcraft::params::compCharacterChoices();
        tabs[3]->setMeterInfo(cGr > 0.2f ? ("-" + juce::String(cGr, 1) + "dB GR") : compNames[static_cast<size_t>(std::clamp(cIdx, 0, 5))],
                              std::clamp(cGr / 14.0f, 0.0f, 1.0f));

        const int revMixPct = static_cast<int>(apvts.getRawParameterValue(voxcraft::params::ids::reverbMix)->load());
        const float duckDb = chain.getSpaceModule().getDuckGrDb();
        tabs[4]->setMeterInfo("Rev " + juce::String(revMixPct) + "%", std::clamp(duckDb / 14.0f, 0.0f, 1.0f));

        const int fx1Idx = static_cast<int>(apvts.getRawParameterValue(voxcraft::params::ids::fx1Type)->load());
        const auto& fxNames = voxcraft::params::fxTypeChoices();
        tabs[5]->setMeterInfo(fx1Idx > 0 ? fxNames[static_cast<size_t>(std::clamp(fx1Idx, 0, 10))] : "Dual Slot",
                              fx1Idx > 0 ? 0.55f : 0.0f);

        if (activeIndex == 0) tuneDeck.repaint();
        else if (activeIndex == 1) cleanupDeck.repaint();
        else if (activeIndex == 3) dynamicsDeck.repaint();
        else if (activeIndex == 4) spaceDeck.repaint();
    }

    VoxCraftAudioProcessor& processor;
    std::array<std::unique_ptr<ModuleTabCard>, 6> tabs;
    TuneDeck     tuneDeck;
    CleanupDeck  cleanupDeck;
    ToneDeck     toneDeck;
    DynamicsDeck dynamicsDeck;
    SpaceDeck    spaceDeck;
    FxDeck       fxDeck;
    int activeIndex = 2;
};

} // namespace voxcraft::ui
