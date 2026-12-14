#pragma once

#include "VoxCraftLookAndFeel.h"
#include "SpectrumEqComponent.h"
#include "PianoScaleComponent.h"
#include "VoiceAnalyzerView.h"
#include "BuddyPanelComponent.h"
#include "../Parameters.h"
#include "../PluginProcessor.h"
#include "../Settings/Localization.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <cmath>
#include <memory>

namespace voxcraft::ui
{

// Bottom inside-monitor glowing 3D tactile module selector pill (with LED bypass dot for 6 DSP modules)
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

    void setLabelText(const juce::String& t)
    {
        title = t;
        repaint();
    }

    void setAccentColour(juce::Colour c) { accentCol = c; repaint(); }

    void mouseEnter(const juce::MouseEvent&) override { hovered = true; repaint(); }
    void mouseExit(const juce::MouseEvent&) override  { hovered = false; repaint(); }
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
        const float r = b.getHeight() * 0.48f;

        // Cast shadow & 3D tactile dome body
        g.setColour(juce::Colours::black.withAlpha(selected ? 0.35f : 0.22f));
        g.fillRoundedRectangle(b.translated(0.0f, 1.5f), r);

        const auto topC = selected
            ? th.bgElevated.interpolatedWith(accentCol, 0.30f).brighter(0.12f)
            : (hovered ? th.bgCard.brighter(0.12f) : th.bgInput.brighter(0.06f));
        const auto botC = selected
            ? th.bgCard.interpolatedWith(accentCol, 0.14f).darker(0.18f)
            : th.bgDeep.brighter(0.02f);

        juce::ColourGradient grad(topC, b.getX(), b.getY(), botC, b.getX(), b.getBottom(), false);
        g.setGradientFill(grad);
        g.fillRoundedRectangle(b, r);

        g.setColour(selected ? accentCol : (isOn ? th.borderLight.withAlpha(hovered ? 0.95f : 0.78f) : th.border.withAlpha(0.55f)));
        g.drawRoundedRectangle(b, r, selected ? 1.55f : 1.0f);

        // Top gloss rim
        g.setColour(juce::Colours::white.withAlpha(selected ? 0.22f : 0.08f));
        g.drawHorizontalLine(static_cast<int>(b.getY()) + 1, b.getX() + 7.0f, b.getRight() - 7.0f);

        if (hasPowerLed)
        {
            auto pB = powerBtn.getBounds().toFloat();
            if (isOn)
            {
                g.setColour(accentCol.withAlpha(0.42f));
                g.fillEllipse(pB.getCentreX() - 6.0f, pB.getCentreY() - 6.0f, 12.0f, 12.0f);
            }
            g.setColour(isOn ? accentCol.brighter(0.15f) : th.textDim.withAlpha(0.45f));
            g.fillEllipse(pB.getCentreX() - 3.3f, pB.getCentreY() - 3.3f, 6.6f, 6.6f);

            g.setColour(isOn ? (selected ? juce::Colours::white : th.textMain) : th.textDim);
            g.setFont(makeFont(9.5f, true));
            g.drawText(title, static_cast<int>(b.getX()) + 16, static_cast<int>(b.getY()),
                       static_cast<int>(b.getWidth()) - 18, static_cast<int>(b.getHeight()),
                       juce::Justification::centredLeft, true);
        }
        else
        {
            g.setColour(selected ? juce::Colours::white : accentCol.brighter(0.18f));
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
    bool hovered = false;
    std::function<void()> selectCb;
    juce::TextButton powerBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> powerAtt;
};

// -------------------- 1. PRO TUNE DECK (CRT GIANT NOTE + NEEDLE + PIANO + PITCH TRACE + 7 KNOBS + BEND) --------------------
class TuneDeck : public juce::Component
{
public:
    explicit TuneDeck(VoxCraftAudioProcessor& proc)
        : processor(proc),
          vocalChain(proc.getVocalChain()),
          pianoScale(proc.getAPVTS()),
          retuneKnob(proc.getAPVTS(),      voxcraft::params::ids::tuneRetuneSpeed, "RETUNE",    currentTheme().accentTune, "%"),
          humanKnob(proc.getAPVTS(),       voxcraft::params::ids::tuneHumanize,    "HUMANIZE",  currentTheme().accentTune, "%"),
          flexKnob(proc.getAPVTS(),        voxcraft::params::ids::tuneFlexTune,    "FLEX-TUNE", currentTheme().accentTune, "%"),
          vibKnob(proc.getAPVTS(),         voxcraft::params::ids::tuneVibrato,     "VIBRATO",   currentTheme().accentTune, "%"),
          mixKnob(proc.getAPVTS(),         voxcraft::params::ids::tuneAmount,      "TUNE MIX",  currentTheme().accentAI,   "%"),
          formantKnob(proc.getAPVTS(),     voxcraft::params::ids::tuneFormant,     "FORMANT",   currentTheme().accentTone, " st", true),
          detuneKnob(proc.getAPVTS(),      voxcraft::params::ids::tuneDetune,      "DETUNE",    currentTheme().accentTune, " ct", true),
          bendFormantKnob(proc.getAPVTS(), voxcraft::params::ids::tuneBendFormant, "BEND FORM", currentTheme().accentSpace, " st", true),
          bendMixKnob(proc.getAPVTS(),     voxcraft::params::ids::tuneBendMix,     "BEND MIX",  currentTheme().accentSpace, "%")
    {
        auto& apvts = processor.getAPVTS();
        addCombo(apvts, voxcraft::params::ids::tuneMode,       modeBox,  modeAtt,  modeLbl);
        addCombo(apvts, voxcraft::params::ids::tuneKey,        keyBox,   keyAtt,   keyLbl);
        addCombo(apvts, voxcraft::params::ids::tuneScale,      scaleBox, scaleAtt, scaleLbl);
        addCombo(apvts, voxcraft::params::ids::tuneVoiceType,  voiceBox, voiceAtt, voiceLbl);
        addCombo(apvts, voxcraft::params::ids::tuneBendOctave, bendBox,  bendAtt,  bendLbl);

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

        refreshLocalizedStrings();
        syncThemeColours();
    }

