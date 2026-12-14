#pragma once

#include "VoxCraftLookAndFeel.h"
#include "SpectrumEqComponent.h"
#include "PianoScaleComponent.h"
#include "VoiceAnalyzerView.h"
#include "BuddyPanelComponent.h"
#include "../Parameters.h"
#include "../PluginProcessor.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <memory>

namespace voxcraft::ui
{

// Bottom inside-monitor glowing module selector pill (with optional LED bypass dot for 6 DSP modules)
class MonitorTabPill : public juce::Component
{
public:
    MonitorTabPill(juce::AudioProcessorValueTreeState* apvts,
                   const char* onParamId,
                   const juce::String& nameText,
                   juce::Colour accent,
                   std::function<void()> onSelect)
        : title(nameText),
          accentCol(accent),
          hasPowerLed(apvts != nullptr && onParamId != nullptr),
          selectCb(std::move(onSelect))
    {
        if (hasPowerLed)
        {
            powerBtn.setClickingTogglesState(true);
            powerBtn.setButtonText("");
            addAndMakeVisible(powerBtn);
            powerAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(*apvts, onParamId, powerBtn);
        }
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void setSelected(bool sel)
    {
        if (selected != sel)
        {
            selected = sel;
            repaint();
        }
    }

    void setAccentColour(juce::Colour c) { accentCol = c; repaint(); }

    void mouseDown(const juce::MouseEvent&) override
    {
        if (selectCb)
            selectCb();
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto b = getLocalBounds().toFloat().reduced(1.5f, 2.0f);
        const bool isOn = (! hasPowerLed) || powerBtn.getToggleState();

        g.setColour(selected ? th.bgElevated.interpolatedWith(accentCol, 0.24f) : th.bgInput.withAlpha(0.85f));
        g.fillRoundedRectangle(b, b.getHeight() * 0.48f);

        g.setColour(selected ? accentCol : (isOn ? th.borderLight.withAlpha(0.8f) : th.border.withAlpha(0.55f)));
        g.drawRoundedRectangle(b, b.getHeight() * 0.48f, selected ? 1.5f : 1.0f);

        if (hasPowerLed)
        {
            auto pB = powerBtn.getBounds().toFloat();
            if (isOn)
            {
                g.setColour(accentCol.withAlpha(0.35f));
                g.fillEllipse(pB.getCentreX() - 6.0f, pB.getCentreY() - 6.0f, 12.0f, 12.0f);
            }
            g.setColour(isOn ? accentCol : th.textDim.withAlpha(0.45f));
            g.fillEllipse(pB.getCentreX() - 3.2f, pB.getCentreY() - 3.2f, 6.4f, 6.4f);

            g.setColour(isOn ? (selected ? juce::Colours::white : th.textMain) : th.textDim);
            g.setFont(makeFont(9.5f, true));
            g.drawText(title, static_cast<int>(b.getX()) + 16, static_cast<int>(b.getY()),
                       static_cast<int>(b.getWidth()) - 18, static_cast<int>(b.getHeight()),
                       juce::Justification::centredLeft, true);
        }
        else
        {
            g.setColour(selected ? juce::Colours::white : accentCol.brighter(0.15f));
            g.setFont(makeFont(9.5f, true));
            g.drawText(title, b, juce::Justification::centred, true);
        }
    }

    void resized() override
    {
        if (hasPowerLed)
        {
            powerBtn.setBounds(2, 2, 16, getHeight() - 4);
            powerBtn.setAlpha(0.0f);
        }
    }

private:
    juce::String title;
    juce::Colour accentCol;
    bool hasPowerLed = false;
    bool selected = false;
    std::function<void()> selectCb;
    juce::TextButton powerBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> powerAtt;
};

// -------------------- 1. PRO TUNE DECK (11 SCALES + PIANO + PITCH TRACE + 7 NATURAL KNOBS + BEND) --------------------
class TuneDeck : public juce::Component
{
public:
    TuneDeck(VoxCraftAudioProcessor& proc)
        : processor(proc),
          vocalChain(proc.getVocalChain()),
          pianoScale(proc.getAPVTS()),
          retuneKnob(proc.getAPVTS(),  voxcraft::params::ids::tuneRetuneSpeed, "RETUNE",    currentTheme().accentTune, "%"),
          humanKnob(proc.getAPVTS(),   voxcraft::params::ids::tuneHumanize,    "HUMANIZE",  currentTheme().accentTune, "%"),
          flexKnob(proc.getAPVTS(),    voxcraft::params::ids::tuneFlexTune,    "FLEX-TUNE", currentTheme().accentTune, "%"),
          vibKnob(proc.getAPVTS(),     voxcraft::params::ids::tuneVibrato,     "VIBRATO",   currentTheme().accentTune, "%"),
          mixKnob(proc.getAPVTS(),     voxcraft::params::ids::tuneAmount,      "TUNE MIX",  currentTheme().accentAI,   "%"),
          formantKnob(proc.getAPVTS(), voxcraft::params::ids::tuneFormant,     "FORMANT",   currentTheme().accentTone, " st", true),
          detuneKnob(proc.getAPVTS(),  voxcraft::params::ids::tuneDetune,      "DETUNE",    currentTheme().accentTune, " ct", true),
          bendFormantKnob(proc.getAPVTS(), voxcraft::params::ids::tuneBendFormant, "BEND FORM", currentTheme().accentSpace, " st", true),
          bendMixKnob(proc.getAPVTS(),     voxcraft::params::ids::tuneBendMix,     "BEND MIX",  currentTheme().accentSpace, "%")
    {
        auto& apvts = processor.getAPVTS();
        addCombo(apvts, voxcraft::params::ids::tuneMode,       modeBox,  modeAtt,  "MOTOR",   modeLbl);
        addCombo(apvts, voxcraft::params::ids::tuneKey,        keyBox,   keyAtt,   "TOM",     keyLbl);
        addCombo(apvts, voxcraft::params::ids::tuneScale,      scaleBox, scaleAtt, "ESCALA",  scaleLbl);
        addCombo(apvts, voxcraft::params::ids::tuneVoiceType,  voiceBox, voiceAtt, "VOZ",     voiceLbl);
        addCombo(apvts, voxcraft::params::ids::tuneBendOctave, bendBox,  bendAtt,  "OCTAVE BEND", bendLbl);

        autoKeyBtn.setButtonText("Auto-Tom");
        autoKeyBtn.setTooltip(voxcraft::u8("Aplicar automaticamente o tom e tipo de voz detetados na an\xc3\xa1lise"));
        autoKeyBtn.onClick = [this] { processor.applyDetectedKeyToTune(); };
        addAndMakeVisible(autoKeyBtn);

        addAndMakeVisible(pianoScale);
        addAndMakeVisible(retuneKnob);
        addAndMakeVisible(humanKnob);
        addAndMakeVisible(flexKnob);
        addAndMakeVisible(vibKnob);
        addAndMakeVisible(mixKnob);
        addAndMakeVisible(formantKnob);
        addAndMakeVisible(detuneKnob);
        addAndMakeVisible(bendFormantKnob);
        addAndMakeVisible(bendMixKnob);

        syncThemeColours();
    }

