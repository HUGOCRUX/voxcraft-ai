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

        g.setColour(selected ? palette::bgCard.brighter(0.08f) : palette::bgPanel);
        g.fillRoundedRectangle(b, 8.0f);

        g.setColour(selected ? accentCol : palette::border);
        g.drawRoundedRectangle(b, 8.0f, selected ? 1.6f : 1.0f);

        // Top accent bar
        if (isOn)
        {
            g.setColour(accentCol.withAlpha(selected ? 0.95f : 0.45f));
            g.fillRoundedRectangle(b.getX() + 6.0f, b.getY() + 2.0f, b.getWidth() - 12.0f, 2.5f, 1.2f);
        }

        // LED dot inside powerBtn area
        auto pBounds = powerBtn.getBounds().toFloat();
        g.setColour(isOn ? accentCol : palette::textDim.withAlpha(0.4f));
        g.fillEllipse(pBounds.getCentreX() - 4.5f, pBounds.getCentreY() - 4.5f, 9.0f, 9.0f);
        if (isOn)
        {
            g.setColour(accentCol.withAlpha(0.3f));
            g.fillEllipse(pBounds.getCentreX() - 7.5f, pBounds.getCentreY() - 7.5f, 15.0f, 15.0f);
        }

        // Title + live activity text
        g.setColour(isOn ? palette::textMain : palette::textDim);
        g.setFont(makeFont(11.5f, true));
        g.drawText(title, static_cast<int>(b.getX()) + 26, static_cast<int>(b.getY()) + 7,
                   static_cast<int>(b.getWidth()) - 32, 16, juce::Justification::left);

        g.setColour(isOn ? accentCol.withAlpha(0.9f) : palette::textDim);
        g.setFont(makeFont(10.0f));
        g.drawText(meterText, static_cast<int>(b.getX()) + 8, static_cast<int>(b.getBottom()) - 21,
                   static_cast<int>(b.getWidth()) - 16, 14, juce::Justification::left, true);

        // Thin activity bar
        if (activity > 0.01f && isOn)
        {
            g.setColour(accentCol.withAlpha(0.75f));
            g.fillRoundedRectangle(b.getX() + 8.0f, b.getBottom() - 6.0f,
                                   (b.getWidth() - 16.0f) * activity, 2.5f, 1.0f);
        }
    }

    void resized() override
    {
        powerBtn.setBounds(4, 4, 22, 22);
        powerBtn.setAlpha(0.0f); // Invisible hit target; LED painted cleanly in paint()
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

// -------------------- 1. TUNE DECK --------------------
class TuneDeck : public juce::Component
{
public:
    TuneDeck(juce::AudioProcessorValueTreeState& apvts, const voxcraft::dsp::VocalChain& chain)
        : vocalChain(chain),
          retuneKnob(apvts, voxcraft::params::ids::tuneRetuneSpeed, "RETUNE SPEED", palette::accentTune, "%"),
          formantKnob(apvts, voxcraft::params::ids::tuneBendFormant, "BEND FORMANT", palette::accentTune, " st", true),
          bendMixKnob(apvts, voxcraft::params::ids::tuneBendMix, "BEND MIX", palette::accentTune, "%")
    {
        addCombo(apvts, voxcraft::params::ids::tuneMode, modeBox, modeAtt, "MODE", modeLbl);
        addCombo(apvts, voxcraft::params::ids::tuneKey, keyBox, keyAtt, "KEY", keyLbl);
        addCombo(apvts, voxcraft::params::ids::tuneScale, scaleBox, scaleAtt, "SCALE", scaleLbl);
        addCombo(apvts, voxcraft::params::ids::tuneBendOctave, bendBox, bendAtt, "OCTAVE BEND", bendLbl);

        addAndMakeVisible(retuneKnob);
        addAndMakeVisible(formantKnob);
        addAndMakeVisible(bendMixKnob);
    }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour(palette::bgPanel);
        g.fillRoundedRectangle(b, 10.0f);
        g.setColour(palette::border);
        g.drawRoundedRectangle(b.reduced(0.5f), 10.0f, 1.0f);

        // Live Pitch Correction Monitor Bar at bottom
        auto monitor = getLocalBounds().reduced(16).removeFromBottom(52).toFloat();
        g.setColour(palette::bgInput);
        g.fillRoundedRectangle(monitor, 8.0f);
        g.setColour(palette::border);
        g.drawRoundedRectangle(monitor, 8.0f, 1.0f);

        const auto& tune = vocalChain.getTuneModule();
        const bool voiced = tune.isVoiced();
        const float detMidi = tune.getDetectedMidi();
        const float tgtMidi = tune.getTargetMidi();
        const float cents   = tune.getCorrectionCents();

        g.setFont(makeFont(12.5f, true));
        g.setColour(voiced ? palette::accentTune : palette::textDim);
        const juce::String noteTxt = voiced
            ? ("In: " + midiToName(detMidi) + "   ->   Target: " + midiToName(tgtMidi)
               + "   (" + juce::String(cents, 0) + " cents)")
            : "Sing or play vocal to see real-time pitch tracking";
        g.drawText(noteTxt, monitor.reduced(12, 4).removeFromTop(22), juce::Justification::centred);

        // Center pitch correction meter bar
        auto bar = monitor.reduced(36, 0).removeFromBottom(12).reduced(0, 2);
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
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(16);
        area.removeFromBottom(60); // space for pitch monitor

        auto topRow = area.removeFromTop(54);
        const int colW = (topRow.getWidth() - 30) / 4;
        auto placeCombo = [&](juce::Label& l, juce::ComboBox& c, int idx)
        {
            auto col = juce::Rectangle<int>(topRow.getX() + idx * (colW + 10), topRow.getY(), colW, topRow.getHeight());
            l.setBounds(col.removeFromTop(16));
            c.setBounds(col.removeFromTop(28));
        };
        placeCombo(modeLbl, modeBox, 0);
        placeCombo(keyLbl, keyBox, 1);
        placeCombo(scaleLbl, scaleBox, 2);
        placeCombo(bendLbl, bendBox, 3);

        area.removeFromTop(14);
        const int kw = (area.getWidth() - 20) / 3;
        retuneKnob.setBounds(area.getX(), area.getY(), kw, std::min(155, area.getHeight()));
        formantKnob.setBounds(area.getX() + kw + 10, area.getY(), kw, std::min(155, area.getHeight()));
        bendMixKnob.setBounds(area.getX() + 2 * (kw + 10), area.getY(), kw, std::min(155, area.getHeight()));
    }

private:
    void addCombo(juce::AudioProcessorValueTreeState& apvts, const char* pid,
                  juce::ComboBox& box, std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>& att,
                  const juce::String& title, juce::Label& lbl)
    {
        lbl.setText(title, juce::dontSendNotification);
        lbl.setFont(makeFont(10.5f, true));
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
          deessFocus(apvts, voxcraft::params::ids::deesserFocus, "FOCUS", palette::accentClean, " Hz"),
          gateThresh(apvts, voxcraft::params::ids::gateThreshold, "GATE THRESH", palette::accentClean, " dB"),
          gateAmt(apvts, voxcraft::params::ids::gateAmount, "GATE DEPTH", palette::accentClean, "%"),
          gateRel(apvts, voxcraft::params::ids::gateRelease, "RELEASE", palette::accentClean, " ms")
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
        g.setColour(palette::bgPanel);
        g.fillRoundedRectangle(b, 10.0f);
        g.setColour(palette::border);
        g.drawRoundedRectangle(b.reduced(0.5f), 10.0f, 1.0f);

        auto meterArea = getLocalBounds().reduced(16).removeFromBottom(58).toFloat();
        g.setColour(palette::bgInput);
        g.fillRoundedRectangle(meterArea, 8.0f);
        g.setColour(palette::border);
        g.drawRoundedRectangle(meterArea, 8.0f, 1.0f);

        const float dGr = vocalChain.getCleanupModule().getDeesserGrDb();
        const float gGr = vocalChain.getCleanupModule().getGateGrDb();

        auto topBar = meterArea.reduced(14, 8).removeFromTop(18);
        auto botBar = meterArea.reduced(14, 8).removeFromBottom(18);
        drawGrBar(g, topBar, "DE-ESS GR", dGr, 14.0f, palette::accentClean);
        drawGrBar(g, botBar, "GATE GR",   gGr, 32.0f, palette::accentTune);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(16);
        area.removeFromBottom(68);
        const int kw = (area.getWidth() - 24) / 5;
        const int kh = std::min(165, area.getHeight());
        const int y  = area.getCentreY() - kh / 2;
        deessAmt.setBounds(area.getX(), y, kw, kh);
        deessFocus.setBounds(area.getX() + (kw + 6), y, kw, kh);
        gateThresh.setBounds(area.getX() + 2 * (kw + 6), y, kw, kh);
        gateAmt.setBounds(area.getX() + 3 * (kw + 6), y, kw, kh);
        gateRel.setBounds(area.getX() + 4 * (kw + 6), y, kw, kh);
    }

private:
    static void drawGrBar(juce::Graphics& g, juce::Rectangle<float> r, const char* lbl,
                          float grDb, float maxDb, juce::Colour col)
    {
        g.setFont(makeFont(10.5f, true));
        g.setColour(palette::textMuted);
        g.drawText(lbl, r.removeFromLeft(80), juce::Justification::left);

        auto valBox = r.removeFromRight(58);
        g.setColour(col);
        g.drawText("-" + juce::String(grDb, 1) + " dB", valBox, juce::Justification::right);

        auto track = r.reduced(6, 4);
        g.setColour(palette::bgCard);
        g.fillRoundedRectangle(track, 3.0f);
        const float frac = std::clamp(grDb / maxDb, 0.0f, 1.0f);
        if (frac > 0.005f)
        {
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
          airKnob(apvts, voxcraft::params::ids::eqAir, "AIR", palette::accentTone, "%")
    {
        addAndMakeVisible(spectrum);

        charLbl.setText("CHARACTER", juce::dontSendNotification);
        charLbl.setFont(makeFont(10.0f, true));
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
        auto b = getLocalBounds().toFloat();
        g.setColour(palette::bgPanel);
        g.fillRoundedRectangle(b, 10.0f);
        g.setColour(palette::border);
        g.drawRoundedRectangle(b.reduced(0.5f), 10.0f, 1.0f);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(12);
        auto specH = static_cast<int>(area.getHeight() * 0.46f);
        spectrum.setBounds(area.removeFromTop(specH));
        area.removeFromTop(8);

        auto charCol = area.removeFromLeft(110);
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
          tapeKnob(apvts, voxcraft::params::ids::tapeAmount, "TAPE SAT", palette::accentDyn, "%"),
          exciterKnob(apvts, voxcraft::params::ids::exciterAmount, "EXCITER", palette::accentDyn, "%")
    {
        charLbl.setText("COMP CHARACTER", juce::dontSendNotification);
        charLbl.setFont(makeFont(10.5f, true));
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
        g.setColour(palette::bgPanel);
        g.fillRoundedRectangle(b, 10.0f);
        g.setColour(palette::border);
        g.drawRoundedRectangle(b.reduced(0.5f), 10.0f, 1.0f);

        auto meterArea = getLocalBounds().reduced(16).removeFromBottom(58).toFloat();
        g.setColour(palette::bgInput);
        g.fillRoundedRectangle(meterArea, 8.0f);
        g.setColour(palette::border);
        g.drawRoundedRectangle(meterArea, 8.0f, 1.0f);

        const float cGr = vocalChain.getDynamicsModule().getCompGrDb();
        const float gGr = vocalChain.getDynamicsModule().getGlueGrDb();

        auto topBar = meterArea.reduced(14, 8).removeFromTop(18);
        auto botBar = meterArea.reduced(14, 8).removeFromBottom(18);
        drawGrBar(g, topBar, "COMP GR", cGr, 18.0f, palette::accentDyn);
        drawGrBar(g, botBar, "GLUE GR", gGr, 12.0f, palette::accentTone);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(16);
        area.removeFromBottom(68);

        auto top = area.removeFromTop(50);
        charLbl.setBounds(top.removeFromTop(16));
        charBox.setBounds(top.removeFromTop(28).removeFromLeft(190));

        area.removeFromTop(10);
        const int kw = (area.getWidth() - 18) / 4;
        const int kh = std::min(155, area.getHeight());
        compKnob.setBounds(area.getX(), area.getY(), kw, kh);
        glueKnob.setBounds(area.getX() + (kw + 6), area.getY(), kw, kh);
        tapeKnob.setBounds(area.getX() + 2 * (kw + 6), area.getY(), kw, kh);
        exciterKnob.setBounds(area.getX() + 3 * (kw + 6), area.getY(), kw, kh);
    }

private:
    static void drawGrBar(juce::Graphics& g, juce::Rectangle<float> r, const char* lbl,
                          float grDb, float maxDb, juce::Colour col)
    {
        g.setFont(makeFont(10.5f, true));
        g.setColour(palette::textMuted);
        g.drawText(lbl, r.removeFromLeft(80), juce::Justification::left);

        auto valBox = r.removeFromRight(58);
        g.setColour(col);
        g.drawText("-" + juce::String(grDb, 1) + " dB", valBox, juce::Justification::right);

        auto track = r.reduced(6, 4);
        g.setColour(palette::bgCard);
        g.fillRoundedRectangle(track, 3.0f);
        const float frac = std::clamp(grDb / maxDb, 0.0f, 1.0f);
        if (frac > 0.005f)
        {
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
          delMix(apvts, voxcraft::params::ids::delayMix, "DLY MIX", palette::accentSpace, "%"),
          delFb(apvts, voxcraft::params::ids::delayFeedback, "FEEDBACK", palette::accentSpace, "%"),
          delTone(apvts, voxcraft::params::ids::delayTone, "DLY TONE", palette::accentSpace, "%", true),
          duckKnob(apvts, voxcraft::params::ids::spaceDuck, "VOCAL DUCK", palette::accentSpace, "%")
    {
        revLbl.setText("REVERB TYPE", juce::dontSendNotification);
        revLbl.setFont(makeFont(10.0f, true));
        revLbl.setColour(juce::Label::textColourId, palette::textMuted);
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
        g.setColour(palette::bgPanel);
        g.fillRoundedRectangle(b, 10.0f);
        g.setColour(palette::border);
        g.drawRoundedRectangle(b.reduced(0.5f), 10.0f, 1.0f);

        auto meterArea = getLocalBounds().reduced(16).removeFromBottom(32).toFloat();
        g.setColour(palette::bgInput);
        g.fillRoundedRectangle(meterArea, 6.0f);
        g.setColour(palette::border);
        g.drawRoundedRectangle(meterArea, 6.0f, 1.0f);

        const float dGr = vocalChain.getSpaceModule().getDuckGrDb();
        auto r = meterArea.reduced(12, 6);
        g.setFont(makeFont(10.5f, true));
        g.setColour(palette::textMuted);
        g.drawText("SPACE DUCKING", r.removeFromLeft(110), juce::Justification::left);
        g.setColour(palette::accentSpace);
        g.drawText("-" + juce::String(dGr, 1) + " dB", r.removeFromRight(58), juce::Justification::right);

        auto track = r.reduced(6, 4);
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
        auto area = getLocalBounds().reduced(16);
        area.removeFromBottom(40);

        auto topRow = area.removeFromTop(48);
        auto leftCtrl = topRow.removeFromLeft(topRow.getWidth() / 2);
        revLbl.setBounds(leftCtrl.removeFromTop(16));
        revBox.setBounds(leftCtrl.removeFromTop(28).reduced(0, 0).withTrimmedRight(10));

        topRow.removeFromTop(16);
        delayToggle.setBounds(topRow.removeFromLeft(95).withHeight(28));
        topRow.removeFromLeft(8);
        syncBox.setBounds(topRow.removeFromLeft(105).withHeight(28));

        area.removeFromTop(8);
        const int kw = (area.getWidth() - 24) / 7;
        const int kh = std::min(165, area.getHeight());
        revMix.setBounds(area.getX(), area.getY(), kw, kh);
        revTime.setBounds(area.getX() + (kw + 4), area.getY(), kw, kh);
        revTone.setBounds(area.getX() + 2 * (kw + 4), area.getY(), kw, kh);
        delMix.setBounds(area.getX() + 3 * (kw + 4), area.getY(), kw, kh);
        delFb.setBounds(area.getX() + 4 * (kw + 4), area.getY(), kw, kh);
        delTone.setBounds(area.getX() + 5 * (kw + 4), area.getY(), kw, kh);
        duckKnob.setBounds(area.getX() + 6 * (kw + 4), area.getY(), kw, kh);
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
        setupSlot(apvts, "FX SLOT 1", voxcraft::params::ids::fx1Type, voxcraft::params::ids::fx1PostSpace,
                  lbl1, box1, post1, att1, postAtt1);
        setupSlot(apvts, "FX SLOT 2", voxcraft::params::ids::fx2Type, voxcraft::params::ids::fx2PostSpace,
                  lbl2, box2, post2, att2, postAtt2);
        addAndMakeVisible(fx1Amt);
        addAndMakeVisible(fx2Amt);
    }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour(palette::bgPanel);
        g.fillRoundedRectangle(b, 10.0f);
        g.setColour(palette::border);
        g.drawRoundedRectangle(b.reduced(0.5f), 10.0f, 1.0f);

        auto mid = b.reduced(16.0f);
        const float cx = mid.getCentreX();
        g.setColour(palette::border);
        g.drawVerticalLine(static_cast<int>(cx), mid.getY() + 6.0f, mid.getBottom() - 6.0f);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(20);
        auto left = area.removeFromLeft(area.getWidth() / 2 - 12);
        area.removeFromLeft(24);
        auto right = area;

        auto layoutSlot = [](juce::Rectangle<int> r, juce::Label& l, juce::ComboBox& c,
                             juce::TextButton& post, LabeledKnob& k)
        {
            l.setBounds(r.removeFromTop(18));
            auto topRow = r.removeFromTop(30);
            post.setBounds(topRow.removeFromRight(92));
            topRow.removeFromRight(8);
            c.setBounds(topRow);
            r.removeFromTop(14);
            k.setBounds(r.withSizeKeepingCentre(135, std::min(155, r.getHeight())));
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
        lbl.setFont(makeFont(11.0f, true));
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
        postBtn.setTooltip("OFF = Voice only | ON = Also processes Reverb & Delay tails");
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

// -------------------- MODULE CONTAINER WITH 6 TABS --------------------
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

        selectTab(2); // Open on Tone (Spectrum EQ) by default for immediate visual feedback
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

    void resized() override
    {
        auto area = getLocalBounds();
        auto tabStrip = area.removeFromTop(56);
        const int tw = (tabStrip.getWidth() - 25) / 6;
        for (int i = 0; i < 6; ++i)
            tabs[static_cast<size_t>(i)]->setBounds(tabStrip.getX() + i * (tw + 5), tabStrip.getY(), tw, 56);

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

        // Tune tab badge
        const bool voiced = chain.getTuneModule().isVoiced();
        const int spd = static_cast<int>(apvts.getRawParameterValue(voxcraft::params::ids::tuneRetuneSpeed)->load());
        tabs[0]->setMeterInfo(voiced ? ("Speed " + juce::String(spd) + "%") : ("Speed " + juce::String(spd) + "%"),
                              voiced ? std::min(1.0f, std::abs(chain.getTuneModule().getCorrectionCents()) / 50.0f) : 0.0f);

        // Cleanup badge
        const float dGr = chain.getCleanupModule().getDeesserGrDb();
        const float gGr = chain.getCleanupModule().getGateGrDb();
        tabs[1]->setMeterInfo(dGr > 0.3f ? ("De-Ess -" + juce::String(dGr, 1) + "dB") : "De-Ess + Gate",
                              std::clamp(std::max(dGr / 10.0f, gGr / 24.0f), 0.0f, 1.0f));

        // Tone badge
        const int eqIdx = static_cast<int>(apvts.getRawParameterValue(voxcraft::params::ids::eqCharacter)->load());
        const auto& eqNames = voxcraft::params::eqCharacterChoices();
        tabs[2]->setMeterInfo(eqNames[static_cast<size_t>(std::clamp(eqIdx, 0, 7))],
                              std::clamp(chain.getInputPeak() * 1.3f, 0.0f, 1.0f));
        toneDeck.setSampleRate(processor.getSampleRate());

        // Dynamics badge
        const float cGr = chain.getDynamicsModule().getCompGrDb();
        const int cIdx = static_cast<int>(apvts.getRawParameterValue(voxcraft::params::ids::compCharacter)->load());
        const auto& compNames = voxcraft::params::compCharacterChoices();
        tabs[3]->setMeterInfo(cGr > 0.2f ? ("-" + juce::String(cGr, 1) + "dB GR") : compNames[static_cast<size_t>(std::clamp(cIdx, 0, 5))],
                              std::clamp(cGr / 14.0f, 0.0f, 1.0f));

        // Space badge
        const int revMixPct = static_cast<int>(apvts.getRawParameterValue(voxcraft::params::ids::reverbMix)->load());
        const float duckDb = chain.getSpaceModule().getDuckGrDb();
        tabs[4]->setMeterInfo("Rev " + juce::String(revMixPct) + "%", std::clamp(duckDb / 14.0f, 0.0f, 1.0f));

        // FX badge
        const int fx1Idx = static_cast<int>(apvts.getRawParameterValue(voxcraft::params::ids::fx1Type)->load());
        const auto& fxNames = voxcraft::params::fxTypeChoices();
        tabs[5]->setMeterInfo(fx1Idx > 0 ? fxNames[static_cast<size_t>(std::clamp(fx1Idx, 0, 10))] : "Dual Slot",
                              fx1Idx > 0 ? 0.5f : 0.0f);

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