    void refreshLocalizedStrings()
    {
        modeLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::tuneMotor), juce::dontSendNotification);
        keyLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::tuneKey), juce::dontSendNotification);
        scaleLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::tuneScale), juce::dontSendNotification);
        voiceLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::tuneVoice), juce::dontSendNotification);
        bendLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::tuneBendOct), juce::dontSendNotification);
        autoKeyBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::tuneAutoKey));
        autoKeyBtn.setTooltip(voxcraft::i18n::tr(voxcraft::i18n::StrId::dnaApplyKeyBtn));
        pianoScale.setTooltip(voxcraft::i18n::tr(voxcraft::i18n::StrId::tuneNotesOff));
        repaint();
    }

    void syncThemeColours()
    {
        const auto th = currentTheme();
        for (auto* l : { &modeLbl, &keyLbl, &scaleLbl, &voiceLbl, &bendLbl })
            l->setColour(juce::Label::textColourId, th.textMuted);

        autoKeyBtn.setColour(juce::TextButton::buttonColourId, th.accentAI.withAlpha(0.28f));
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
        const float targetC = tune.isVoiced() ? tune.getCorrectionCents() : 0.0f;
        smoothedCents += (targetC - smoothedCents) * 0.35f;
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto b = getLocalBounds().toFloat().reduced(8.0f, 4.0f);
        drawGlassCard(g, b, 12.0f, th.accentTune, false);

        if (! pitchGraphBounds.isEmpty())
        {
            auto monitor = pitchGraphBounds.toFloat();
            g.setColour(th.bgDeep);
            g.fillRoundedRectangle(monitor, 10.0f);
            g.setColour(th.borderLight.withAlpha(0.70f));
            g.drawRoundedRectangle(monitor.reduced(0.5f), 10.0f, 1.1f);

            const auto& tune = vocalChain.getTuneModule();
            const bool voiced   = tune.isVoiced();
            const float detMidi = tune.getDetectedMidi();
            const float tgtMidi = tune.getTargetMidi();

            // Left CRT Hero Readout (Giant Glowing Note + -50..+50 Cents Meter)
            auto leftHud = monitor.reduced(6.0f, 5.0f).removeFromLeft(110.0f);
            g.setColour(th.bgInput.withAlpha(0.85f));
            g.fillRoundedRectangle(leftHud, 8.0f);
            g.setColour(th.border.withAlpha(0.8f));
            g.drawRoundedRectangle(leftHud, 8.0f, 1.0f);

            const juce::String bigNote = voiced ? midiToName(tgtMidi) : "--";
            auto noteBox = leftHud.removeFromTop(leftHud.getHeight() * 0.56f);
            if (voiced)
            {
                g.setColour(th.accentTune.withAlpha(0.24f));
                g.setFont(makeFont(27.0f, true));
                g.drawText(bigNote, noteBox.translated(0.0f, 1.0f), juce::Justification::centred, false);
            }
            g.setColour(voiced ? th.accentTune.brighter(0.32f) : th.textDim);
            g.setFont(makeFont(25.0f, true));
            g.drawText(bigNote, noteBox, juce::Justification::centred, false);

            // Cents offset text + glowing needle lock bar (-50 .. 0 .. +50)
            const juce::String centTxt = voiced
                ? (midiToName(detMidi) + " (" + juce::String(smoothedCents >= 0 ? "+" : "") + juce::String(smoothedCents, 0) + "ct)")
                : voxcraft::u8("READY");
            g.setColour(voiced ? th.textMain : th.textDim);
            g.setFont(makeFont(8.8f, true));
            g.drawText(centTxt, leftHud.removeFromTop(12.0f), juce::Justification::centred, true);

            auto centsTrack = leftHud.reduced(8.0f, 3.0f).withHeight(7.0f);
            g.setColour(th.bgDeep);
            g.fillRoundedRectangle(centsTrack, 3.5f);
            const float midX = centsTrack.getCentreX();
            g.setColour(th.borderLight);
            g.drawVerticalLine(static_cast<int>(midX), centsTrack.getY() - 1.5f, centsTrack.getBottom() + 1.5f);

            if (voiced)
            {
                const float normC = std::clamp(smoothedCents / 50.0f, -1.0f, 1.0f);
                const float nx = midX + normC * (centsTrack.getWidth() * 0.45f);
                const bool inLock = std::abs(smoothedCents) < 8.0f;
                const auto needleCol = inLock ? th.accentAI : th.amberWarn;
                g.setColour(needleCol.withAlpha(0.45f));
                g.fillEllipse(nx - 5.5f, centsTrack.getCentreY() - 5.5f, 11.0f, 11.0f);
                g.setColour(needleCol);
                g.fillEllipse(nx - 3.2f, centsTrack.getCentreY() - 3.2f, 6.4f, 6.4f);
            }

            // Right Scrolling Pitch Trace CRT
            auto plot = monitor.reduced(6.0f, 5.0f);
            plot.removeFromLeft(116.0f);

            g.saveState();
            g.reduceClipRegion(plot.toNearestInt());

            // Subtle CRT scanlines
            g.setColour(juce::Colours::black.withAlpha(0.12f));
            for (int sy = static_cast<int>(plot.getY()) + 2; sy < static_cast<int>(plot.getBottom()); sy += 4)
                g.drawHorizontalLine(sy, plot.getX(), plot.getRight());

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
                g.setColour(semi == 0 ? th.borderLight.withAlpha(0.45f) : th.border.withAlpha(0.26f));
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
            g.setColour(th.accentTune.withAlpha(0.32f));
            g.strokePath(tgtPath, juce::PathStrokeType(4.5f));
            g.setColour(th.accentTune.brighter(0.2f));
            g.strokePath(tgtPath, juce::PathStrokeType(2.1f));

            // Top-right real latency pill
            const int modeIdx = static_cast<int>(std::round(processor.getAPVTS().getRawParameterValue(voxcraft::params::ids::tuneMode)->load()));
            const juce::String latTxt = (modeIdx == 0 ? "LIVE " : "STUDIO ")
                + juce::String(processor.getCurrentLatencyMs(), 1) + " ms";
            g.setColour(modeIdx == 0 ? th.amberWarn.withAlpha(0.88f) : th.accentAI.withAlpha(0.88f));
            g.setFont(makeFont(8.8f, true));
            g.drawText(latTxt, plot.toNearestInt().removeFromTop(14).reduced(4, 0), juce::Justification::topRight);

            g.restoreState();
        }

        if (! bendBoxBounds.isEmpty())
        {
            g.setColour(th.bgInput.withAlpha(0.78f));
            g.fillRoundedRectangle(bendBoxBounds.toFloat(), 10.0f);
            g.setColour(th.border);
            g.drawRoundedRectangle(bendBoxBounds.toFloat(), 10.0f, 1.0f);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(16, 10);

        auto topBar = area.removeFromTop(40);
        const int btnW = 82;
        autoKeyBtn.setBounds(topBar.removeFromRight(btnW).removeFromBottom(25));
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

        const int row2H = std::clamp(static_cast<int>(area.getHeight() * 0.28f), 74, 96);
        auto midRow = area.removeFromTop(row2H);
        const int pianoW = static_cast<int>(midRow.getWidth() * 0.42f);
        pianoScale.setBounds(midRow.removeFromLeft(pianoW));
        midRow.removeFromLeft(8);
        pitchGraphBounds = midRow;
        area.removeFromTop(6);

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
                  juce::Label& lbl)
    {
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

    juce::Rectangle<int> pitchGraphBounds, bendBoxBounds;
    float smoothedCents = 0.0f;
};

// -------------------- 2. CLEANUP DECK (LIVE SIBILANCE WAVEFORM + ESSES CAUGHT + GATE STRIP + FOCUS FADER) --------------------
class CleanupDeck : public juce::Component
{
public:
    CleanupDeck(juce::AudioProcessorValueTreeState& apvts, const voxcraft::dsp::VocalChain& chain)
        : vocalChain(chain),
          focusFader(apvts,  voxcraft::params::ids::deesserFocus,  "FOCUS",       currentTheme().accentFx,    " Hz"),
          deessAmt(apvts,    voxcraft::params::ids::deesserAmount, "DE-ESSER",    currentTheme().accentClean, "%"),
          gateThresh(apvts,  voxcraft::params::ids::gateThreshold, "GATE THRESH", currentTheme().accentTune,  " dB"),
          gateAmt(apvts,     voxcraft::params::ids::gateAmount,    "GATE DEPTH",  currentTheme().accentTune,  "%"),
          gateRel(apvts,     voxcraft::params::ids::gateRelease,   "RELEASE",     currentTheme().accentTune,  " ms")
    {
        addAndMakeVisible(focusFader);
        addAndMakeVisible(deessAmt);
        addAndMakeVisible(gateThresh);
        addAndMakeVisible(gateAmt);
        addAndMakeVisible(gateRel);
        refreshLocalizedStrings();
    }

    void refreshLocalizedStrings()
    {
        focusFader.setLabels(voxcraft::i18n::tr(voxcraft::i18n::StrId::cleanFocusHz));
        repaint();
    }

    void syncThemeColours()
    {
        const auto th = currentTheme();
        focusFader.setAccentColour(th.accentFx); focusFader.syncLabelTheme();
        deessAmt.setAccentColour(th.accentClean); deessAmt.syncLabelTheme();
        gateThresh.setAccentColour(th.accentTune); gateThresh.syncLabelTheme();
        gateAmt.setAccentColour(th.accentTune); gateAmt.syncLabelTheme();
        gateRel.setAccentColour(th.accentTune); gateRel.syncLabelTheme();
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (essesPillBounds.contains(e.position))
        {
            essesBaseline = vocalChain.getCleanupModule().getEssesCaught();
            repaint();
        }
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto b = getLocalBounds().toFloat().reduced(8.0f, 4.0f);
        drawGlassCard(g, b, 12.0f, th.accentClean, false);

        const auto& clean = vocalChain.getCleanupModule();

        // 1. Top CRT Live Scrolling Waveform + Pink Sibilance Spikes + ESSES CAUGHT Counter
        if (! waveCrtBounds.isEmpty())
        {
            auto crt = waveCrtBounds.toFloat();
            g.setColour(th.bgDeep);
            g.fillRoundedRectangle(crt, 10.0f);
            g.setColour(th.borderLight.withAlpha(0.70f));
            g.drawRoundedRectangle(crt.reduced(0.5f), 10.0f, 1.1f);

            std::array<voxcraft::dsp::CleanupWavePoint, voxcraft::dsp::CleanupModule::kWaveHistorySize> hist {};
            clean.readWaveHistory(hist.data(), static_cast<int>(hist.size()));

            auto plot = crt.reduced(10.0f, 8.0f);
            const float midY = plot.getCentreY();
            g.setColour(th.border.withAlpha(0.35f));
            g.drawHorizontalLine(static_cast<int>(midY), plot.getX(), plot.getRight());

            // Subtle scanlines
            g.setColour(juce::Colours::black.withAlpha(0.11f));
            for (int sy = static_cast<int>(plot.getY()) + 2; sy < static_cast<int>(plot.getBottom()); sy += 4)
                g.drawHorizontalLine(sy, plot.getX(), plot.getRight());

            const int n = static_cast<int>(hist.size());
            const float barW = std::max(1.5f, plot.getWidth() / static_cast<float>(n));
            for (int i = 0; i < n; ++i)
            {
                const auto& pt = hist[static_cast<size_t>(i)];
                const float x = plot.getX() + (static_cast<float>(i) / static_cast<float>(n - 1)) * plot.getWidth();
                const float bodyH = std::clamp(pt.body * 1.9f, 0.02f, 1.0f) * (plot.getHeight() * 0.44f);
                const float sibH  = std::clamp(pt.sibCut * 2.4f, 0.0f, 1.0f) * (plot.getHeight() * 0.46f);

                g.setColour((pt.gateOpen ? th.accentTune : th.textDim).withAlpha(pt.gateOpen ? 0.80f : 0.30f));
                g.fillRoundedRectangle(x, midY - bodyH, std::max(1.6f, barW - 0.8f), bodyH * 2.0f, 1.0f);

                if (sibH > 2.0f)
                {
                    g.setColour(th.accentFx.brighter(0.2f).withAlpha(0.92f));
                    g.fillRoundedRectangle(x, midY - sibH, std::max(1.8f, barW - 0.6f), sibH * 2.0f, 1.0f);
                }
            }

            // Clickable top-right Neon-Pink ESSES CAUGHT pill
            const uint32_t totalEsses = clean.getEssesCaught();
            const uint32_t caught = (totalEsses >= essesBaseline) ? (totalEsses - essesBaseline) : totalEsses;
            const juce::String eTxt = voxcraft::i18n::tr(voxcraft::i18n::StrId::cleanEssesCaught) + ": " + juce::String(caught);
            essesPillBounds = juce::Rectangle<float>(crt.getRight() - 172.0f, crt.getY() + 7.0f, 162.0f, 20.0f);
            g.setColour(th.bgPanel.withAlpha(0.92f));
            g.fillRoundedRectangle(essesPillBounds, 10.0f);
            g.setColour(th.accentFx.withAlpha(0.85f));
            g.drawRoundedRectangle(essesPillBounds, 10.0f, 1.15f);
            g.setColour(th.accentFx.brighter(0.35f));
            g.setFont(makeFont(9.3f, true));
            g.drawText(eTxt, essesPillBounds.toNearestInt(), juce::Justification::centred, true);

            // Segmented GATE [■■■■■■] OPEN / CLOSED bar on top-left of CRT
            const bool gOpen = clean.isGateOpen();
            auto gateStrip = juce::Rectangle<float>(crt.getX() + 10.0f, crt.getY() + 7.0f, 194.0f, 20.0f);
            g.setColour(th.bgPanel.withAlpha(0.88f));
            g.fillRoundedRectangle(gateStrip, 10.0f);
            g.setColour((gOpen ? th.accentClean : th.danger).withAlpha(0.75f));
            g.drawRoundedRectangle(gateStrip, 10.0f, 1.0f);

            g.setColour(th.textMuted);
            g.setFont(makeFont(8.8f, true));
            g.drawText(voxcraft::i18n::tr(voxcraft::i18n::StrId::cleanGateLabel),
                       static_cast<int>(gateStrip.getX()) + 8, static_cast<int>(gateStrip.getY()), 42, 20, juce::Justification::centredLeft);

            const float ledX0 = gateStrip.getX() + 50.0f;
            for (int seg = 0; seg < 6; ++seg)
            {
                const bool lit = gOpen || (seg == 0 && clean.getGateGrDb() < 12.0f);
                g.setColour(lit ? th.accentClean : th.textDim.withAlpha(0.3f));
                g.fillRoundedRectangle(ledX0 + static_cast<float>(seg) * 11.0f, gateStrip.getY() + 6.0f, 8.0f, 8.0f, 2.0f);
            }

            g.setColour(gOpen ? th.accentClean.brighter(0.25f) : th.danger.brighter(0.25f));
            g.setFont(makeFont(8.8f, true));
            g.drawText(voxcraft::i18n::tr(gOpen ? voxcraft::i18n::StrId::cleanGateOpen : voxcraft::i18n::StrId::cleanGateClosed),
                       static_cast<int>(ledX0 + 68.0f), static_cast<int>(gateStrip.getY()), 64, 20, juce::Justification::centredRight, true);
        }

        // Bottom GR status bar
        if (! meterAreaBounds.isEmpty())
        {
            auto meterArea = meterAreaBounds.toFloat();
            g.setColour(th.bgDeep);
            g.fillRoundedRectangle(meterArea, 9.0f);
            g.setColour(th.border);
            g.drawRoundedRectangle(meterArea, 9.0f, 1.0f);

            const float dGr = clean.getDeesserGrDb();
            const float gGr = clean.getGateGrDb();

            auto topBar = meterArea.reduced(12, 6).removeFromTop(16);
            auto botBar = meterArea.reduced(12, 6).removeFromBottom(16);
            drawGrBar(g, topBar, "DE-ESS GR", dGr, 14.0f, th.accentFx);
            drawGrBar(g, botBar, "GATE GR",   gGr, 32.0f, th.accentTune);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(16, 10);
        const int crtH = std::clamp(static_cast<int>(area.getHeight() * 0.40f), 96, 134);
        waveCrtBounds = area.removeFromTop(crtH);
        area.removeFromTop(6);

        meterAreaBounds = area.removeFromBottom(48);
        area.removeFromBottom(6);

        // Middle Focus Tactile Fader strip + 4 rotary knobs side-by-side
        auto faderRow = area.removeFromTop(34);
        focusFader.setBounds(faderRow);
        area.removeFromTop(4);

        const int kw = (area.getWidth() - 24) / 4;
        const int kh = area.getHeight();
        deessAmt.setBounds(area.getX(), area.getY(), kw, kh);
        gateThresh.setBounds(area.getX() + (kw + 8), area.getY(), kw, kh);
        gateAmt.setBounds(area.getX() + 2 * (kw + 8), area.getY(), kw, kh);
        gateRel.setBounds(area.getX() + 3 * (kw + 8), area.getY(), kw, kh);
    }

private:
    static void drawGrBar(juce::Graphics& g, juce::Rectangle<float> r, const char* lbl,
                          float grDb, float maxDb, juce::Colour col)
    {
        const auto th = currentTheme();
        g.setFont(makeFont(9.5f, true));
        g.setColour(th.textMuted);
        g.drawText(lbl, r.removeFromLeft(80), juce::Justification::left);

        auto valBox = r.removeFromRight(60);
        g.setColour(col);
        g.drawText("-" + juce::String(grDb, 1) + " dB", valBox, juce::Justification::right);

        auto track = r.reduced(6, 4);
        g.setColour(th.bgCard);
        g.fillRoundedRectangle(track, 3.5f);
        const float frac = std::clamp(grDb / maxDb, 0.0f, 1.0f);
        if (frac > 0.005f)
        {
            g.setColour(col.withAlpha(0.32f));
            g.fillRoundedRectangle(track.getX(), track.getY() - 1.0f, track.getWidth() * frac, track.getHeight() + 2.0f, 3.5f);
            g.setColour(col);
            g.fillRoundedRectangle(track.getX(), track.getY(), track.getWidth() * frac, track.getHeight(), 3.5f);
        }
    }

    const voxcraft::dsp::VocalChain& vocalChain;
    TactileFader focusFader;
    LabeledKnob deessAmt, gateThresh, gateAmt, gateRel;
    juce::Rectangle<int> waveCrtBounds, meterAreaBounds;
    juce::Rectangle<float> essesPillBounds;
    uint32_t essesBaseline = 0;
};

// -------------------- 3. TONE DECK (CRT SPECTRUM + LOW/HIGH CUT FADERS + MODE + 6 KNOBS) --------------------
class ToneDeck : public juce::Component
{
public:
    ToneDeck(juce::AudioProcessorValueTreeState& apvts, const voxcraft::dsp::VocalChain& chain, double sr)
        : spectrum(apvts, chain, sr),
          lowCutFader(apvts,  voxcraft::params::ids::eqLowCut,  "LOW CUT",  currentTheme().accentTone, " Hz"),
          highCutFader(apvts, voxcraft::params::ids::eqHighCut, "HIGH CUT", currentTheme().accentTone, " Hz"),
          lowGain(apvts,      voxcraft::params::ids::eqLowGain,  "LOW",      currentTheme().accentTone, " dB", true),
          midFreq(apvts,      voxcraft::params::ids::eqMidFreq,  "MID FREQ", currentTheme().accentTone, " Hz"),
          midGain(apvts,      voxcraft::params::ids::eqMidGain,  "MID GAIN", currentTheme().accentTone, " dB", true),
          midQ(apvts,         voxcraft::params::ids::eqMidQ,     "MID Q",    currentTheme().accentTone),
          highGain(apvts,     voxcraft::params::ids::eqHighGain, "HIGH",     currentTheme().accentTone, " dB", true),
          airKnob(apvts,      voxcraft::params::ids::eqAir,      "DYN AIR",  currentTheme().accentAI,   "%")
    {
        addAndMakeVisible(spectrum);

        charLbl.setFont(makeFont(9.0f, true));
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

        addAndMakeVisible(lowCutFader);
        addAndMakeVisible(highCutFader);
        addAndMakeVisible(lowGain);
        addAndMakeVisible(midFreq);
        addAndMakeVisible(midGain);
        addAndMakeVisible(midQ);
        addAndMakeVisible(highGain);
        addAndMakeVisible(airKnob);
        refreshLocalizedStrings();
        syncThemeColours();
    }

    void refreshLocalizedStrings()
    {
        lowCutFader.setLabels(voxcraft::i18n::tr(voxcraft::i18n::StrId::toneLowCut));
        highCutFader.setLabels(voxcraft::i18n::tr(voxcraft::i18n::StrId::toneHighCut));
        charLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::toneModeLbl), juce::dontSendNotification);
    }

    void syncThemeColours()
    {
        const auto th = currentTheme();
        charLbl.setColour(juce::Label::textColourId, th.textMuted);
        lowCutFader.setAccentColour(th.accentTone);  lowCutFader.syncLabelTheme();
        highCutFader.setAccentColour(th.accentTone); highCutFader.syncLabelTheme();
        for (auto* k : { &lowGain, &midFreq, &midGain, &midQ, &highGain })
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
        drawGlassCard(g, getLocalBounds().toFloat().reduced(8.0f, 4.0f), 12.0f, currentTheme().accentTone, false);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(16, 10);
        auto specH = static_cast<int>(area.getHeight() * 0.48f);
        spectrum.setBounds(area.removeFromTop(specH));
        area.removeFromTop(6);

        // Middle tactile filter fader bar + EQ Mode selector
        auto midFaderRow = area.removeFromTop(38);
        auto charCol = midFaderRow.removeFromRight(120);
        charLbl.setBounds(charCol.removeFromTop(14));
        charBox.setBounds(charCol.removeFromTop(24));
        midFaderRow.removeFromRight(10);

        const int fw = (midFaderRow.getWidth() - 12) / 2;
        lowCutFader.setBounds(midFaderRow.removeFromLeft(fw));
        midFaderRow.removeFromLeft(12);
        highCutFader.setBounds(midFaderRow);
        area.removeFromTop(6);

        const int kw = (area.getWidth() - 25) / 6;
        const int kh = area.getHeight();
        lowGain.setBounds(area.getX(), area.getY(), kw, kh);
        midFreq.setBounds(area.getX() + (kw + 5), area.getY(), kw, kh);
        midGain.setBounds(area.getX() + 2 * (kw + 5), area.getY(), kw, kh);
        midQ.setBounds(area.getX() + 3 * (kw + 5), area.getY(), kw, kh);
        highGain.setBounds(area.getX() + 4 * (kw + 5), area.getY(), kw, kh);
        airKnob.setBounds(area.getX() + 5 * (kw + 5), area.getY(), kw, kh);
    }

private:
    SpectrumEqComponent spectrum;
    TactileFader lowCutFader, highCutFader;
    juce::Label charLbl;
    juce::ComboBox charBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> charAtt;
    LabeledKnob lowGain, midFreq, midGain, midQ, highGain, airKnob;
};