    void syncThemeColours()
    {
        const auto th = currentTheme();
        for (auto* l : { &modeLbl, &keyLbl, &scaleLbl, &voiceLbl, &bendLbl })
            l->setColour(juce::Label::textColourId, th.textMuted);

        autoKeyBtn.setColour(juce::TextButton::buttonColourId, th.accentAI.withAlpha(0.26f));
        autoKeyBtn.setColour(juce::TextButton::textColourOffId, th.accentAI.brighter(0.35f));

        for (auto* k : { &retuneKnob, &humanKnob, &flexKnob, &vibKnob, &detuneKnob })
        {
            k->setAccentColour(th.accentTune);
            k->syncLabelTheme();
        }
        mixKnob.setAccentColour(th.accentAI); mixKnob.syncLabelTheme();
        formantKnob.setAccentColour(th.accentTone); formantKnob.syncLabelTheme();
        bendFormantKnob.setAccentColour(th.accentSpace); bendFormantKnob.syncLabelTheme();
        bendMixKnob.setAccentColour(th.accentSpace); bendMixKnob.syncLabelTheme();
    }

    void updateLiveVisuals()
    {
        const auto& tune = vocalChain.getTuneModule();
        pianoScale.updateLiveNotes(tune.getDetectedMidi(), tune.getTargetMidi(), tune.isVoiced());
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto b = getLocalBounds().toFloat().reduced(8.0f, 4.0f);
        drawGlassCard(g, b, 10.0f, th.accentTune, false);

        if (! pitchGraphBounds.isEmpty())
        {
            auto monitor = pitchGraphBounds.toFloat();
            g.setColour(th.bgDeep);
            g.fillRoundedRectangle(monitor, 8.0f);
            g.setColour(th.borderLight.withAlpha(0.65f));
            g.drawRoundedRectangle(monitor.reduced(0.5f), 8.0f, 1.0f);

            const auto& tune = vocalChain.getTuneModule();
            const bool voiced   = tune.isVoiced();
            const float detMidi = tune.getDetectedMidi();
            const float tgtMidi = tune.getTargetMidi();
            const float cents   = tune.getCorrectionCents();

            auto hdrRow = monitor.reduced(8.0f, 4.0f).removeFromTop(16.0f);
            g.setFont(makeFont(10.2f, true));
            g.setColour(voiced ? th.accentTune : th.textDim);
            const juce::String noteTxt = voiced
                ? (midiToName(detMidi) + " -> " + midiToName(tgtMidi) + " (" + juce::String(cents >= 0 ? "+" : "") + juce::String(cents, 0) + "ct)")
                : voxcraft::u8("Afina\xc3\xa7\xc3\xa3o Natural Formant-Safe");
            g.drawText(noteTxt, hdrRow, juce::Justification::left, true);

            // Cents bar on top right
            auto bar = hdrRow.removeFromRight(96.0f).reduced(0.0f, 3.0f);
            g.setColour(th.bgCard);
            g.fillRoundedRectangle(bar, 3.0f);
            const float midX = bar.getCentreX();
            g.setColour(th.borderLight);
            g.drawVerticalLine(static_cast<int>(midX), bar.getY(), bar.getBottom());
            if (voiced)
            {
                const float normCents = std::clamp(cents / 100.0f, -1.0f, 1.0f);
                const float fillW = std::abs(normCents) * (bar.getWidth() * 0.48f);
                const float x0 = (normCents >= 0.0f) ? midX : (midX - fillW);
                g.setColour(th.accentTune);
                g.fillRoundedRectangle(x0, bar.getY() + 1.0f, std::max(3.0f, fillW), bar.getHeight() - 2.0f, 2.0f);
            }

            auto plot = monitor.reduced(8.0f, 5.0f).withTrimmedTop(18.0f);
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

            for (int semi = -6; semi <= 6; semi += 2)
            {
                const float normY = 0.5f - static_cast<float>(semi) / 14.0f;
                const float y = plot.getY() + normY * plot.getHeight();
                g.setColour(semi == 0 ? th.borderLight.withAlpha(0.45f) : th.border.withAlpha(0.28f));
                g.drawHorizontalLine(static_cast<int>(y), plot.getX(), plot.getRight());
            }

            auto midiToPlotY = [&](float m) -> float
            {
                const float norm = std::clamp(0.5f - (m - centerMidi) / 14.0f, 0.05f, 0.95f);
                return plot.getY() + norm * plot.getHeight();
            };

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

            g.setColour(th.amberWarn.withAlpha(0.68f));
            g.strokePath(rawPath, juce::PathStrokeType(1.4f));
            g.setColour(th.accentTune.withAlpha(0.30f));
            g.strokePath(tgtPath, juce::PathStrokeType(4.0f));
            g.setColour(th.accentTune);
            g.strokePath(tgtPath, juce::PathStrokeType(2.0f));
            g.restoreState();
        }

        if (! bendBoxBounds.isEmpty())
        {
            g.setColour(th.bgInput.withAlpha(0.75f));
            g.fillRoundedRectangle(bendBoxBounds.toFloat(), 8.0f);
            g.setColour(th.border);
            g.drawRoundedRectangle(bendBoxBounds.toFloat(), 8.0f, 1.0f);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(16, 10);

        // Row 1: Engine Mode | Key | Scale (11) | Voice Type | Auto-Tom
        auto topBar = area.removeFromTop(40);
        const int btnW = 78;
        autoKeyBtn.setBounds(topBar.removeFromRight(btnW).removeFromBottom(24));
        topBar.removeFromRight(6);

        const int cw = (topBar.getWidth() - 18) / 4;
        auto placeC = [](juce::Rectangle<int> r, juce::Label& l, juce::ComboBox& c)
        {
            l.setBounds(r.removeFromTop(14));
            c.setBounds(r.removeFromTop(24));
        };
        placeC(topBar.removeFromLeft(cw), modeLbl, modeBox); topBar.removeFromLeft(6);
        placeC(topBar.removeFromLeft(cw), keyLbl,  keyBox);  topBar.removeFromLeft(6);
        placeC(topBar.removeFromLeft(cw), scaleLbl,scaleBox);topBar.removeFromLeft(6);
        placeC(topBar, voiceLbl, voiceBox);
        area.removeFromTop(6);

        // Row 2: Left Interactive Piano Keyboard | Right Scrolling Pitch Graph
        const int row2H = std::clamp(static_cast<int>(area.getHeight() * 0.28f), 74, 96);
        auto midRow = area.removeFromTop(row2H);
        const int pianoW = static_cast<int>(midRow.getWidth() * 0.44f);
        pianoScale.setBounds(midRow.removeFromLeft(pianoW));
        midRow.removeFromLeft(8);
        pitchGraphBounds = midRow;
        area.removeFromTop(6);

        // Bottom strip: Compact Harmony / Octave Bend bar
        const int bendH = std::clamp(static_cast<int>(area.getHeight() * 0.36f), 64, 82);
        bendBoxBounds = area.removeFromBottom(bendH);
        area.removeFromBottom(6);

        auto bIn = bendBoxBounds.reduced(10, 4);
        auto bCombo = bIn.removeFromLeft(130);
        bendLbl.setBounds(bCombo.removeFromTop(14));
        bendBox.setBounds(bCombo.removeFromTop(24).withY(bIn.getCentreY() - 6));
        bIn.removeFromLeft(12);
        const int bKw = std::min(125, (bIn.getWidth() - 10) / 2);
        bendFormantKnob.setBounds(bIn.getX(), bIn.getY(), bKw, bIn.getHeight());
        bendMixKnob.setBounds(bIn.getX() + bKw + 10, bIn.getY(), bKw, bIn.getHeight());

        // Row 3: 7 Main Natural AutoTune Knobs
        const int kw = (area.getWidth() - 18) / 7;
        const int kh = area.getHeight();
        retuneKnob.setBounds(area.getX(), area.getY(), kw, kh);
        humanKnob.setBounds(area.getX() + (kw + 3), area.getY(), kw, kh);
        flexKnob.setBounds(area.getX() + 2 * (kw + 3), area.getY(), kw, kh);
        vibKnob.setBounds(area.getX() + 3 * (kw + 3), area.getY(), kw, kh);
        mixKnob.setBounds(area.getX() + 4 * (kw + 3), area.getY(), kw, kh);
        formantKnob.setBounds(area.getX() + 5 * (kw + 3), area.getY(), kw, kh);
        detuneKnob.setBounds(area.getX() + 6 * (kw + 3), area.getY(), kw, kh);
    }

private:
    void addCombo(juce::AudioProcessorValueTreeState& apvts, const char* pid,
                  juce::ComboBox& box, std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>& att,
                  const juce::String& title, juce::Label& lbl)
    {
        lbl.setText(title, juce::dontSendNotification);
        lbl.setFont(makeFont(9.2f, true));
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

    VoxCraftAudioProcessor& processor;
    const voxcraft::dsp::VocalChain& vocalChain;
    PianoScaleComponent pianoScale;

    juce::Label modeLbl, keyLbl, scaleLbl, voiceLbl, bendLbl;
    juce::ComboBox modeBox, keyBox, scaleBox, voiceBox, bendBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modeAtt, keyAtt, scaleAtt, voiceAtt, bendAtt;
    juce::TextButton autoKeyBtn;

    LabeledKnob retuneKnob, humanKnob, flexKnob, vibKnob, mixKnob, formantKnob, detuneKnob;
    LabeledKnob bendFormantKnob, bendMixKnob;

    juce::Rectangle<int> pitchGraphBounds;
    juce::Rectangle<int> bendBoxBounds;
};

// -------------------- 2. CLEANUP DECK --------------------
class CleanupDeck : public juce::Component
{
public:
    CleanupDeck(juce::AudioProcessorValueTreeState& apvts, const voxcraft::dsp::VocalChain& chain)
        : vocalChain(chain),
          deessAmt(apvts, voxcraft::params::ids::deesserAmount, "DE-ESSER",    currentTheme().accentClean, "%"),
          deessFocus(apvts, voxcraft::params::ids::deesserFocus, "FOCUS HZ",    currentTheme().accentClean, " Hz"),
          gateThresh(apvts, voxcraft::params::ids::gateThreshold, "GATE THRESH", currentTheme().accentTune,  " dB"),
          gateAmt(apvts, voxcraft::params::ids::gateAmount,    "GATE DEPTH",  currentTheme().accentTune,  "%"),
          gateRel(apvts, voxcraft::params::ids::gateRelease,   "RELEASE",     currentTheme().accentTune,  " ms")
    {
        addAndMakeVisible(deessAmt);
        addAndMakeVisible(deessFocus);
        addAndMakeVisible(gateThresh);
        addAndMakeVisible(gateAmt);
        addAndMakeVisible(gateRel);
    }

    void syncThemeColours()
    {
        const auto th = currentTheme();
        deessAmt.setAccentColour(th.accentClean); deessAmt.syncLabelTheme();
        deessFocus.setAccentColour(th.accentClean); deessFocus.syncLabelTheme();
        gateThresh.setAccentColour(th.accentTune); gateThresh.syncLabelTheme();
        gateAmt.setAccentColour(th.accentTune); gateAmt.syncLabelTheme();
        gateRel.setAccentColour(th.accentTune); gateRel.syncLabelTheme();
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto b = getLocalBounds().toFloat().reduced(8.0f, 4.0f);
        drawGlassCard(g, b, 10.0f, th.accentClean, false);

        auto area = getLocalBounds().reduced(16, 10);
        auto meterArea = area.removeFromBottom(58).toFloat();
        area.removeFromBottom(8);

        auto leftBox  = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.40f)).toFloat();
        area.removeFromLeft(10);
        auto rightBox = area.toFloat();

        auto paintSub = [&](juce::Rectangle<float> r, const char* hdr, juce::Colour c)
        {
            g.setColour(th.bgInput.withAlpha(0.75f));
            g.fillRoundedRectangle(r, 8.0f);
            g.setColour(th.border.withAlpha(0.85f));
            g.drawRoundedRectangle(r.reduced(0.5f), 8.0f, 1.0f);
            g.setColour(c.withAlpha(0.88f));
            g.setFont(makeFont(9.5f, true));
            g.drawText(hdr, static_cast<int>(r.getX()) + 10, static_cast<int>(r.getY()) + 6,
                       static_cast<int>(r.getWidth()) - 20, 14, juce::Justification::left);
        };
        paintSub(leftBox,  "SURGICAL DE-ESSER", th.accentClean);
        paintSub(rightBox, "BREATH & NOISE GATE", th.accentTune);

        g.setColour(th.bgDeep);
        g.fillRoundedRectangle(meterArea, 8.0f);
        g.setColour(th.border);
        g.drawRoundedRectangle(meterArea, 8.0f, 1.0f);

        const float dGr = vocalChain.getCleanupModule().getDeesserGrDb();
        const float gGr = vocalChain.getCleanupModule().getGateGrDb();

        auto topBar = meterArea.reduced(14, 8).removeFromTop(18);
        auto botBar = meterArea.reduced(14, 8).removeFromBottom(18);
        drawGrBar(g, topBar, "DE-ESS GR", dGr, 14.0f, th.accentClean);
        drawGrBar(g, botBar, "GATE GR",   gGr, 32.0f, th.accentTune);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(16, 10);
        area.removeFromBottom(66);

        auto leftBox = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.40f)).reduced(10, 10);
        area.removeFromLeft(10);
        auto rightBox = area.reduced(10, 10);

        leftBox.removeFromTop(16);
        const int kwL = (leftBox.getWidth() - 8) / 2;
        const int khL = std::min(150, leftBox.getHeight());
        deessAmt.setBounds(leftBox.getX(), leftBox.getCentreY() - khL / 2, kwL, khL);
        deessFocus.setBounds(leftBox.getX() + kwL + 8, leftBox.getCentreY() - khL / 2, kwL, khL);

        rightBox.removeFromTop(16);
        const int kwR = (rightBox.getWidth() - 16) / 3;
        const int khR = std::min(150, rightBox.getHeight());
        gateThresh.setBounds(rightBox.getX(), rightBox.getCentreY() - khR / 2, kwR, khR);
        gateAmt.setBounds(rightBox.getX() + kwR + 8, rightBox.getCentreY() - khR / 2, kwR, khR);
        gateRel.setBounds(rightBox.getX() + 2 * (kwR + 8), rightBox.getCentreY() - khR / 2, kwR, khR);
    }

private:
    static void drawGrBar(juce::Graphics& g, juce::Rectangle<float> r, const char* lbl,
                          float grDb, float maxDb, juce::Colour col)
    {
        const auto th = currentTheme();
        g.setFont(makeFont(10.0f, true));
        g.setColour(th.textMuted);
        g.drawText(lbl, r.removeFromLeft(84), juce::Justification::left);

        auto valBox = r.removeFromRight(62);
        g.setColour(col);
        g.drawText("-" + juce::String(grDb, 1) + " dB", valBox, juce::Justification::right);

        auto track = r.reduced(6, 4);
        g.setColour(th.bgCard);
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
          lowCut(apvts,   voxcraft::params::ids::eqLowCut,   "LOW CUT",  currentTheme().accentTone, " Hz"),
          highCut(apvts,  voxcraft::params::ids::eqHighCut,  "HIGH CUT", currentTheme().accentTone, " Hz"),
          lowGain(apvts,  voxcraft::params::ids::eqLowGain,  "LOW",      currentTheme().accentTone, " dB", true),
          midFreq(apvts,  voxcraft::params::ids::eqMidFreq,  "MID FREQ", currentTheme().accentTone, " Hz"),
          midGain(apvts,  voxcraft::params::ids::eqMidGain,  "MID GAIN", currentTheme().accentTone, " dB", true),
          midQ(apvts,     voxcraft::params::ids::eqMidQ,     "MID Q",    currentTheme().accentTone),
          highGain(apvts, voxcraft::params::ids::eqHighGain, "HIGH",     currentTheme().accentTone, " dB", true),
          airKnob(apvts,  voxcraft::params::ids::eqAir,      "DYN AIR",  currentTheme().accentAI,   "%")
    {
        addAndMakeVisible(spectrum);

        charLbl.setText("EQ CHARACTER", juce::dontSendNotification);
        charLbl.setFont(makeFont(9.2f, true));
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
        syncThemeColours();
    }

    void syncThemeColours()
    {
        const auto th = currentTheme();
        charLbl.setColour(juce::Label::textColourId, th.textMuted);
        for (auto* k : { &lowCut, &highCut, &lowGain, &midFreq, &midGain, &midQ, &highGain })
        {
            k->setAccentColour(th.accentTone);
            k->syncLabelTheme();
        }
        airKnob.setAccentColour(th.accentAI);
        airKnob.syncLabelTheme();
    }

    void setSampleRate(double sr) { spectrum.setSampleRate(sr); }

    void paint(juce::Graphics& g) override
    {
        drawGlassCard(g, getLocalBounds().toFloat().reduced(8.0f, 4.0f), 10.0f, currentTheme().accentTone, false);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(16, 10);
        auto specH = static_cast<int>(area.getHeight() * 0.48f);
        spectrum.setBounds(area.removeFromTop(specH));
        area.removeFromTop(6);

        auto charCol = area.removeFromLeft(106);
        charLbl.setBounds(charCol.removeFromTop(16));
        charBox.setBounds(charCol.removeFromTop(26));
        area.removeFromLeft(6);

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
          compKnob(apvts,    voxcraft::params::ids::compAmount,    "COMPRESSOR", currentTheme().accentDyn,  "%"),
          glueKnob(apvts,    voxcraft::params::ids::glueAmount,    "MAGIC GLUE", currentTheme().accentDyn,  "%"),
          tapeKnob(apvts,    voxcraft::params::ids::tapeAmount,    "ANALOG TAPE",currentTheme().accentTone, "%"),
          exciterKnob(apvts, voxcraft::params::ids::exciterAmount, "EXCITER OS", currentTheme().accentTone, "%")
    {
        charLbl.setText("COMP CHARACTER", juce::dontSendNotification);
        charLbl.setFont(makeFont(9.5f, true));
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
        syncThemeColours();
    }

    void syncThemeColours()
    {
        const auto th = currentTheme();
        charLbl.setColour(juce::Label::textColourId, th.textMuted);
        compKnob.setAccentColour(th.accentDyn); compKnob.syncLabelTheme();
        glueKnob.setAccentColour(th.accentDyn); glueKnob.syncLabelTheme();
        tapeKnob.setAccentColour(th.accentTone); tapeKnob.syncLabelTheme();
        exciterKnob.setAccentColour(th.accentTone); exciterKnob.syncLabelTheme();
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto b = getLocalBounds().toFloat().reduced(8.0f, 4.0f);
        drawGlassCard(g, b, 10.0f, th.accentDyn, false);

        auto area = getLocalBounds().reduced(16, 10);
        auto meterArea = area.removeFromBottom(58).toFloat();
        area.removeFromBottom(8);

        auto leftBox  = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.50f)).toFloat();
        area.removeFromLeft(10);
        auto rightBox = area.toFloat();

        auto paintSub = [&](juce::Rectangle<float> r, const char* hdr, juce::Colour c)
        {
            g.setColour(th.bgInput.withAlpha(0.75f));
            g.fillRoundedRectangle(r, 8.0f);
            g.setColour(th.border.withAlpha(0.85f));
            g.drawRoundedRectangle(r.reduced(0.5f), 8.0f, 1.0f);
            g.setColour(c.withAlpha(0.88f));
            g.setFont(makeFont(9.5f, true));
            g.drawText(hdr, static_cast<int>(r.getX()) + 10, static_cast<int>(r.getY()) + 6,
                       static_cast<int>(r.getWidth()) - 20, 14, juce::Justification::left);
        };
        paintSub(leftBox,  "COMPRESSOR + OPTO GLUE", th.accentDyn);
        paintSub(rightBox, "TAPE & HARMONICS (4X STUDIO / 2X LIVE)", th.accentTone);

        g.setColour(th.bgDeep);
        g.fillRoundedRectangle(meterArea, 8.0f);
        g.setColour(th.border);
        g.drawRoundedRectangle(meterArea, 8.0f, 1.0f);

        const float cGr = vocalChain.getDynamicsModule().getCompGrDb();
        const float gGr = vocalChain.getDynamicsModule().getGlueGrDb();

        auto topBar = meterArea.reduced(14, 8).removeFromTop(18);
        auto botBar = meterArea.reduced(14, 8).removeFromBottom(18);
        drawGrBar(g, topBar, "COMP GR", cGr, 18.0f, th.accentDyn);
        drawGrBar(g, botBar, "GLUE GR", gGr, 12.0f, th.accentTone);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(16, 10);
        area.removeFromBottom(66);

        auto leftBox = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.50f)).reduced(10, 8);
        area.removeFromLeft(10);
        auto rightBox = area.reduced(10, 8);

        leftBox.removeFromTop(18);
        auto top = leftBox.removeFromTop(42);
        charLbl.setBounds(top.removeFromTop(14));
        charBox.setBounds(top.removeFromTop(24).removeFromLeft(180));

        leftBox.removeFromTop(6);
        const int kwL = (leftBox.getWidth() - 10) / 2;
        const int khL = std::min(140, leftBox.getHeight());
        compKnob.setBounds(leftBox.getX(), leftBox.getY(), kwL, khL);
        glueKnob.setBounds(leftBox.getX() + kwL + 10, leftBox.getY(), kwL, khL);

        rightBox.removeFromTop(18);
        const int kwR = (rightBox.getWidth() - 10) / 2;
        const int khR = std::min(155, rightBox.getHeight());
        tapeKnob.setBounds(rightBox.getX(), rightBox.getCentreY() - khR / 2, kwR, khR);
        exciterKnob.setBounds(rightBox.getX() + kwR + 10, rightBox.getCentreY() - khR / 2, kwR, khR);
    }