// -------------------- 4. DYNAMICS DECK (CRT ANALOG VU NEEDLE METER + COMP/GLUE/TAPE/EXCITER) --------------------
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
        charLbl.setFont(makeFont(9.2f, true));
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
        refreshLocalizedStrings();
        syncThemeColours();
    }

    void refreshLocalizedStrings()
    {
        charLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::dynCompModeLbl), juce::dontSendNotification);
        repaint();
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

    void updateLiveVisuals()
    {
        const float targetGr = std::clamp(
            vocalChain.getDynamicsModule().getCompGrDb() + vocalChain.getDynamicsModule().getGlueGrDb() * 0.65f,
            0.0f, 20.0f);
        const float coeff = (targetGr > needleGr) ? 0.45f : 0.14f; // fast VU attack, warm smooth needle release
        needleGr += (targetGr - needleGr) * coeff;
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto b = getLocalBounds().toFloat().reduced(8.0f, 4.0f);
        drawGlassCard(g, b, 12.0f, th.accentDyn, false);

        // 1. Top Curved Analog-CRT VU Gain Reduction Needle Arc Meter
        if (! vuMeterBounds.isEmpty())
        {
            auto crt = vuMeterBounds.toFloat();
            g.setColour(th.bgDeep);
            g.fillRoundedRectangle(crt, 10.0f);
            g.setColour(th.borderLight.withAlpha(0.75f));
            g.drawRoundedRectangle(crt.reduced(0.5f), 10.0f, 1.15f);

            const float pivotX = crt.getCentreX();
            const float pivotY = crt.getBottom() + crt.getHeight() * 0.24f;
            const float arcR   = crt.getHeight() * 1.02f;
            constexpr float minDeg = -46.0f * (3.14159265f / 180.0f); // -20 dB left
            constexpr float maxDeg = +46.0f * (3.14159265f / 180.0f); //   0 dB right

            // Scale background arc
            juce::Path scaleArc;
            scaleArc.addCentredArc(pivotX, pivotY, arcR, arcR, 0.0f, minDeg, maxDeg, true);
            g.setColour(th.borderLight.withAlpha(0.42f));
            g.strokePath(scaleArc, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            // Hot amber-coral GR zone on left half (-20..-6 dB)
            juce::Path hotArc;
            hotArc.addCentredArc(pivotX, pivotY, arcR, arcR, 0.0f, minDeg, minDeg + (maxDeg - minDeg) * 0.45f, true);
            g.setColour(th.accentDyn.withAlpha(0.62f));
            g.strokePath(hotArc, juce::PathStrokeType(4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            // Calibrated dB tick marks (-20, -10, -5, -2, 0)
            struct VuTick { float db; const char* lbl; };
            static constexpr std::array<VuTick, 5> ticks {{ { 20.0f, "-20" }, { 12.0f, "-12" }, { 6.0f, "-6" }, { 2.0f, "-2" }, { 0.0f, "0 dB" } }};
            g.setFont(makeFont(8.5f, true));
            for (const auto& t : ticks)
            {
                const float norm = 1.0f - (t.db / 20.0f); // 0 dB on right, -20 dB on left
                const float a = minDeg + norm * (maxDeg - minDeg);
                const float sA = std::sin(a), cA = -std::cos(a);
                g.setColour(t.db >= 10.0f ? th.accentDyn : th.textMuted);
                g.drawLine(pivotX + sA * (arcR - 5.0f), pivotY + cA * (arcR - 5.0f),
                           pivotX + sA * (arcR + 4.0f), pivotY + cA * (arcR + 4.0f), 1.4f);
                g.drawText(t.lbl,
                           static_cast<int>(pivotX + sA * (arcR - 18.0f) - 16),
                           static_cast<int>(pivotY + cA * (arcR - 18.0f) - 6),
                           32, 12, juce::Justification::centred);
            }

            // Smooth glowing orange needle
            const float nNorm = 1.0f - std::clamp(needleGr / 20.0f, 0.0f, 1.0f);
            const float nAng  = minDeg + nNorm * (maxDeg - minDeg);
            const float nTipX = pivotX + std::sin(nAng) * (arcR + 1.0f);
            const float nTipY = pivotY - std::cos(nAng) * (arcR + 1.0f);
            const float nBaseX = pivotX + std::sin(nAng) * (arcR * 0.25f);
            const float nBaseY = pivotY - std::cos(nAng) * (arcR * 0.25f);

            g.setColour(th.accentDyn.withAlpha(0.35f));
            g.drawLine(nBaseX, nBaseY, nTipX, nTipY, 5.2f);
            g.setColour(th.accentTone.brighter(0.25f));
            g.drawLine(nBaseX, nBaseY, nTipX, nTipY, 2.2f);

            // Top-left title & bottom digital GR pill
            g.setColour(th.textMuted);
            g.setFont(makeFont(9.2f, true));
            g.drawText(voxcraft::i18n::tr(voxcraft::i18n::StrId::dynGrLabel),
                       static_cast<int>(crt.getX()) + 12, static_cast<int>(crt.getY()) + 6,
                       150, 14, juce::Justification::left);

            auto grPill = juce::Rectangle<float>(crt.getRight() - 88.0f, crt.getY() + 6.0f, 76.0f, 19.0f);
            g.setColour(th.bgInput);
            g.fillRoundedRectangle(grPill, 8.0f);
            g.setColour(th.accentDyn.withAlpha(0.8f));
            g.drawRoundedRectangle(grPill, 8.0f, 1.0f);
            g.setColour(th.accentDyn.brighter(0.3f));
            g.setFont(makeFont(10.0f, true));
            g.drawText("-" + juce::String(needleGr, 1) + " dB", grPill.toNearestInt(), juce::Justification::centred);
        }

        auto leftBox = leftCardBounds.toFloat();
        auto rightBox = rightCardBounds.toFloat();
        for (const auto& box : { leftBox, rightBox })
        {
            g.setColour(th.bgInput.withAlpha(0.76f));
            g.fillRoundedRectangle(box, 10.0f);
            g.setColour(th.border.withAlpha(0.85f));
            g.drawRoundedRectangle(box.reduced(0.5f), 10.0f, 1.0f);
        }

        // Bottom dual split GR meters
        if (! meterAreaBounds.isEmpty())
        {
            auto meterArea = meterAreaBounds.toFloat();
            g.setColour(th.bgDeep);
            g.fillRoundedRectangle(meterArea, 9.0f);
            g.setColour(th.border);
            g.drawRoundedRectangle(meterArea, 9.0f, 1.0f);

            const float cGr = vocalChain.getDynamicsModule().getCompGrDb();
            const float gGr = vocalChain.getDynamicsModule().getGlueGrDb();

            auto topBar = meterArea.reduced(12, 5).removeFromTop(15);
            auto botBar = meterArea.reduced(12, 5).removeFromBottom(15);
            drawGrBar(g, topBar, "COMP GR", cGr, 18.0f, th.accentDyn);
            drawGrBar(g, botBar, "GLUE GR", gGr, 12.0f, th.accentTone);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(16, 10);
        const int vuH = std::clamp(static_cast<int>(area.getHeight() * 0.34f), 82, 114);
        vuMeterBounds = area.removeFromTop(vuH);
        area.removeFromTop(6);

        meterAreaBounds = area.removeFromBottom(44);
        area.removeFromBottom(6);

        leftCardBounds  = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.56f));
        area.removeFromLeft(8);
        rightCardBounds = area;

        auto lIn = leftCardBounds.reduced(10, 6);
        auto topRow = lIn.removeFromTop(38);
        charLbl.setBounds(topRow.removeFromTop(13));
        charBox.setBounds(topRow.removeFromTop(23).removeFromLeft(185));
        lIn.removeFromTop(2);
        const int kwL = (lIn.getWidth() - 8) / 2;
        compKnob.setBounds(lIn.getX(), lIn.getY(), kwL, lIn.getHeight());
        glueKnob.setBounds(lIn.getX() + kwL + 8, lIn.getY(), kwL, lIn.getHeight());

        auto rIn = rightCardBounds.reduced(10, 6);
        const int kwR = (rIn.getWidth() - 8) / 2;
        tapeKnob.setBounds(rIn.getX(), rIn.getY(), kwR, rIn.getHeight());
        exciterKnob.setBounds(rIn.getX() + kwR + 8, rIn.getY(), kwR, rIn.getHeight());
    }

private:
    static void drawGrBar(juce::Graphics& g, juce::Rectangle<float> r, const char* lbl,
                          float grDb, float maxDb, juce::Colour col)
    {
        const auto th = currentTheme();
        g.setFont(makeFont(9.5f, true));
        g.setColour(th.textMuted);
        g.drawText(lbl, r.removeFromLeft(80), juce::Justification::left);

        auto valBox = r.removeFromRight(60);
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
    juce::Rectangle<int> vuMeterBounds, leftCardBounds, rightCardBounds, meterAreaBounds;
    float needleGr = 0.0f;
};

// -------------------- 5. SPACE DECK (TWIN CYAN/PINK LED METERS + DELAY MS + DUCK BAR + DARK/BRIGHT FADER) --------------------
class SpaceDeck : public juce::Component
{
public:
    explicit SpaceDeck(VoxCraftAudioProcessor& proc)
        : processor(proc),
          vocalChain(proc.getVocalChain()),
          revToneFader(proc.getAPVTS(), voxcraft::params::ids::reverbTone, "", currentTheme().accentSpace, "%", "DARK", "BRIGHT"),
          revMix(proc.getAPVTS(),   voxcraft::params::ids::reverbMix,     "REV MIX",    currentTheme().accentSpace, "%"),
          revTime(proc.getAPVTS(),  voxcraft::params::ids::reverbTime,    "REV TIME",   currentTheme().accentSpace, " s"),
          delMix(proc.getAPVTS(),   voxcraft::params::ids::delayMix,      "DLY MIX",    currentTheme().accentFx,    "%"),
          delFb(proc.getAPVTS(),    voxcraft::params::ids::delayFeedback, "FEEDBACK",   currentTheme().accentFx,    "%"),
          delTone(proc.getAPVTS(),  voxcraft::params::ids::delayTone,     "DLY TONE",   currentTheme().accentFx,    "%", true),
          duckKnob(proc.getAPVTS(), voxcraft::params::ids::spaceDuck,     "VOCAL DUCK", currentTheme().accentAI,    "%")
    {
        auto& apvts = processor.getAPVTS();
        revLbl.setFont(makeFont(9.0f, true));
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

        addAndMakeVisible(revToneFader);
        addAndMakeVisible(revMix);
        addAndMakeVisible(revTime);
        addAndMakeVisible(delMix);
        addAndMakeVisible(delFb);
        addAndMakeVisible(delTone);
        addAndMakeVisible(duckKnob);

        refreshLocalizedStrings();
        syncThemeColours();
    }

    void refreshLocalizedStrings()
    {
        revLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::spaceModeLbl), juce::dontSendNotification);
        revToneFader.setLabels("", voxcraft::i18n::tr(voxcraft::i18n::StrId::spaceToneDark),
                                   voxcraft::i18n::tr(voxcraft::i18n::StrId::spaceToneBright));
        repaint();
    }

    void syncThemeColours()
    {
        const auto th = currentTheme();
        revLbl.setColour(juce::Label::textColourId, th.accentSpace);
        delayToggle.setColour(juce::TextButton::buttonOnColourId, th.accentFx.withAlpha(0.34f));
        revToneFader.setAccentColour(th.accentSpace); revToneFader.syncLabelTheme();
        for (auto* k : { &revMix, &revTime }) { k->setAccentColour(th.accentSpace); k->syncLabelTheme(); }
        for (auto* k : { &delMix, &delFb, &delTone }) { k->setAccentColour(th.accentFx); k->syncLabelTheme(); }
        duckKnob.setAccentColour(th.accentAI); duckKnob.syncLabelTheme();
    }

    void updateLiveVisuals()
    {
        const auto& sp = vocalChain.getSpaceModule();
        revLedSmooth = std::max(sp.getReverbLevel01(), revLedSmooth * 0.84f);
        delLedSmooth = std::max(sp.getDelayLevel01(),  delLedSmooth * 0.84f);
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto b = getLocalBounds().toFloat().reduced(8.0f, 4.0f);
        drawGlassCard(g, b, 12.0f, th.accentSpace, false);

        const auto& sp = vocalChain.getSpaceModule();

        // 1. Top CRT Segmented REVERB & DELAY Visualizer + Vertical DUCK LED Column
        if (! crtStageBounds.isEmpty())
        {
            auto crt = crtStageBounds.toFloat();
            g.setColour(th.bgDeep);
            g.fillRoundedRectangle(crt, 10.0f);
            g.setColour(th.borderLight.withAlpha(0.72f));
            g.drawRoundedRectangle(crt.reduced(0.5f), 10.0f, 1.1f);

            auto in = crt.reduced(12.0f, 8.0f);
            auto duckColArea = in.removeFromRight(58.0f);
            in.removeFromRight(10.0f);

            // Twin 12-segment REVERB (Cyan) + DELAY (Pink) horizontal LED bars
            auto revRow = in.removeFromTop(in.getHeight() * 0.46f);
            in.removeFromTop(6.0f);
            auto delRow = in;

            auto drawLedMeter = [&](juce::Rectangle<float> r, const juce::String& title, float val01, juce::Colour col, const juce::String& extraBadge)
            {
                g.setColour(col.brighter(0.25f));
                g.setFont(makeFont(9.5f, true));
                g.drawText(title, r.removeFromLeft(66.0f).toNearestInt(), juce::Justification::centredLeft);

                if (extraBadge.isNotEmpty())
                {
                    auto badge = r.removeFromRight(70.0f).reduced(2.0f, 2.0f);
                    g.setColour(th.bgInput);
                    g.fillRoundedRectangle(badge, 6.0f);
                    g.setColour(col.withAlpha(0.75f));
                    g.drawRoundedRectangle(badge, 6.0f, 0.9f);
                    g.drawText(extraBadge, badge.toNearestInt(), juce::Justification::centred);
                    r.removeFromRight(6.0f);
                }

                constexpr int kSegs = 14;
                const float sw = (r.getWidth() - static_cast<float>(kSegs - 1) * 3.0f) / static_cast<float>(kSegs);
                const float sh = std::min(14.0f, r.getHeight() - 4.0f);
                const float sy = r.getCentreY() - sh * 0.5f;
                const int litCount = static_cast<int>(std::round(std::clamp(val01, 0.0f, 1.0f) * static_cast<float>(kSegs)));

                for (int s = 0; s < kSegs; ++s)
                {
                    const bool lit = (s < litCount);
                    const float sx = r.getX() + static_cast<float>(s) * (sw + 3.0f);
                    if (lit)
                    {
                        g.setColour(col.withAlpha(0.32f));
                        g.fillRoundedRectangle(sx - 1.0f, sy - 1.0f, sw + 2.0f, sh + 2.0f, 3.0f);
                        g.setColour(s >= kSegs - 2 ? th.amberWarn : col.brighter(0.2f));
                    }
                    else
                    {
                        g.setColour(th.bgCard.withAlpha(0.65f));
                    }
                    g.fillRoundedRectangle(sx, sy, sw, sh, 2.5f);
                }
            };

            const int syncIdx = static_cast<int>(std::round(processor.getAPVTS().getRawParameterValue(voxcraft::params::ids::delaySyncDiv)->load()));
            const float delMs = voxcraft::dsp::SpaceModule::getEffectiveDelayMs(syncIdx, processor.getLastHostBpm());

            drawLedMeter(revRow, voxcraft::i18n::tr(voxcraft::i18n::StrId::spaceRevLabel), revLedSmooth, th.accentTune, {});
            drawLedMeter(delRow, voxcraft::i18n::tr(voxcraft::i18n::StrId::spaceDelLabel), delLedSmooth, th.accentFx,
                         juce::String(static_cast<int>(std::round(delMs))) + " ms");

            // Right Vertical DUCK Meter Column
            const float duckDb = sp.getDuckGrDb();
            g.setColour(th.accentAI);
            g.setFont(makeFont(8.4f, true));
            g.drawText(voxcraft::i18n::tr(voxcraft::i18n::StrId::spaceDuckLabel), duckColArea.removeFromBottom(12.0f), juce::Justification::centred);
            g.setColour(th.textMain);
            g.drawText("-" + juce::String(duckDb, 1), duckColArea.removeFromTop(12.0f), juce::Justification::centred);
            auto vTrack = duckColArea.withSizeKeepingCentre(16.0f, std::max(10.0f, duckColArea.getHeight() - 4.0f));
            g.setColour(th.bgCard);
            g.fillRoundedRectangle(vTrack, 4.0f);
            const float dFrac = std::clamp(duckDb / 16.0f, 0.0f, 1.0f);
            if (dFrac > 0.01f)
            {
                const float fh = vTrack.getHeight() * dFrac;
                g.setColour(th.accentAI);
                g.fillRoundedRectangle(vTrack.getX() + 2.0f, vTrack.getBottom() - fh, vTrack.getWidth() - 4.0f, fh, 3.0f);
            }
        }

        for (const auto& r : { revBoxBounds.toFloat(), delBoxBounds.toFloat() })
        {
            g.setColour(th.bgInput.withAlpha(0.76f));
            g.fillRoundedRectangle(r, 10.0f);
            g.setColour(th.border.withAlpha(0.85f));
            g.drawRoundedRectangle(r.reduced(0.5f), 10.0f, 1.0f);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(16, 10);
        const int crtH = std::clamp(static_cast<int>(area.getHeight() * 0.30f), 64, 88);
        crtStageBounds = area.removeFromTop(crtH);
        area.removeFromTop(6);

        auto duckCol = area.removeFromRight(84);
        area.removeFromRight(8);

        revBoxBounds = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.48f));
        area.removeFromLeft(8);
        delBoxBounds = area;

        auto rIn = revBoxBounds.reduced(8, 6);
        auto rTop = rIn.removeFromTop(36);
        revLbl.setBounds(rTop.removeFromTop(13));
        revBox.setBounds(rTop.removeFromTop(23));
        rIn.removeFromTop(4);
        revToneFader.setBounds(rIn.removeFromBottom(32));
        rIn.removeFromBottom(4);
        const int kwL = (rIn.getWidth() - 8) / 2;
        revMix.setBounds(rIn.getX(), rIn.getY(), kwL, rIn.getHeight());
        revTime.setBounds(rIn.getX() + kwL + 8, rIn.getY(), kwL, rIn.getHeight());

        auto dIn = delBoxBounds.reduced(8, 6);
        auto dHdr = dIn.removeFromTop(26);
        delayToggle.setBounds(dHdr.removeFromLeft(84));
        dHdr.removeFromLeft(6);
        syncBox.setBounds(dHdr);
        dIn.removeFromTop(6);
        const int kwR = (dIn.getWidth() - 8) / 3;
        delMix.setBounds(dIn.getX(), dIn.getY(), kwR, dIn.getHeight());
        delFb.setBounds(dIn.getX() + kwR + 4, dIn.getY(), kwR, dIn.getHeight());
        delTone.setBounds(dIn.getX() + 2 * (kwR + 4), dIn.getY(), kwR, dIn.getHeight());

        duckKnob.setBounds(duckCol.withSizeKeepingCentre(duckCol.getWidth(), std::min(148, duckCol.getHeight())));
    }

private:
    VoxCraftAudioProcessor& processor;
    const voxcraft::dsp::VocalChain& vocalChain;
    juce::Label revLbl;
    juce::ComboBox revBox, syncBox;
    juce::TextButton delayToggle;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> revAtt, syncAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> delayOnAtt;

    TactileFader revToneFader;
    LabeledKnob revMix, revTime, delMix, delFb, delTone, duckKnob;

    juce::Rectangle<int> crtStageBounds, revBoxBounds, delBoxBounds;
    float revLedSmooth = 0.0f;
    float delLedSmooth = 0.0f;
};

// -------------------- 6. FX DECK (DUAL ANIMATED CRT MODULATION WAVES + 2 HARDWARE FX CARDS) --------------------
class FxDeck : public juce::Component
{
public:
    explicit FxDeck(juce::AudioProcessorValueTreeState& state)
        : apvts(state),
          fx1Amt(state, voxcraft::params::ids::fx1Amount, "FX 1", currentTheme().accentTune, "%"),
          fx2Amt(state, voxcraft::params::ids::fx2Amount, "FX 2", currentTheme().accentFx,   "%")
    {
        setupSlot(state, "FX RACK 1", voxcraft::params::ids::fx1Type, voxcraft::params::ids::fx1PostSpace,
                  lbl1, box1, post1, att1, postAtt1);
        setupSlot(state, "FX RACK 2", voxcraft::params::ids::fx2Type, voxcraft::params::ids::fx2PostSpace,
                  lbl2, box2, post2, att2, postAtt2);
        addAndMakeVisible(fx1Amt);
        addAndMakeVisible(fx2Amt);
        refreshLocalizedStrings();
        syncThemeColours();
    }