private:
    static void drawGrBar(juce::Graphics& g, juce::Rectangle<float> r, const char* lbl,
                          float grDb, float maxDb, juce::Colour col)
    {
        const auto th = currentTheme();
        g.setFont(makeFont(10.0f, true));
        g.setColour(th.textMuted);
        g.drawText(lbl, r.removeFromLeft(84), juce::Justification::left);

        auto valBox = r.removeFromRight(62);
        g.setColour(col);
        g.drawText("-" + juce::String(grDb, 1) + " dB", valBox, juce::Justification::right);

        auto track = r.reduced(6, 4);
        g.setColour(th.bgCard);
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
          revMix(apvts,   voxcraft::params::ids::reverbMix,     "REV MIX",    currentTheme().accentSpace, "%"),
          revTime(apvts,  voxcraft::params::ids::reverbTime,    "REV TIME",   currentTheme().accentSpace, " s"),
          revTone(apvts,  voxcraft::params::ids::reverbTone,    "REV TONE",   currentTheme().accentSpace, "%", true),
          delMix(apvts,   voxcraft::params::ids::delayMix,      "DLY MIX",    currentTheme().accentTune,  "%"),
          delFb(apvts,    voxcraft::params::ids::delayFeedback, "FEEDBACK",   currentTheme().accentTune,  "%"),
          delTone(apvts,  voxcraft::params::ids::delayTone,     "DLY TONE",   currentTheme().accentTune,  "%", true),
          duckKnob(apvts, voxcraft::params::ids::spaceDuck,     "VOCAL DUCK", currentTheme().accentAI,    "%")
    {
        revLbl.setText("REVERB (ABBEY ROAD EQ)", juce::dontSendNotification);
        revLbl.setFont(makeFont(9.2f, true));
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
        syncThemeColours();
    }

    void syncThemeColours()
    {
        const auto th = currentTheme();
        revLbl.setColour(juce::Label::textColourId, th.accentSpace);
        delayToggle.setColour(juce::TextButton::buttonOnColourId, th.accentTune.withAlpha(0.32f));
        for (auto* k : { &revMix, &revTime, &revTone }) { k->setAccentColour(th.accentSpace); k->syncLabelTheme(); }
        for (auto* k : { &delMix, &delFb, &delTone }) { k->setAccentColour(th.accentTune); k->syncLabelTheme(); }
        duckKnob.setAccentColour(th.accentAI); duckKnob.syncLabelTheme();
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto b = getLocalBounds().toFloat().reduced(8.0f, 4.0f);
        drawGlassCard(g, b, 10.0f, th.accentSpace, false);

        auto area = getLocalBounds().reduced(16, 10);
        auto meterArea = area.removeFromBottom(34).toFloat();
        area.removeFromBottom(6);

        auto leftBox  = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.43f)).toFloat();
        area.removeFromLeft(8);
        auto rightBox = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.77f)).toFloat();

        auto paintSub = [&](juce::Rectangle<float> r)
        {
            g.setColour(th.bgInput.withAlpha(0.75f));
            g.fillRoundedRectangle(r, 8.0f);
            g.setColour(th.border.withAlpha(0.85f));
            g.drawRoundedRectangle(r.reduced(0.5f), 8.0f, 1.0f);
        };
        paintSub(leftBox);
        paintSub(rightBox);

        g.setColour(th.bgDeep);
        g.fillRoundedRectangle(meterArea, 7.0f);
        g.setColour(th.border);
        g.drawRoundedRectangle(meterArea, 7.0f, 1.0f);

        const float dGr = vocalChain.getSpaceModule().getDuckGrDb();
        auto r = meterArea.reduced(12, 7);
        g.setFont(makeFont(10.0f, true));
        g.setColour(th.textMuted);
        g.drawText("SPACE DUCKING", r.removeFromLeft(114), juce::Justification::left);
        g.setColour(th.accentSpace);
        g.drawText("-" + juce::String(dGr, 1) + " dB", r.removeFromRight(60), juce::Justification::right);

        auto track = r.reduced(6, 5);
        g.setColour(th.bgCard);
        g.fillRoundedRectangle(track, 3.0f);
        const float frac = std::clamp(dGr / 18.0f, 0.0f, 1.0f);
        if (frac > 0.005f)
        {
            g.setColour(th.accentSpace);
            g.fillRoundedRectangle(track.getX(), track.getY(), track.getWidth() * frac, track.getHeight(), 3.0f);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(16, 10);
        area.removeFromBottom(40);

        auto leftBox = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.43f)).reduced(8, 6);
        area.removeFromLeft(8);
        auto rightBox = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.77f)).reduced(8, 6);
        area.removeFromLeft(8);
        auto duckArea = area;

        revLbl.setBounds(leftBox.removeFromTop(14));
        revBox.setBounds(leftBox.removeFromTop(24));
        leftBox.removeFromTop(6);
        const int kwL = (leftBox.getWidth() - 8) / 3;
        const int khL = std::min(150, leftBox.getHeight());
        revMix.setBounds(leftBox.getX(), leftBox.getY(), kwL, khL);
        revTime.setBounds(leftBox.getX() + kwL + 4, leftBox.getY(), kwL, khL);
        revTone.setBounds(leftBox.getX() + 2 * (kwL + 4), leftBox.getY(), kwL, khL);

        auto delHdr = rightBox.removeFromTop(38);
        delHdr.removeFromTop(12);
        delayToggle.setBounds(delHdr.removeFromLeft(86).withHeight(24));
        delHdr.removeFromLeft(6);
        syncBox.setBounds(delHdr.removeFromLeft(105).withHeight(24));
        rightBox.removeFromTop(6);
        const int kwR = (rightBox.getWidth() - 8) / 3;
        const int khR = std::min(150, rightBox.getHeight());
        delMix.setBounds(rightBox.getX(), rightBox.getY(), kwR, khR);
        delFb.setBounds(rightBox.getX() + kwR + 4, rightBox.getY(), kwR, khR);
        delTone.setBounds(rightBox.getX() + 2 * (kwR + 4), rightBox.getY(), kwR, khR);

        duckKnob.setBounds(duckArea.withSizeKeepingCentre(duckArea.getWidth(), std::min(150, duckArea.getHeight())));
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
        : fx1Amt(apvts, voxcraft::params::ids::fx1Amount, "FX 1 AMOUNT", currentTheme().accentFx, "%"),
          fx2Amt(apvts, voxcraft::params::ids::fx2Amount, "FX 2 AMOUNT", currentTheme().accentFx, "%")
    {
        setupSlot(apvts, "FX RACK SLOT 1", voxcraft::params::ids::fx1Type, voxcraft::params::ids::fx1PostSpace,
                  lbl1, box1, post1, att1, postAtt1);
        setupSlot(apvts, "FX RACK SLOT 2", voxcraft::params::ids::fx2Type, voxcraft::params::ids::fx2PostSpace,
                  lbl2, box2, post2, att2, postAtt2);
        addAndMakeVisible(fx1Amt);
        addAndMakeVisible(fx2Amt);
        syncThemeColours();
    }

    void syncThemeColours()
    {
        const auto th = currentTheme();
        lbl1.setColour(juce::Label::textColourId, th.accentFx);
        lbl2.setColour(juce::Label::textColourId, th.accentFx);
        post1.setColour(juce::TextButton::buttonOnColourId, th.accentFx.withAlpha(0.32f));
        post2.setColour(juce::TextButton::buttonOnColourId, th.accentFx.withAlpha(0.32f));
        fx1Amt.setAccentColour(th.accentFx); fx1Amt.syncLabelTheme();
        fx2Amt.setAccentColour(th.accentFx); fx2Amt.syncLabelTheme();
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto b = getLocalBounds().toFloat().reduced(8.0f, 4.0f);
        drawGlassCard(g, b, 10.0f, th.accentFx, false);

        auto area = getLocalBounds().reduced(18, 12);
        auto left  = area.removeFromLeft(area.getWidth() / 2 - 8).toFloat();
        area.removeFromLeft(16);
        auto right = area.toFloat();

        for (const auto& box : { left, right })
        {
            g.setColour(th.bgInput.withAlpha(0.75f));
            g.fillRoundedRectangle(box, 9.0f);
            g.setColour(th.border.withAlpha(0.85f));
            g.drawRoundedRectangle(box.reduced(0.5f), 9.0f, 1.0f);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(18, 12);
        auto left = area.removeFromLeft(area.getWidth() / 2 - 8).reduced(12);
        area.removeFromLeft(16);
        auto right = area.reduced(12);

        auto layoutSlot = [](juce::Rectangle<int> r, juce::Label& l, juce::ComboBox& c,
                             juce::TextButton& post, LabeledKnob& k)
        {
            l.setBounds(r.removeFromTop(16));
            auto topRow = r.removeFromTop(28);
            post.setBounds(topRow.removeFromRight(84));
            topRow.removeFromRight(8);
            c.setBounds(topRow);
            r.removeFromTop(12);
            k.setBounds(r.withSizeKeepingCentre(140, std::min(155, r.getHeight())));
        };

        layoutSlot(left,  lbl1, box1, post1, fx1Amt);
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
        lbl.setFont(makeFont(10.0f, true));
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

// -------------------- UNIFIED CENTERED MONITOR STAGE (8 SCREENS + INSIDE HUD + PILL STRIP) --------------------
class MonitorStageComponent : public juce::Component,
                              private juce::Timer
{
public:
    MonitorStageComponent(VoxCraftAudioProcessor& proc,
                          std::function<void()> onUndoClicked,
                          std::function<void(const juce::String&)> onAiApplied)
        : processor(proc),
          homeAiView(proc,
                     std::move(onUndoClicked),
                     [this] { selectTab(7); },
                     std::move(onAiApplied)),
          tuneDeck(proc),
          cleanupDeck(proc.getAPVTS(), proc.getVocalChain()),
          toneDeck(proc.getAPVTS(), proc.getVocalChain(), proc.getSampleRate()),
          dynamicsDeck(proc.getAPVTS(), proc.getVocalChain()),
          spaceDeck(proc.getAPVTS(), proc.getVocalChain()),
          fxDeck(proc.getAPVTS()),
          voiceAnalyzerView(proc)
    {
        auto& apvts = processor.getAPVTS();
        const auto th = currentTheme();

        // Top inside-monitor HUD controls (< HOME | KEY < C > | SCALE < ... >)
        backHomeBtn.setButtonText("< HOME");
        backHomeBtn.onClick = [this] { selectTab(0); };
        addAndMakeVisible(backHomeBtn);

        keyPrevBtn.setButtonText("<");
        keyNextBtn.setButtonText(">");
        scalePrevBtn.setButtonText("<");
        scaleNextBtn.setButtonText(">");

        keyPrevBtn.onClick   = [this] { stepParamChoice(voxcraft::params::ids::tuneKey, -1, 12); };
        keyNextBtn.onClick   = [this] { stepParamChoice(voxcraft::params::ids::tuneKey, +1, 12); };
        scalePrevBtn.onClick = [this] { stepParamChoice(voxcraft::params::ids::tuneScale, -1, 11); };
        scaleNextBtn.onClick = [this] { stepParamChoice(voxcraft::params::ids::tuneScale, +1, 11); };

        for (auto* b : { &keyPrevBtn, &keyNextBtn, &scalePrevBtn, &scaleNextBtn })
            addAndMakeVisible(*b);

        tabs[0] = std::make_unique<MonitorTabPill>(nullptr, nullptr, "HOME / AI", th.accentAI, [this] { selectTab(0); });
        tabs[1] = std::make_unique<MonitorTabPill>(&apvts, voxcraft::params::ids::tuneOn,     "TUNE",     th.accentTune,  [this] { selectTab(1); });
        tabs[2] = std::make_unique<MonitorTabPill>(&apvts, voxcraft::params::ids::cleanupOn,  "CLEANUP",  th.accentClean, [this] { selectTab(2); });
        tabs[3] = std::make_unique<MonitorTabPill>(&apvts, voxcraft::params::ids::toneOn,     "TONE",     th.accentTone,  [this] { selectTab(3); });
        tabs[4] = std::make_unique<MonitorTabPill>(&apvts, voxcraft::params::ids::dynamicsOn, "DYNAMICS", th.accentDyn,   [this] { selectTab(4); });
        tabs[5] = std::make_unique<MonitorTabPill>(&apvts, voxcraft::params::ids::spaceOn,    "SPACE",    th.accentSpace, [this] { selectTab(5); });
        tabs[6] = std::make_unique<MonitorTabPill>(&apvts, voxcraft::params::ids::fxOn,       "FX",       th.accentFx,    [this] { selectTab(6); });
        tabs[7] = std::make_unique<MonitorTabPill>(nullptr, nullptr, "VOZ / GAIN", th.accentTune, [this] { selectTab(7); });

        for (auto& t : tabs)
            addAndMakeVisible(*t);

        addChildComponent(homeAiView);
        addChildComponent(tuneDeck);
        addChildComponent(cleanupDeck);
        addChildComponent(toneDeck);
        addChildComponent(dynamicsDeck);
        addChildComponent(spaceDeck);
        addChildComponent(fxDeck);
        addChildComponent(voiceAnalyzerView);

        selectTab(0); // Centered Hero AI Stage by default!
        startTimerHz(24);
    }

    ~MonitorStageComponent() override { stopTimer(); }

    void selectTab(int idx)
    {
        activeIndex = std::clamp(idx, 0, 7);
        for (int i = 0; i < 8; ++i)
            tabs[static_cast<size_t>(i)]->setSelected(i == activeIndex);

        homeAiView.setVisible(activeIndex == 0);
        tuneDeck.setVisible(activeIndex == 1);
        cleanupDeck.setVisible(activeIndex == 2);
        toneDeck.setVisible(activeIndex == 3);
        dynamicsDeck.setVisible(activeIndex == 4);
        spaceDeck.setVisible(activeIndex == 5);
        fxDeck.setVisible(activeIndex == 6);
        voiceAnalyzerView.setVisible(activeIndex == 7);
        backHomeBtn.setVisible(activeIndex != 0);
        repaint();
    }

    int getActiveTab() const noexcept { return activeIndex; }
    HomeAiStageView& getHomeAiView() noexcept { return homeAiView; }

    void triggerPresetSplash(const juce::String& name)
    {
        homeAiView.triggerPresetSplash(name);
        if (activeIndex != 0)
        {
            overlaySplashName = name.isNotEmpty() ? name : processor.getCurrentPresetName();
            overlaySplashTimer = 1.6f;
        }
    }

    void syncThemeColours()
    {
        const auto th = currentTheme();
        tabs[0]->setAccentColour(th.accentAI);
        tabs[1]->setAccentColour(th.accentTune);
        tabs[2]->setAccentColour(th.accentClean);
        tabs[3]->setAccentColour(th.accentTone);
        tabs[4]->setAccentColour(th.accentDyn);
        tabs[5]->setAccentColour(th.accentSpace);
        tabs[6]->setAccentColour(th.accentFx);
        tabs[7]->setAccentColour(th.accentTune);

        homeAiView.syncThemeColours();
        tuneDeck.syncThemeColours();
        cleanupDeck.syncThemeColours();
        toneDeck.syncThemeColours();
        dynamicsDeck.syncThemeColours();
        spaceDeck.syncThemeColours();
        fxDeck.syncThemeColours();
        repaint();
    }

    juce::Colour getActiveAccentColour() const noexcept
    {
        const auto th = currentTheme();
        switch (activeIndex)
        {
            case 1: return th.accentTune;
            case 2: return th.accentClean;
            case 3: return th.accentTone;
            case 4: return th.accentDyn;
            case 5: return th.accentSpace;
            case 6: return th.accentFx;
            case 7: return th.accentTune;
            default: return th.accentAI;
        }
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto b = getLocalBounds().toFloat();

        // Deep Curved OLED Screen Surface
        juce::ColourGradient scrGrad(th.bgPanel, b.getX(), b.getY(),
                                     th.bgDeep, b.getX(), b.getBottom(), false);
        g.setGradientFill(scrGrad);
        g.fillRoundedRectangle(b, 12.0f);

        // Subtle curved CRT/glass upper glint
        juce::ColourGradient sheen(juce::Colours::white.withAlpha(0.08f), b.getCentreX(), b.getY(),
                                   juce::Colours::transparentBlack, b.getCentreX(), b.getY() + 65.0f, false);
        g.setGradientFill(sheen);
        g.fillRoundedRectangle(b.reduced(2.0f), 11.0f);

        // Inside-monitor top HUD text: KEY < X > | SCALE < ... > | LUFS + ENGINE
        auto hud = b.reduced(10.0f, 5.0f).removeFromTop(22.0f);
        const auto& keys = voxcraft::params::keyChoices();
        const auto& scales = voxcraft::params::scaleChoices();
        const int keyIdx   = std::clamp(static_cast<int>(std::round(processor.getAPVTS().getRawParameterValue(voxcraft::params::ids::tuneKey)->load())), 0, 11);
        const int scaleIdx = std::clamp(static_cast<int>(std::round(processor.getAPVTS().getRawParameterValue(voxcraft::params::ids::tuneScale)->load())), 0, 10);
        const int modeIdx  = static_cast<int>(std::round(processor.getAPVTS().getRawParameterValue(voxcraft::params::ids::tuneMode)->load()));

        g.setFont(makeFont(10.5f, true));
        g.setColour(th.textMuted);
        g.drawText("KEY", keyLabelBounds, juce::Justification::centredRight);
        g.setColour(th.textMain);
        g.drawText(keys[static_cast<size_t>(keyIdx)], keyValBounds, juce::Justification::centred);

        g.setColour(th.textMuted);
        g.drawText("SCALE", scaleLabelBounds, juce::Justification::centredRight);
        g.setColour(th.textMain);
        g.drawText(juce::String(scales[static_cast<size_t>(scaleIdx)]).toUpperCase(), scaleValBounds, juce::Justification::centred, true);

        const float lufs = processor.getVocalChain().getShortTermLufs();
        const juce::String rightBadge = (modeIdx == 0 ? "LIVE ~22ms" : "STUDIO HQ")
            + juce::String(lufs > -55.0f ? ("  |  " + juce::String(lufs, 1) + " LUFS") : "");
        g.setColour(modeIdx == 0 ? th.amberWarn : th.accentAI);
        g.drawText(rightBadge, hud.removeFromRight(175.0f), juce::Justification::centredRight, true);

        g.setColour(th.borderLight.withAlpha(0.5f));
        g.drawHorizontalLine(static_cast<int>(b.getY()) + 30, b.getX() + 10.0f, b.getRight() - 10.0f);
    }

    void paintOverChildren(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        if (overlaySplashTimer > 0.0f)
        {
            const float alpha = std::min(1.0f, overlaySplashTimer * 1.4f);
            auto pill = getLocalBounds().toFloat().withSizeKeepingCentre(360.0f, 54.0f);
            g.setColour(th.bgDeep.withAlpha(0.92f * alpha));
            g.fillRoundedRectangle(pill, 12.0f);
            g.setColour(th.accentAI.withAlpha(0.9f * alpha));
            g.drawRoundedRectangle(pill, 12.0f, 1.5f);
            g.setColour(th.textMain.withAlpha(alpha));
            g.setFont(makeFont(13.5f, true, true));
            g.drawText(overlaySplashName.toUpperCase() + "  —  PRESET LOADED", pill, juce::Justification::centred, true);
        }
    }

    void resized() override
    {
        auto b = getLocalBounds();
        auto hud = b.reduced(10, 4).removeFromTop(24);
        backHomeBtn.setBounds(hud.removeFromLeft(66).reduced(0, 2));
        hud.removeFromLeft(8);

        keyLabelBounds = hud.removeFromLeft(30);
        keyPrevBtn.setBounds(hud.removeFromLeft(18).reduced(0, 2));
        keyValBounds = hud.removeFromLeft(28);
        keyNextBtn.setBounds(hud.removeFromLeft(18).reduced(0, 2));
        hud.removeFromLeft(14);

        scaleLabelBounds = hud.removeFromLeft(44);
        scalePrevBtn.setBounds(hud.removeFromLeft(18).reduced(0, 2));
        scaleValBounds = hud.removeFromLeft(98);
        scaleNextBtn.setBounds(hud.removeFromLeft(18).reduced(0, 2));

        auto body = b.withTrimmedTop(32);
        auto pillStrip = body.removeFromBottom(32).reduced(8, 2);
        const int gap = 4;
        const int pw = (pillStrip.getWidth() - gap * 7) / 8;
        for (int i = 0; i < 8; ++i)
            tabs[static_cast<size_t>(i)]->setBounds(pillStrip.getX() + i * (pw + gap), pillStrip.getY(), pw, pillStrip.getHeight());

        homeAiView.setBounds(body);
        tuneDeck.setBounds(body);
        cleanupDeck.setBounds(body);
        toneDeck.setBounds(body);
        dynamicsDeck.setBounds(body);
        spaceDeck.setBounds(body);
        fxDeck.setBounds(body);
        voiceAnalyzerView.setBounds(body);
    }

private:
    void stepParamChoice(const char* pid, int delta, int count)
    {
        if (auto* param = processor.getAPVTS().getParameter(pid))
        {
            const int cur = static_cast<int>(std::round(processor.getAPVTS().getRawParameterValue(pid)->load()));
            const int nxt = (cur + delta + count) % count;
            param->beginChangeGesture();
            param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(nxt)));
            param->endChangeGesture();
            repaint();
        }
    }

    void timerCallback() override
    {
        toneDeck.setSampleRate(processor.getSampleRate());
        if (overlaySplashTimer > 0.0f)
            overlaySplashTimer = std::max(0.0f, overlaySplashTimer - (1.0f / 24.0f));

        if (activeIndex == 1)      tuneDeck.updateLiveVisuals();
        else if (activeIndex == 2) cleanupDeck.repaint();
        else if (activeIndex == 4) dynamicsDeck.repaint();
        else if (activeIndex == 5) spaceDeck.repaint();

        repaint(getLocalBounds().removeFromTop(32));
        if (overlaySplashTimer > 0.0f)
            repaint();
    }

    VoxCraftAudioProcessor& processor;
    juce::TextButton backHomeBtn, keyPrevBtn, keyNextBtn, scalePrevBtn, scaleNextBtn;
    juce::Rectangle<int> keyLabelBounds, keyValBounds, scaleLabelBounds, scaleValBounds;

    std::array<std::unique_ptr<MonitorTabPill>, 8> tabs;
    HomeAiStageView   homeAiView;
    TuneDeck          tuneDeck;
    CleanupDeck       cleanupDeck;
    ToneDeck          toneDeck;
    DynamicsDeck      dynamicsDeck;
    SpaceDeck         spaceDeck;
    FxDeck            fxDeck;
    VoiceAnalyzerView voiceAnalyzerView;

    int activeIndex = 0;
    juce::String overlaySplashName;
    float overlaySplashTimer = 0.0f;
};

} // namespace voxcraft::ui