    void refreshLocalizedStrings()
    {
        const auto s = voxcraft::i18n::tr(voxcraft::i18n::StrId::fxSpaceToggle);
        post1.setButtonText(s);
        post2.setButtonText(s);
    }

    void syncThemeColours()
    {
        const auto th = currentTheme();
        lbl1.setColour(juce::Label::textColourId, th.accentTune);
        lbl2.setColour(juce::Label::textColourId, th.accentFx);
        post1.setColour(juce::TextButton::buttonOnColourId, th.accentTune.withAlpha(0.36f));
        post2.setColour(juce::TextButton::buttonOnColourId, th.accentFx.withAlpha(0.36f));
        fx1Amt.setAccentColour(th.accentTune); fx1Amt.syncLabelTheme();
        fx2Amt.setAccentColour(th.accentFx);   fx2Amt.syncLabelTheme();
    }

    void advanceAnim(int animQuality)
    {
        if (animQuality < 2)
        {
            phase += (animQuality == 1) ? 0.12f : 0.06f;
            if (phase > 628.3185f) phase -= 628.3185f;
        }
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto b = getLocalBounds().toFloat().reduced(8.0f, 4.0f);
        drawGlassCard(g, b, 12.0f, th.accentFx, false);

        // 1. Top CRT Dual Intersecting Modulation Sine Waves
        if (! waveBoxBounds.isEmpty())
        {
            auto crt = waveBoxBounds.toFloat();
            g.setColour(th.bgDeep);
            g.fillRoundedRectangle(crt, 10.0f);
            g.setColour(th.borderLight.withAlpha(0.72f));
            g.drawRoundedRectangle(crt.reduced(0.5f), 10.0f, 1.1f);

            const bool fxOn = apvts.getRawParameterValue(voxcraft::params::ids::fxOn)->load() >= 0.5f;
            const int t1 = static_cast<int>(std::round(apvts.getRawParameterValue(voxcraft::params::ids::fx1Type)->load()));
            const int t2 = static_cast<int>(std::round(apvts.getRawParameterValue(voxcraft::params::ids::fx2Type)->load()));
            const float a1 = (fxOn && t1 > 0) ? (apvts.getRawParameterValue(voxcraft::params::ids::fx1Amount)->load() / 100.0f) : 0.06f;
            const float a2 = (fxOn && t2 > 0) ? (apvts.getRawParameterValue(voxcraft::params::ids::fx2Amount)->load() / 100.0f) : 0.04f;

            auto plot = crt.reduced(10.0f, 8.0f);
            const float cy = plot.getCentreY();
            g.setColour(th.border.withAlpha(0.32f));
            g.drawHorizontalLine(static_cast<int>(cy), plot.getX(), plot.getRight());

            // Subtle scanlines
            g.setColour(juce::Colours::black.withAlpha(0.11f));
            for (int sy = static_cast<int>(plot.getY()) + 2; sy < static_cast<int>(plot.getBottom()); sy += 4)
                g.drawHorizontalLine(sy, plot.getX(), plot.getRight());

            auto drawModWave = [&](float amtNorm, float freqMul, float phaseOff, juce::Colour col, bool harmonics)
            {
                juce::Path p;
                constexpr int N = 120;
                const float amp = plot.getHeight() * 0.42f * std::clamp(amtNorm, 0.08f, 1.0f);
                for (int i = 0; i < N; ++i)
                {
                    const float t = static_cast<float>(i) / static_cast<float>(N - 1);
                    const float env = std::sin(t * 3.14159265f);
                    float yVal = std::sin(t * 6.2831853f * freqMul + phase + phaseOff);
                    if (harmonics)
                        yVal = 0.72f * yVal + 0.28f * std::sin(t * 18.84955f * freqMul - phase * 1.4f);
                    const float px = plot.getX() + t * plot.getWidth();
                    const float py = cy + yVal * amp * env;
                    if (i == 0) p.startNewSubPath(px, py);
                    else        p.lineTo(px, py);
                }
                g.setColour(col.withAlpha(0.24f));
                g.strokePath(p, juce::PathStrokeType(5.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setColour(col.brighter(0.2f));
                g.strokePath(p, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            };

            drawModWave(a1, 2.2f + static_cast<float>(t1 % 4) * 0.45f, 0.0f, th.accentTune, t1 == 6 || t1 == 8);
            drawModWave(a2, 3.0f + static_cast<float>(t2 % 4) * 0.50f, 1.8f, th.accentFx,   t2 == 6 || t2 == 8);
        }

        for (const auto& box : { leftSlotBounds.toFloat(), rightSlotBounds.toFloat() })
        {
            g.setColour(th.bgInput.withAlpha(0.76f));
            g.fillRoundedRectangle(box, 10.0f);
            g.setColour(th.border.withAlpha(0.85f));
            g.drawRoundedRectangle(box.reduced(0.5f), 10.0f, 1.0f);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(16, 10);
        const int crtH = std::clamp(static_cast<int>(area.getHeight() * 0.30f), 64, 92);
        waveBoxBounds = area.removeFromTop(crtH);
        area.removeFromTop(8);

        leftSlotBounds  = area.removeFromLeft(area.getWidth() / 2 - 6);
        area.removeFromLeft(12);
        rightSlotBounds = area;

        auto layoutSlot = [](juce::Rectangle<int> r, juce::Label& l, juce::ComboBox& c,
                             juce::TextButton& post, LabeledKnob& k)
        {
            auto in = r.reduced(12, 8);
            l.setBounds(in.removeFromTop(14));
            auto topRow = in.removeFromTop(26);
            post.setBounds(topRow.removeFromRight(84));
            topRow.removeFromRight(6);
            c.setBounds(topRow);
            in.removeFromTop(6);
            k.setBounds(in.withSizeKeepingCentre(136, std::min(138, in.getHeight())));
        };

        layoutSlot(leftSlotBounds,  lbl1, box1, post1, fx1Amt);
        layoutSlot(rightSlotBounds, lbl2, box2, post2, fx2Amt);
    }

private:
    void setupSlot(juce::AudioProcessorValueTreeState& state,
                   const juce::String& title, const char* typeId, const char* postId,
                   juce::Label& lbl, juce::ComboBox& box, juce::TextButton& postBtn,
                   std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>& boxAtt,
                   std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>& postAtt)
    {
        lbl.setText(title, juce::dontSendNotification);
        lbl.setFont(makeFont(9.5f, true));
        addAndMakeVisible(lbl);

        if (const auto* spec = voxcraft::params::findSpec(typeId))
        {
            int idx = 1;
            for (const char* opt : spec->choices)
                box.addItem(opt, idx++);
        }
        addAndMakeVisible(box);
        boxAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(state, typeId, box);

        postBtn.setTooltip(voxcraft::u8("OFF = Apenas Voz | ON = Processa também Reverb e Delay"));
        postBtn.setClickingTogglesState(true);
        addAndMakeVisible(postBtn);
        postAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(state, postId, postBtn);
    }

    juce::AudioProcessorValueTreeState& apvts;
    juce::Label lbl1, lbl2;
    juce::ComboBox box1, box2;
    juce::TextButton post1, post2;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> att1, att2;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> postAtt1, postAtt2;
    LabeledKnob fx1Amt, fx2Amt;
    juce::Rectangle<int> waveBoxBounds, leftSlotBounds, rightSlotBounds;
    float phase = 0.0f;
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
          spaceDeck(proc),
          fxDeck(proc.getAPVTS()),
          voiceAnalyzerView(proc)
    {
        auto& apvts = processor.getAPVTS();
        const auto th = currentTheme();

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

        tabs[0] = std::make_unique<MonitorTabPill>(nullptr, nullptr, "", th.accentAI,    [this] { selectTab(0); });
        tabs[1] = std::make_unique<MonitorTabPill>(&apvts, voxcraft::params::ids::tuneOn,     "", th.accentTune,  [this] { selectTab(1); });
        tabs[2] = std::make_unique<MonitorTabPill>(&apvts, voxcraft::params::ids::cleanupOn,  "", th.accentClean, [this] { selectTab(2); });
        tabs[3] = std::make_unique<MonitorTabPill>(&apvts, voxcraft::params::ids::toneOn,     "", th.accentTone,  [this] { selectTab(3); });
        tabs[4] = std::make_unique<MonitorTabPill>(&apvts, voxcraft::params::ids::dynamicsOn, "", th.accentDyn,   [this] { selectTab(4); });
        tabs[5] = std::make_unique<MonitorTabPill>(&apvts, voxcraft::params::ids::spaceOn,    "", th.accentSpace, [this] { selectTab(5); });
        tabs[6] = std::make_unique<MonitorTabPill>(&apvts, voxcraft::params::ids::fxOn,       "", th.accentFx,    [this] { selectTab(6); });
        tabs[7] = std::make_unique<MonitorTabPill>(nullptr, nullptr, "", th.accentTune, [this] { selectTab(7); });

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

        refreshLocalizedStrings();
        selectTab(0);
        startTimerHz(24);
    }

    ~MonitorStageComponent() override { stopTimer(); }

    void refreshLocalizedStrings()
    {
        backHomeBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::backBtn));
        tabs[0]->setLabelText(voxcraft::i18n::tr(voxcraft::i18n::StrId::tabHome));
        tabs[1]->setLabelText(voxcraft::i18n::tr(voxcraft::i18n::StrId::tabTune));
        tabs[2]->setLabelText(voxcraft::i18n::tr(voxcraft::i18n::StrId::tabCleanup));
        tabs[3]->setLabelText(voxcraft::i18n::tr(voxcraft::i18n::StrId::tabTone));
        tabs[4]->setLabelText(voxcraft::i18n::tr(voxcraft::i18n::StrId::tabDyn));
        tabs[5]->setLabelText(voxcraft::i18n::tr(voxcraft::i18n::StrId::tabSpace));
        tabs[6]->setLabelText(voxcraft::i18n::tr(voxcraft::i18n::StrId::tabFx));
        tabs[7]->setLabelText(voxcraft::i18n::tr(voxcraft::i18n::StrId::tabVoice));

        homeAiView.refreshLocalizedStrings();
        tuneDeck.refreshLocalizedStrings();
        cleanupDeck.refreshLocalizedStrings();
        toneDeck.refreshLocalizedStrings();
        dynamicsDeck.refreshLocalizedStrings();
        spaceDeck.refreshLocalizedStrings();
        fxDeck.refreshLocalizedStrings();
        voiceAnalyzerView.refreshLocalizedStrings();
        repaint();
    }

    void selectTab(int idx)
    {
        const int next = std::clamp(idx, 0, 7);
        if (next != activeIndex)
            tabFadeAlpha = 0.35f;
        activeIndex = next;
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

        juce::ColourGradient scrGrad(th.bgPanel, b.getX(), b.getY(),
                                     th.bgDeep, b.getX(), b.getBottom(), false);
        g.setGradientFill(scrGrad);
        g.fillRoundedRectangle(b, 14.0f);

        juce::ColourGradient sheen(juce::Colours::white.withAlpha(0.08f), b.getCentreX(), b.getY(),
                                   juce::Colours::transparentBlack, b.getCentreX(), b.getY() + 68.0f, false);
        g.setGradientFill(sheen);
        g.fillRoundedRectangle(b.reduced(2.0f), 13.0f);

        auto hud = b.reduced(10.0f, 5.0f).removeFromTop(22.0f);
        const auto& keys = voxcraft::params::keyChoices();
        const auto& scales = voxcraft::params::scaleChoices();
        const int keyIdx   = std::clamp(static_cast<int>(std::round(processor.getAPVTS().getRawParameterValue(voxcraft::params::ids::tuneKey)->load())), 0, 11);
        const int scaleIdx = std::clamp(static_cast<int>(std::round(processor.getAPVTS().getRawParameterValue(voxcraft::params::ids::tuneScale)->load())), 0, 10);
        const int modeIdx  = static_cast<int>(std::round(processor.getAPVTS().getRawParameterValue(voxcraft::params::ids::tuneMode)->load()));

        g.setFont(makeFont(10.2f, true));
        g.setColour(th.textMuted);
        g.drawText(voxcraft::i18n::tr(voxcraft::i18n::StrId::tuneKey), keyLabelBounds, juce::Justification::centredRight, true);
        g.setColour(th.textMain);
        g.drawText(keys[static_cast<size_t>(keyIdx)], keyValBounds, juce::Justification::centred);

        g.setColour(th.textMuted);
        g.drawText(voxcraft::i18n::tr(voxcraft::i18n::StrId::tuneScale), scaleLabelBounds, juce::Justification::centredRight, true);
        g.setColour(th.textMain);
        g.drawText(juce::String(scales[static_cast<size_t>(scaleIdx)]).toUpperCase(), scaleValBounds, juce::Justification::centred, true);

        const float lufs = processor.getVocalChain().getShortTermLufs();
        const juce::String latBadge = (modeIdx == 0 ? "LIVE " : "STUDIO ")
            + juce::String(processor.getCurrentLatencyMs(), 1) + " ms";
        const juce::String rightBadge = latBadge
            + juce::String(lufs > -55.0f ? ("  |  " + juce::String(lufs, 1) + " LUFS") : "");
        g.setColour(modeIdx == 0 ? th.amberWarn : th.accentAI);
        g.drawText(rightBadge, hud.removeFromRight(195.0f), juce::Justification::centredRight, true);

        g.setColour(th.borderLight.withAlpha(0.5f));
        g.drawHorizontalLine(static_cast<int>(b.getY()) + 30, b.getX() + 10.0f, b.getRight() - 10.0f);
    }

    void paintOverChildren(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        if (tabFadeAlpha < 0.99f)
        {
            const float veil = (1.0f - tabFadeAlpha) * 0.45f;
            g.setColour(th.bgDeep.withAlpha(veil));
            g.fillRoundedRectangle(getLocalBounds().toFloat().withTrimmedTop(32.0f), 10.0f);
        }

        if (overlaySplashTimer > 0.0f)
        {
            const float alpha = std::min(1.0f, overlaySplashTimer * 1.4f);
            auto pill = getLocalBounds().toFloat().withSizeKeepingCentre(360.0f, 54.0f);
            g.setColour(th.bgDeep.withAlpha(0.92f * alpha));
            g.fillRoundedRectangle(pill, 14.0f);
            g.setColour(th.accentAI.withAlpha(0.9f * alpha));
            g.drawRoundedRectangle(pill, 14.0f, 1.5f);
            g.setColour(th.textMain.withAlpha(alpha));
            g.setFont(makeFont(13.0f, true, true));
            g.drawText(overlaySplashName.toUpperCase() + "  —  " + voxcraft::i18n::tr(voxcraft::i18n::StrId::presetLoaded),
                       pill, juce::Justification::centred, true);
        }
    }

    void resized() override
    {
        auto b = getLocalBounds();
        auto hud = b.reduced(10, 4).removeFromTop(24);
        backHomeBtn.setBounds(hud.removeFromLeft(74).reduced(0, 2));
        hud.removeFromLeft(6);

        keyLabelBounds = hud.removeFromLeft(40);
        keyPrevBtn.setBounds(hud.removeFromLeft(18).reduced(0, 2));
        keyValBounds = hud.removeFromLeft(28);
        keyNextBtn.setBounds(hud.removeFromLeft(18).reduced(0, 2));
        hud.removeFromLeft(10);

        scaleLabelBounds = hud.removeFromLeft(50);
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
        const int animQ = processor.getPluginSettings().get().animationQuality;

        if (tabFadeAlpha < 1.0f)
            tabFadeAlpha = std::min(1.0f, tabFadeAlpha + 0.14f);

        if (overlaySplashTimer > 0.0f)
            overlaySplashTimer = std::max(0.0f, overlaySplashTimer - (1.0f / 24.0f));

        if (activeIndex == 1)      tuneDeck.updateLiveVisuals();
        else if (activeIndex == 2) cleanupDeck.repaint();
        else if (activeIndex == 4) dynamicsDeck.updateLiveVisuals();
        else if (activeIndex == 5) spaceDeck.updateLiveVisuals();
        else if (activeIndex == 6) fxDeck.advanceAnim(animQ);

        repaint(getLocalBounds().removeFromTop(32));
        if (overlaySplashTimer > 0.0f || tabFadeAlpha < 1.0f)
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
    float tabFadeAlpha = 1.0f;
    juce::String overlaySplashName;
    float overlaySplashTimer = 0.0f;
};

} // namespace voxcraft::ui
