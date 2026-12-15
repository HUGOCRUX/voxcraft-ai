#pragma once

#include "VoxCraftLookAndFeel.h"
#include "BuddyPanelComponent.h"
#include "SpectrumEqComponent.h"
#include "PianoScaleComponent.h"
#include "VoiceAnalyzerView.h"
#include "SettingsOverlay.h"
#include "../PluginProcessor.h"
#include "../Parameters.h"
#include "../Settings/Localization.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <cmath>
#include <functional>

namespace voxcraft::ui
{

// Bottom Monitor Mode Pill with integrated Module Power LED (clickable LED dot for Tabs 1..6)
class MonitorTabPill : public juce::Component
{
public:
    MonitorTabPill(juce::String label,
                   juce::Colour col,
                   bool hasPowerDot,
                   std::function<void()> onSelect,
                   std::function<void()> onTogglePower = {})
        : title(std::move(label)),
          accent(col),
          showPower(hasPowerDot),
          selectCb(std::move(onSelect)),
          powerCb(std::move(onTogglePower))
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void setAccentColour(juce::Colour c) { accent = c; repaint(); }
    void setTitleText(const juce::String& t) { title = t; repaint(); }
    void setActiveTab(bool active) { isSelected = active; repaint(); }
    void setModuleEnabled(bool enabled) { isPowered = enabled; repaint(); }

    void mouseEnter(const juce::MouseEvent&) override { hovered = true; repaint(); }
    void mouseExit(const juce::MouseEvent&) override { hovered = false; repaint(); }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (showPower && ledHitArea.contains(e.position))
        {
            if (powerCb) powerCb();
        }
        else if (selectCb)
        {
            selectCb();
        }
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto r = getLocalBounds().toFloat().reduced(1.2f);
        const bool lit = (! showPower) || isPowered;

        g.setColour(juce::Colours::black.withAlpha(0.28f));
        g.fillRoundedRectangle(r.translated(0.0f, 1.5f), 8.5f);

        juce::ColourGradient grad(
            (isSelected ? th.bgElevated.interpolatedWith(accent, 0.22f)
                        : (hovered ? th.bgElevated : th.bgInput)),
            r.getX(), r.getY(),
            th.bgDeep, r.getX(), r.getBottom(), false);
        g.setGradientFill(grad);
        g.fillRoundedRectangle(r, 8.5f);

        g.setColour(isSelected ? accent.brighter(0.2f)
                               : (hovered ? th.borderLight : th.border.withAlpha(0.8f)));
        g.drawRoundedRectangle(r, 8.5f, isSelected ? 1.65f : 1.0f);

        auto textR = r.reduced(6.0f, 2.0f);
        if (showPower)
        {
            ledHitArea = r.withWidth(20.0f);
            const float cx = r.getX() + 10.5f;
            const float cy = r.getCentreY();
            if (isPowered)
            {
                g.setColour(accent.withAlpha(0.40f));
                g.fillEllipse(cx - 6.0f, cy - 6.0f, 12.0f, 12.0f);
                g.setColour(accent.brighter(0.25f));
                g.fillEllipse(cx - 3.3f, cy - 3.3f, 6.6f, 6.6f);
            }
            else
            {
                g.setColour(th.textDim.withAlpha(0.4f));
                g.drawEllipse(cx - 3.3f, cy - 3.3f, 6.6f, 6.6f, 1.2f);
            }
            textR.removeFromLeft(11.0f);
        }

        g.setColour(isSelected ? th.textMain : (lit ? th.textMuted : th.textDim));
        g.setFont(makeFont(9.4f, isSelected));
        g.drawFittedText(title, textR.toNearestInt(), juce::Justification::centred, 1);
    }

private:
    juce::String title;
    juce::Colour accent;
    bool showPower = false;
    bool isSelected = false;
    bool isPowered = true;
    bool hovered = false;
    juce::Rectangle<float> ledHitArea;
    std::function<void()> selectCb, powerCb;
};

// -------------------- 1. TUNE DECK (VOCALINGS-2 CLEAN CRT + DEDICATED 5s AUTO-KEY + COLLAPSIBLE PRO DRAWER) --------------------
class TuneDeck : public juce::Component
{
public:
    explicit TuneDeck(VoxCraftAudioProcessor& proc)
        : processor(proc),
          vocalChain(proc.getVocalChain()),
          pianoScale(proc.getAPVTS()),
          humanKnob(proc.getAPVTS(),  voxcraft::params::ids::tuneHumanize, "HUMANIZE", currentTheme().accentTune, "%"),
          flexKnob(proc.getAPVTS(),   voxcraft::params::ids::tuneFlexTune, "FLEX-TUNE",currentTheme().accentTune, "%"),
          vibKnob(proc.getAPVTS(),    voxcraft::params::ids::tuneVibrato,  "VIBRATO",  currentTheme().accentTune, "%"),
          amountKnob(proc.getAPVTS(), voxcraft::params::ids::tuneAmount,   "SERIES AMT",currentTheme().accentAI,  "%")
    {
        auto& apvts = proc.getAPVTS();

        addCombo(apvts, voxcraft::params::ids::tuneKey,       keyBox,   keyAtt,   keyLbl);
        addCombo(apvts, voxcraft::params::ids::tuneScale,     scaleBox, scaleAtt, scaleLbl);
        addCombo(apvts, voxcraft::params::ids::tuneVoiceType, voiceBox, voiceAtt, voiceLbl);

        autoKeyBtn.onClick = [this]
        {
            const auto st = processor.getVocalAnalyzer().getAutoKeyResult().state;
            if (st == voxcraft::ai::AutoKeyState::Scanning)
            {
                processor.cancelAutoKeyScan();
            }
            else
            {
                processor.startAutoKeyScan(5.0f);
            }
            if (onInteract) onInteract(autoKeyBtn);
            refreshAutoKeyUi();
        };
        addAndMakeVisible(autoKeyBtn);

        proToggleBtn.setClickingTogglesState(true);
        proToggleBtn.setToggleState(false, juce::dontSendNotification);
        proToggleBtn.onClick = [this]
        {
            showPro = proToggleBtn.getToggleState();
            updateProVisibility();
            resized();
            repaint();
        };
        addAndMakeVisible(proToggleBtn);

        addChildComponent(pianoScale);
        addChildComponent(humanKnob);
        addChildComponent(flexKnob);
        addChildComponent(vibKnob);
        addChildComponent(amountKnob);

        auto hook = [this](juce::Component& c)
        {
            if (onInteract) onInteract(c);
        };
        humanKnob.setOnInteract(hook);
        flexKnob.setOnInteract(hook);
        vibKnob.setOnInteract(hook);
        amountKnob.setOnInteract(hook);
        voiceBox.onChange = [this] { if (onInteract) onInteract(voiceBox); };
        keyBox.onChange   = [this] { if (onInteract) onInteract(keyBox); };
        scaleBox.onChange = [this] { if (onInteract) onInteract(scaleBox); };

        updateProVisibility();
        refreshLocalizedStrings();
        syncThemeColours();
    }

    void setOnInteract(std::function<void(juce::Component&)> cb) { onInteract = std::move(cb); }

    void flashAutoKeyApplied()
    {
        autoKeyAppliedFlash = 2.0f;
        refreshAutoKeyUi();
        repaint();
    }

    void refreshLocalizedStrings()
    {
        keyLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::tuneKey), juce::dontSendNotification);
        scaleLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::tuneScale), juce::dontSendNotification);
        voiceLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::tuneVoice), juce::dontSendNotification);
        proToggleBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::tuneProToggle));
        refreshAutoKeyUi();
        repaint();
    }

    void syncThemeColours()
    {
        const auto th = currentTheme();
        for (auto* l : { &keyLbl, &scaleLbl, &voiceLbl })
            l->setColour(juce::Label::textColourId, th.textMuted);

        proToggleBtn.setColour(juce::TextButton::buttonColourId, th.bgElevated);
        proToggleBtn.setColour(juce::TextButton::buttonOnColourId, th.accentTune.withAlpha(0.35f));
        proToggleBtn.setColour(juce::TextButton::textColourOffId, th.textMuted);
        proToggleBtn.setColour(juce::TextButton::textColourOnId, th.textMain);

        for (auto* k : { &humanKnob, &flexKnob, &vibKnob })
        {
            k->setAccentColour(th.accentTune);
            k->syncLabelTheme();
        }
        amountKnob.setAccentColour(th.accentAI);
        amountKnob.syncLabelTheme();
        refreshAutoKeyUi();
    }

    void updateLiveVisuals()
    {
        if (autoKeyAppliedFlash > 0.0f)
            autoKeyAppliedFlash = std::max(0.0f, autoKeyAppliedFlash - (1.0f / 20.0f));

        const auto& tm = vocalChain.getTuneModule();
        pianoScale.updateLiveNotes(tm.getDetectedMidi(), tm.getTargetMidi(), tm.isVoiced());
        const float rawCents = tm.getCorrectionCents();
        smoothedCents += (rawCents - smoothedCents) * 0.30f;
        refreshAutoKeyUi();
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto b = getLocalBounds().toFloat().reduced(8.0f, 4.0f);
        drawGlassCard(g, b, 12.0f, th.accentTune, false);

        const auto& tm = vocalChain.getTuneModule();
        const bool voiced = tm.isVoiced();
        const juce::String noteStr = voiced ? midiToName(tm.getTargetMidi()) : "--";
        const auto ak = processor.getVocalAnalyzer().getAutoKeyResult();

        // Main Glowing CRT Pitch Telemetry Stage
        if (! crtHeroBounds.isEmpty())
        {
            auto crt = crtHeroBounds.toFloat();
            g.setColour(th.bgDeep);
            g.fillRoundedRectangle(crt, 11.0f);
            g.setColour(th.borderLight.withAlpha(0.70f));
            g.drawRoundedRectangle(crt.reduced(0.5f), 11.0f, 1.15f);

            // Subtle phosphor scanlines
            g.setColour(juce::Colours::black.withAlpha(0.11f));
            for (int sy = static_cast<int>(crt.getY()) + 3; sy < static_cast<int>(crt.getBottom()) - 2; sy += 4)
                g.drawHorizontalLine(sy, crt.getX() + 4.0f, crt.getRight() - 4.0f);

            // Left Note & Cents Deviation Pod inside CRT
            auto notePod = crt.reduced(10.0f, 8.0f);
            auto leftMeter = notePod.removeFromLeft(std::min(190.0f, notePod.getWidth() * 0.36f));

            const bool locked = voiced && std::abs(smoothedCents) < 10.0f;
            const juce::Colour noteCol = voiced ? (locked ? th.accentClean.brighter(0.25f) : th.accentTune.brighter(0.2f))
                                                : th.textDim;
            g.setColour(noteCol);
            g.setFont(makeFont(leftMeter.getHeight() >= 110.0f ? 42.0f : 30.0f, true));
            g.drawText(noteStr, leftMeter.removeFromTop(leftMeter.getHeight() * 0.56f).toNearestInt(),
                       juce::Justification::centred, false);

            // Cents meter gauge (-50c ... 0 ... +50c)
            auto centsArea = leftMeter.removeFromTop(24.0f).reduced(6.0f, 0.0f);
            auto barTrack = juce::Rectangle<float>(centsArea.getX(), centsArea.getY() + 6.0f, centsArea.getWidth(), 8.0f);
            g.setColour(th.bgCard);
            g.fillRoundedRectangle(barTrack, 4.0f);
            const float centerX = barTrack.getCentreX();
            g.setColour(th.borderLight);
            g.fillRect(centerX - 1.0f, barTrack.getY() - 2.0f, 2.0f, barTrack.getHeight() + 4.0f);

            if (voiced)
            {
                const float normC = std::clamp(smoothedCents / 50.0f, -1.0f, 1.0f);
                const float dotX = centerX + normC * (barTrack.getWidth() * 0.46f);
                g.setColour(noteCol.withAlpha(0.35f));
                g.fillEllipse(dotX - 7.0f, barTrack.getCentreY() - 7.0f, 14.0f, 14.0f);
                g.setColour(noteCol);
                g.fillEllipse(dotX - 4.0f, barTrack.getCentreY() - 4.0f, 8.0f, 8.0f);
            }

            g.setColour(th.textMuted);
            g.setFont(makeFont(9.5f, true));
            const juce::String centsTxt = voiced
                ? ((smoothedCents >= 0 ? "+" : "") + juce::String(static_cast<int>(std::round(smoothedCents))) + " cents")
                : voxcraft::i18n::tr(voxcraft::i18n::StrId::autoKeyNoVoice);
            g.drawText(centsTxt, leftMeter.toNearestInt(), juce::Justification::centredTop, true);

            // Right Pitch Ribbon Trace Graph inside CRT
            notePod.removeFromLeft(10.0f);
            auto plot = notePod;
            g.setColour(th.bgInput.withAlpha(0.55f));
            g.fillRoundedRectangle(plot, 8.0f);
            g.setColour(th.border.withAlpha(0.65f));
            g.drawRoundedRectangle(plot, 8.0f, 0.9f);

            g.saveState();
            g.reduceClipRegion(plot.reduced(2.0f).toNearestInt());

            std::array<voxcraft::dsp::PitchTracePoint, 128> trace {};
            tm.readPitchHistory(trace.data(), static_cast<int>(trace.size()));

            float centerMidi = 60.0f;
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
                const float norm = std::clamp(0.5f - (m - centerMidi) / 14.0f, 0.06f, 0.94f);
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
                    if (! rawOpen) { rawPath.startNewSubPath(x, yR); rawOpen = true; } else rawPath.lineTo(x, yR);
                    if (! tgtOpen) { tgtPath.startNewSubPath(x, yT); tgtOpen = true; } else tgtPath.lineTo(x, yT);
                }
                else
                {
                    rawOpen = false;
                    tgtOpen = false;
                }
            }

            g.setColour(th.amberWarn.withAlpha(0.68f));
            g.strokePath(rawPath, juce::PathStrokeType(1.4f));
            g.setColour(th.accentTune.withAlpha(0.28f));
            g.strokePath(tgtPath, juce::PathStrokeType(4.5f));
            g.setColour(th.accentTune.brighter(0.25f));
            g.strokePath(tgtPath, juce::PathStrokeType(2.2f));

            // Top-right bend & mode indicator badge
            const int bendIdx = static_cast<int>(std::round(processor.getAPVTS().getRawParameterValue(voxcraft::params::ids::tuneBendOctave)->load()));
            const juce::String bendBadge = (bendIdx == 0) ? "BEND: -1 OCT"
                                         : ((bendIdx == 2) ? "BEND: +1 OCT" : "SERIES 100%");
            g.setColour(bendIdx == 1 ? th.textMuted : th.accentAI.brighter(0.25f));
            g.setFont(makeFont(8.8f, true));
            g.drawText(bendBadge, plot.toNearestInt().reduced(6, 4), juce::Justification::topRight);

            g.restoreState();
        }

        // AUTO-KEY 5s Progress / Top-3 Candidates Strip
        if (! autoKeyStripBounds.isEmpty() && (ak.state == voxcraft::ai::AutoKeyState::Scanning || autoKeyAppliedFlash > 0.0f))
        {
            auto sr = autoKeyStripBounds.toFloat();
            g.setColour(th.bgDeep);
            g.fillRoundedRectangle(sr, 6.0f);
            if (ak.state == voxcraft::ai::AutoKeyState::Scanning)
            {
                g.setColour(th.amberWarn.withAlpha(0.32f));
                g.fillRoundedRectangle(sr.withWidth(sr.getWidth() * std::clamp(ak.progress01, 0.0f, 1.0f)), 6.0f);
                g.setColour(th.amberWarn.brighter(0.25f));
                g.setFont(makeFont(9.2f, true));
                g.drawText(voxcraft::i18n::tr(voxcraft::i18n::StrId::autoKeyScanning)
                               + "  " + juce::String(ak.elapsedSec, 1) + " / " + juce::String(ak.targetSec, 0) + " s",
                           sr.toNearestInt(), juce::Justification::centred);
            }
            else if (ak.hasResult)
            {
                const auto& keyNames = voxcraft::params::keyChoices();
                juce::String topTxt = voxcraft::i18n::tr(voxcraft::i18n::StrId::autoKeyDone) + ": ";
                for (size_t i = 0; i < 3; ++i)
                {
                    if (ak.top3[i].confidence <= 0.0f) continue;
                    if (i > 0) topTxt << "  |  ";
                    topTxt << keyNames[static_cast<size_t>(std::clamp(ak.top3[i].key, 0, 11))]
                           << (ak.top3[i].scale == 1 ? " Maj" : " Min");
                }
                g.setColour(th.accentClean.brighter(0.25f));
                g.setFont(makeFont(9.2f, true));
                g.drawText(topTxt, sr.toNearestInt(), juce::Justification::centred, true);
            }
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(16, 10);

        // Top Bar: Key + Scale + AUTO-KEY (5s) + PRO Toggle
        auto topBar = area.removeFromTop(40);
        proToggleBtn.setBounds(topBar.removeFromRight(58).removeFromBottom(26));
        topBar.removeFromRight(6);
        autoKeyBtn.setBounds(topBar.removeFromRight(124).removeFromBottom(26));
        topBar.removeFromRight(10);

        const int cw = (topBar.getWidth() - 8) / 2;
        auto placeC = [](juce::Rectangle<int> r, juce::Label& l, juce::ComboBox& c)
        {
            l.setBounds(r.removeFromTop(14));
            c.setBounds(r.removeFromTop(24));
        };
        placeC(topBar.removeFromLeft(cw), keyLbl, keyBox);
        topBar.removeFromLeft(8);
        placeC(topBar, scaleLbl, scaleBox);
        area.removeFromTop(6);

        // Optional Auto-Key 5s progress strip
        const auto ak = processor.getVocalAnalyzer().getAutoKeyResult();
        if (ak.state == voxcraft::ai::AutoKeyState::Scanning || autoKeyAppliedFlash > 0.0f)
        {
            autoKeyStripBounds = area.removeFromTop(20);
            area.removeFromTop(4);
        }
        else
        {
            autoKeyStripBounds = {};
        }

        if (showPro)
        {
            const int heroH = std::clamp(static_cast<int>(area.getHeight() * 0.44f), 82, 128);
            crtHeroBounds = area.removeFromTop(heroH);
            area.removeFromTop(6);

            auto proRow = area;
            const int pianoW = static_cast<int>(proRow.getWidth() * 0.34f);
            pianoScale.setBounds(proRow.removeFromLeft(pianoW));
            proRow.removeFromLeft(8);

            auto vCol = proRow.removeFromLeft(112);
            voiceLbl.setBounds(vCol.removeFromTop(14));
            voiceBox.setBounds(vCol.removeFromTop(24));
            proRow.removeFromLeft(6);

            const int kw = (proRow.getWidth() - 12) / 4;
            humanKnob.setBounds(proRow.getX(), proRow.getY(), kw, proRow.getHeight());
            flexKnob.setBounds(proRow.getX() + (kw + 4), proRow.getY(), kw, proRow.getHeight());
            vibKnob.setBounds(proRow.getX() + 2 * (kw + 4), proRow.getY(), kw, proRow.getHeight());
            amountKnob.setBounds(proRow.getX() + 3 * (kw + 4), proRow.getY(), kw, proRow.getHeight());
        }
        else
        {
            crtHeroBounds = area;
        }
    }

private:
    void updateProVisibility()
    {
        pianoScale.setVisible(showPro);
        voiceLbl.setVisible(showPro);
        voiceBox.setVisible(showPro);
        humanKnob.setVisible(showPro);
        flexKnob.setVisible(showPro);
        vibKnob.setVisible(showPro);
        amountKnob.setVisible(showPro);
    }

    void refreshAutoKeyUi()
    {
        const auto th = currentTheme();
        const auto ak = processor.getVocalAnalyzer().getAutoKeyResult();
        if (ak.state == voxcraft::ai::AutoKeyState::Scanning)
        {
            autoKeyBtn.setButtonText(juce::String(std::max(1, static_cast<int>(std::ceil(ak.targetSec - ak.elapsedSec)))) + "s...");
            autoKeyBtn.setColour(juce::TextButton::buttonColourId, th.amberWarn.withAlpha(0.38f));
            autoKeyBtn.setColour(juce::TextButton::textColourOffId, th.amberWarn.brighter(0.3f));
        }
        else if (autoKeyAppliedFlash > 0.0f)
        {
            autoKeyBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::autoKeyDone));
            autoKeyBtn.setColour(juce::TextButton::buttonColourId, th.accentClean.withAlpha(0.38f));
            autoKeyBtn.setColour(juce::TextButton::textColourOffId, th.accentClean.brighter(0.3f));
        }
        else
        {
            autoKeyBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::autoKeyScanBtn));
            autoKeyBtn.setColour(juce::TextButton::buttonColourId, th.accentAI.withAlpha(0.30f));
            autoKeyBtn.setColour(juce::TextButton::textColourOffId, th.accentAI.brighter(0.35f));
        }
    }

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

    juce::Label keyLbl, scaleLbl, voiceLbl;
    juce::ComboBox keyBox, scaleBox, voiceBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> keyAtt, scaleAtt, voiceAtt;
    juce::TextButton autoKeyBtn, proToggleBtn;

    LabeledKnob humanKnob, flexKnob, vibKnob, amountKnob;
    std::function<void(juce::Component&)> onInteract;

    juce::Rectangle<int> crtHeroBounds, autoKeyStripBounds;
    float smoothedCents = 0.0f;
    float autoKeyAppliedFlash = 0.0f;
    bool showPro = false;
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

    void setOnInteract(std::function<void(juce::Component&)> cb)
    {
        focusFader.setOnInteract(cb);
        deessAmt.setOnInteract(cb);
        gateThresh.setOnInteract(cb);
        gateAmt.setOnInteract(cb);
        gateRel.setOnInteract(cb);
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
        const int crtH = std::clamp(static_cast<int>(area.getHeight() * 0.40f), 94, 134);
        waveCrtBounds = area.removeFromTop(crtH);
        area.removeFromTop(6);

        meterAreaBounds = area.removeFromBottom(48);
        area.removeFromBottom(6);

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

    void setOnInteract(std::function<void(juce::Component&)> cb)
    {
        spectrum.setOnInteract(cb);
        lowCutFader.setOnInteract(cb);
        highCutFader.setOnInteract(cb);
        lowGain.setOnInteract(cb);
        midFreq.setOnInteract(cb);
        midGain.setOnInteract(cb);
        midQ.setOnInteract(cb);
        highGain.setOnInteract(cb);
        airKnob.setOnInteract(cb);
        charBox.onChange = [this, cb] { if (cb) cb(charBox); };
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

    void setOnInteract(std::function<void(juce::Component&)> cb)
    {
        compKnob.setOnInteract(cb);
        glueKnob.setOnInteract(cb);
        tapeKnob.setOnInteract(cb);
        exciterKnob.setOnInteract(cb);
        charBox.onChange = [this, cb] { if (cb) cb(charBox); };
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
        const float coeff = (targetGr > needleGr) ? 0.45f : 0.14f;
        needleGr += (targetGr - needleGr) * coeff;
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto b = getLocalBounds().toFloat().reduced(8.0f, 4.0f);
        drawGlassCard(g, b, 12.0f, th.accentDyn, false);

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
            constexpr float minDeg = -46.0f * (3.14159265f / 180.0f);
            constexpr float maxDeg = +46.0f * (3.14159265f / 180.0f);

            juce::Path scaleArc;
            scaleArc.addCentredArc(pivotX, pivotY, arcR, arcR, 0.0f, minDeg, maxDeg, true);
            g.setColour(th.borderLight.withAlpha(0.42f));
            g.strokePath(scaleArc, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            juce::Path hotArc;
            hotArc.addCentredArc(pivotX, pivotY, arcR, arcR, 0.0f, minDeg, minDeg + (maxDeg - minDeg) * 0.45f, true);
            g.setColour(th.accentDyn.withAlpha(0.62f));
            g.strokePath(hotArc, juce::PathStrokeType(4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            struct VuTick { float db; const char* lbl; };
            static constexpr std::array<VuTick, 5> ticks {{ { 20.0f, "-20" }, { 12.0f, "-12" }, { 6.0f, "-6" }, { 2.0f, "-2" }, { 0.0f, "0 dB" } }};
            g.setFont(makeFont(8.5f, true));
            for (const auto& t : ticks)
            {
                const float norm = 1.0f - (t.db / 20.0f);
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

// -------------------- 5. SPACE DECK (TWIN CYAN/PINK LEDS + DUAL REV DUCK & DEL DUCK METERS + DELAY MS) --------------------
class SpaceDeck : public juce::Component
{
public:
    explicit SpaceDeck(VoxCraftAudioProcessor& proc)
        : processor(proc),
          vocalChain(proc.getVocalChain()),
          revToneFader(proc.getAPVTS(), voxcraft::params::ids::reverbTone, "", currentTheme().accentSpace, "%", "DARK", "BRIGHT"),
          revMix(proc.getAPVTS(),      voxcraft::params::ids::reverbMix,     "REV MIX",  currentTheme().accentSpace, "%"),
          revTime(proc.getAPVTS(),     voxcraft::params::ids::reverbTime,    "REV TIME", currentTheme().accentSpace, " s"),
          delMix(proc.getAPVTS(),      voxcraft::params::ids::delayMix,      "DLY MIX",  currentTheme().accentFx,    "%"),
          delFb(proc.getAPVTS(),       voxcraft::params::ids::delayFeedback, "FEEDBACK", currentTheme().accentFx,    "%"),
          delTone(proc.getAPVTS(),     voxcraft::params::ids::delayTone,     "DLY TONE", currentTheme().accentFx,    "%", true),
          revDuckKnob(proc.getAPVTS(), voxcraft::params::ids::spaceDuck,     "REV DUCK", currentTheme().accentSpace, "%"),
          delDuckKnob(proc.getAPVTS(), voxcraft::params::ids::delayDuck,     "DEL DUCK", currentTheme().accentFx,    "%")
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
        addAndMakeVisible(revDuckKnob);
        addAndMakeVisible(delDuckKnob);

        refreshLocalizedStrings();
        syncThemeColours();
    }

    void setOnInteract(std::function<void(juce::Component&)> cb)
    {
        revToneFader.setOnInteract(cb);
        revMix.setOnInteract(cb);
        revTime.setOnInteract(cb);
        delMix.setOnInteract(cb);
        delFb.setOnInteract(cb);
        delTone.setOnInteract(cb);
        revDuckKnob.setOnInteract(cb);
        delDuckKnob.setOnInteract(cb);
        revBox.onChange = [this, cb] { if (cb) cb(revBox); };
        syncBox.onChange = [this, cb] { if (cb) cb(syncBox); };
        delayToggle.onClick = [this, cb] { if (cb) cb(delayToggle); };
    }

    void refreshLocalizedStrings()
    {
        revLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::spaceModeLbl), juce::dontSendNotification);
        revToneFader.setLabels("", voxcraft::i18n::tr(voxcraft::i18n::StrId::spaceToneDark),
                                   voxcraft::i18n::tr(voxcraft::i18n::StrId::spaceToneBright));
        revDuckKnob.setLabelText(voxcraft::i18n::tr(voxcraft::i18n::StrId::reverbDuckLbl));
        delDuckKnob.setLabelText(voxcraft::i18n::tr(voxcraft::i18n::StrId::delayDuckLbl));
        repaint();
    }

    void syncThemeColours()
    {
        const auto th = currentTheme();
        revLbl.setColour(juce::Label::textColourId, th.accentSpace);
        delayToggle.setColour(juce::TextButton::buttonOnColourId, th.accentFx.withAlpha(0.34f));
        revToneFader.setAccentColour(th.accentSpace); revToneFader.syncLabelTheme();
        for (auto* k : { &revMix, &revTime, &revDuckKnob }) { k->setAccentColour(th.accentSpace); k->syncLabelTheme(); }
        for (auto* k : { &delMix, &delFb, &delTone, &delDuckKnob }) { k->setAccentColour(th.accentFx); k->syncLabelTheme(); }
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

        if (! crtStageBounds.isEmpty())
        {
            auto crt = crtStageBounds.toFloat();
            g.setColour(th.bgDeep);
            g.fillRoundedRectangle(crt, 10.0f);
            g.setColour(th.borderLight.withAlpha(0.72f));
            g.drawRoundedRectangle(crt.reduced(0.5f), 10.0f, 1.1f);

            auto in = crt.reduced(12.0f, 8.0f);
            auto duckColArea = in.removeFromRight(92.0f);
            in.removeFromRight(10.0f);

            auto revRow = in.removeFromTop(in.getHeight() * 0.46f);
            in.removeFromTop(6.0f);
            auto delRow = in;

            auto drawLedMeter = [&](juce::Rectangle<float> r, const juce::String& title, float val01, juce::Colour col, const juce::String& extraBadge)
            {
                g.setColour(col.brighter(0.25f));
                g.setFont(makeFont(9.5f, true));
                g.drawText(title, r.removeFromLeft(64.0f).toNearestInt(), juce::Justification::centredLeft);

                if (extraBadge.isNotEmpty())
                {
                    auto badge = r.removeFromRight(68.0f).reduced(2.0f, 2.0f);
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

            drawLedMeter(revRow, voxcraft::i18n::tr(voxcraft::i18n::StrId::spaceRevLabel), revLedSmooth, th.accentSpace, {});
            drawLedMeter(delRow, voxcraft::i18n::tr(voxcraft::i18n::StrId::spaceDelLabel), delLedSmooth, th.accentFx,
                         juce::String(static_cast<int>(std::round(delMs))) + " ms");

            // Twin Independent DUCK GR Columns (REV DUCK & DEL DUCK)
            auto drawDuckCol = [&](juce::Rectangle<float> colR, const char* lbl, float dbVal, juce::Colour col)
            {
                g.setColour(col);
                g.setFont(makeFont(7.8f, true));
                g.drawText(lbl, colR.removeFromBottom(11.0f), juce::Justification::centred);
                g.setColour(th.textMain);
                g.setFont(makeFont(8.0f, true));
                g.drawText("-" + juce::String(dbVal, 1), colR.removeFromTop(11.0f), juce::Justification::centred);

                auto track = colR.withSizeKeepingCentre(13.0f, std::max(8.0f, colR.getHeight() - 3.0f));
                g.setColour(th.bgCard);
                g.fillRoundedRectangle(track, 3.5f);
                const float frac = std::clamp(dbVal / 16.0f, 0.0f, 1.0f);
                if (frac > 0.01f)
                {
                    const float fh = track.getHeight() * frac;
                    g.setColour(col);
                    g.fillRoundedRectangle(track.getX() + 1.5f, track.getBottom() - fh, track.getWidth() - 3.0f, fh, 2.5f);
                }
            };

            drawDuckCol(duckColArea.removeFromLeft(44.0f), "REV DK", sp.getDuckGrDb(),      th.accentSpace);
            duckColArea.removeFromLeft(4.0f);
            drawDuckCol(duckColArea,                     "DEL DK", sp.getDelayDuckGrDb(), th.accentFx);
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

        revBoxBounds = area.removeFromLeft(area.getWidth() / 2 - 4);
        area.removeFromLeft(8);
        delBoxBounds = area;

        auto rIn = revBoxBounds.reduced(8, 6);
        auto rTop = rIn.removeFromTop(36);
        revLbl.setBounds(rTop.removeFromTop(13));
        revBox.setBounds(rTop.removeFromTop(23));
        rIn.removeFromTop(4);
        revToneFader.setBounds(rIn.removeFromBottom(32));
        rIn.removeFromBottom(4);
        const int kwL = (rIn.getWidth() - 8) / 3;
        revMix.setBounds(rIn.getX(), rIn.getY(), kwL, rIn.getHeight());
        revTime.setBounds(rIn.getX() + kwL + 4, rIn.getY(), kwL, rIn.getHeight());
        revDuckKnob.setBounds(rIn.getX() + 2 * (kwL + 4), rIn.getY(), kwL, rIn.getHeight());

        auto dIn = delBoxBounds.reduced(8, 6);
        auto dHdr = dIn.removeFromTop(26);
        delayToggle.setBounds(dHdr.removeFromLeft(82));
        dHdr.removeFromLeft(6);
        syncBox.setBounds(dHdr);
        dIn.removeFromTop(6);
        const int kwR = (dIn.getWidth() - 12) / 4;
        delMix.setBounds(dIn.getX(), dIn.getY(), kwR, dIn.getHeight());
        delFb.setBounds(dIn.getX() + (kwR + 4), dIn.getY(), kwR, dIn.getHeight());
        delTone.setBounds(dIn.getX() + 2 * (kwR + 4), dIn.getY(), kwR, dIn.getHeight());
        delDuckKnob.setBounds(dIn.getX() + 3 * (kwR + 4), dIn.getY(), kwR, dIn.getHeight());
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
    LabeledKnob revMix, revTime, delMix, delFb, delTone, revDuckKnob, delDuckKnob;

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

    void setOnInteract(std::function<void(juce::Component&)> cb)
    {
        fx1Amt.setOnInteract(cb);
        fx2Amt.setOnInteract(cb);
        box1.onChange = [this, cb] { if (cb) cb(box1); };
        box2.onChange = [this, cb] { if (cb) cb(box2); };
        post1.onClick = [this, cb] { if (cb) cb(post1); };
        post2.onClick = [this, cb] { if (cb) cb(post2); };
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

// -------------------- 8. INLINE CRT QUICK SETTINGS VIEW (8 THEMES + 7 LANGS + ENGINE + LUFS + FULL OVERLAY) --------------------
class CrtQuickSettingsView : public juce::Component
{
public:
    CrtQuickSettingsView(VoxCraftAudioProcessor& proc,
                         std::function<void()> onQuickChanged,
                         std::function<void()> onOpenFullOverlay)
        : processor(proc),
          changedCb(std::move(onQuickChanged)),
          fullCb(std::move(onOpenFullOverlay))
    {
        hdrLbl.setFont(makeFont(13.0f, true));
        addAndMakeVisible(hdrLbl);

        themesLbl.setFont(makeFont(10.0f, true));
        addAndMakeVisible(themesLbl);

        for (int i = 0; i < 8; ++i)
        {
            themeSwatches[static_cast<size_t>(i)] = std::make_unique<ThemeSwatchButton>(i, [this](int idx)
            {
                auto s = processor.getPluginSettings().get();
                s.themeIndex = std::clamp(idx, 0, 7);
                setActiveTheme(s.themeIndex);
                processor.applyPluginSettings(s);
                syncFromSettings();
                if (changedCb) changedCb();
            });
            addAndMakeVisible(*themeSwatches[static_cast<size_t>(i)]);
        }

        langLbl.setFont(makeFont(10.0f, true));
        addAndMakeVisible(langLbl);

        static constexpr std::array<const char*, voxcraft::i18n::kNumLanguages> shortLangs {{
            "PT-PT", "PT-BR", "EN", "ES", "FR", "DE", "IT"
        }};
        for (int i = 0; i < voxcraft::i18n::kNumLanguages; ++i)
        {
            auto& btn = langPills[static_cast<size_t>(i)];
            btn.setButtonText(shortLangs[static_cast<size_t>(i)]);
            btn.setClickingTogglesState(false);
            btn.onClick = [this, i]
            {
                auto s = processor.getPluginSettings().get();
                s.uiLanguage = i;
                voxcraft::i18n::setActiveLanguage(i);
                processor.applyPluginSettings(s);
                refreshLocalizedStrings();
                syncFromSettings();
                if (changedCb) changedCb();
            };
            addAndMakeVisible(btn);
        }

        engineBtn.onClick = [this]
        {
            auto& apvts = processor.getAPVTS();
            const int cur = static_cast<int>(std::round(apvts.getRawParameterValue(voxcraft::params::ids::tuneMode)->load()));
            const int nxt = (cur == 0) ? 1 : 0;
            if (auto* p = apvts.getParameter(voxcraft::params::ids::tuneMode))
                p->setValueNotifyingHost(static_cast<float>(nxt));
            processor.syncLatencyImmediate();
            auto s = processor.getPluginSettings().get();
            s.defaultEngineMode = nxt;
            processor.applyPluginSettings(s);
            syncFromSettings();
            if (changedCb) changedCb();
        };
        addAndMakeVisible(engineBtn);

        recMuteBtn.onClick = [this]
        {
            auto& apvts = processor.getAPVTS();
            const int cur = static_cast<int>(std::round(apvts.getRawParameterValue(voxcraft::params::ids::recMuteMode)->load()));
            const int nxt = (cur + 1) % 3;
            if (auto* p = apvts.getParameter(voxcraft::params::ids::recMuteMode))
                p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(nxt)));
            syncFromSettings();
            if (changedCb) changedCb();
        };
        addAndMakeVisible(recMuteBtn);

        lufsBtn.onClick = [this]
        {
            auto s = processor.getPluginSettings().get();
            if      (s.targetLufs <= -15.0f) s.targetLufs = -14.0f;
            else if (s.targetLufs <= -13.0f) s.targetLufs = -12.0f;
            else if (s.targetLufs <= -11.0f) s.targetLufs = -10.0f;
            else                             s.targetLufs = -16.0f;
            processor.applyPluginSettings(s);
            syncFromSettings();
            if (changedCb) changedCb();
        };
        addAndMakeVisible(lufsBtn);

        fullSettingsBtn.onClick = [this]
        {
            if (fullCb) fullCb();
        };
        addAndMakeVisible(fullSettingsBtn);

        refreshLocalizedStrings();
        syncThemeColours();
    }

    void refreshLocalizedStrings()
    {
        hdrLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setTitle), juce::dontSendNotification);
        themesLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setTheme), juce::dontSendNotification);
        langLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setUiLang), juce::dontSendNotification);
        fullSettingsBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::settingsBtn) + " + AI...");

        static constexpr std::array<voxcraft::i18n::StrId, 8> themeIds {
            voxcraft::i18n::StrId::theme0, voxcraft::i18n::StrId::theme1,
            voxcraft::i18n::StrId::theme2, voxcraft::i18n::StrId::theme3,
            voxcraft::i18n::StrId::theme4, voxcraft::i18n::StrId::theme5,
            voxcraft::i18n::StrId::theme6, voxcraft::i18n::StrId::theme7
        };
        for (int i = 0; i < 8; ++i)
            themeSwatches[static_cast<size_t>(i)]->setThemeTitle(voxcraft::i18n::tr(themeIds[static_cast<size_t>(i)]));

        syncFromSettings();
    }

    void syncThemeColours()
    {
        const auto th = currentTheme();
        hdrLbl.setColour(juce::Label::textColourId, th.accentTune.brighter(0.25f));
        themesLbl.setColour(juce::Label::textColourId, th.textMuted);
        langLbl.setColour(juce::Label::textColourId, th.textMuted);
        fullSettingsBtn.setColour(juce::TextButton::buttonColourId, th.accentAI.withAlpha(0.32f));
        fullSettingsBtn.setColour(juce::TextButton::textColourOffId, th.accentAI.brighter(0.35f));
        syncFromSettings();
    }

    void syncFromSettings()
    {
        const auto th = currentTheme();
        const auto s = processor.getPluginSettings().get();
        for (int i = 0; i < 8; ++i)
            themeSwatches[static_cast<size_t>(i)]->setSelected(i == std::clamp(s.themeIndex, 0, 7));

        for (int i = 0; i < voxcraft::i18n::kNumLanguages; ++i)
        {
            const bool active = (i == s.uiLanguage);
            auto& btn = langPills[static_cast<size_t>(i)];
            btn.setToggleState(active, juce::dontSendNotification);
            btn.setColour(juce::TextButton::buttonColourId, active ? th.accentTune.withAlpha(0.32f) : th.bgInput);
            btn.setColour(juce::TextButton::textColourOffId, active ? th.textMain : th.textMuted);
        }

        const int modeIdx = static_cast<int>(std::round(processor.getAPVTS().getRawParameterValue(voxcraft::params::ids::tuneMode)->load()));
        engineBtn.setButtonText(modeIdx == 0 ? "ENGINE: LIVE (~5ms)" : "ENGINE: STUDIO HQ");
        engineBtn.setColour(juce::TextButton::buttonColourId, (modeIdx == 0 ? th.amberWarn : th.accentAI).withAlpha(0.24f));
        engineBtn.setColour(juce::TextButton::textColourOffId, th.textMain);

        const int recIdx = static_cast<int>(std::round(processor.getAPVTS().getRawParameterValue(voxcraft::params::ids::recMuteMode)->load()));
        const auto recStr = (recIdx == 0) ? voxcraft::i18n::tr(voxcraft::i18n::StrId::recMuteOff)
                          : ((recIdx == 1) ? voxcraft::i18n::tr(voxcraft::i18n::StrId::recMuteAuto)
                                           : voxcraft::i18n::tr(voxcraft::i18n::StrId::recMuteLive));
        recMuteBtn.setButtonText(recStr);
        recMuteBtn.setColour(juce::TextButton::buttonColourId, (recIdx == 0 ? th.bgInput : th.danger.withAlpha(0.30f)));
        recMuteBtn.setColour(juce::TextButton::textColourOffId, th.textMain);

        lufsBtn.setButtonText("TARGET: " + juce::String(static_cast<int>(std::round(s.targetLufs))) + " LUFS");
        lufsBtn.setColour(juce::TextButton::buttonColourId, th.accentClean.withAlpha(0.22f));
        lufsBtn.setColour(juce::TextButton::textColourOffId, th.textMain);
    }

    void paint(juce::Graphics& g) override
    {
        drawGlassCard(g, getLocalBounds().toFloat().reduced(8.0f, 4.0f), 12.0f, currentTheme().accentAI, false);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(18, 12);
        auto top = area.removeFromTop(24);
        fullSettingsBtn.setBounds(top.removeFromRight(180));
        top.removeFromRight(8);
        hdrLbl.setBounds(top);
        area.removeFromTop(8);

        themesLbl.setBounds(area.removeFromTop(15));
        area.removeFromTop(4);
        auto swGrid = area.removeFromTop(82);
        const int swW = (swGrid.getWidth() - 18) / 4;
        const int swH = 38;
        for (int i = 0; i < 8; ++i)
        {
            const int r = i / 4;
            const int c = i % 4;
            themeSwatches[static_cast<size_t>(i)]->setBounds(swGrid.getX() + c * (swW + 6),
                                                             swGrid.getY() + r * (swH + 6),
                                                             swW, swH);
        }
        area.removeFromTop(10);

        langLbl.setBounds(area.removeFromTop(15));
        area.removeFromTop(4);
        auto lRow = area.removeFromTop(26);
        const int lw = (lRow.getWidth() - 6 * 5) / 7;
        for (int i = 0; i < voxcraft::i18n::kNumLanguages; ++i)
            langPills[static_cast<size_t>(i)].setBounds(lRow.getX() + i * (lw + 5), lRow.getY(), lw, 26);
        area.removeFromTop(10);

        auto botRow = area.removeFromTop(28);
        const int bw = (botRow.getWidth() - 16) / 3;
        engineBtn.setBounds(botRow.removeFromLeft(bw));
        botRow.removeFromLeft(8);
        recMuteBtn.setBounds(botRow.removeFromLeft(bw));
        botRow.removeFromLeft(8);
        lufsBtn.setBounds(botRow);
    }

private:
    VoxCraftAudioProcessor& processor;
    std::function<void()> changedCb, fullCb;

    juce::Label hdrLbl, themesLbl, langLbl;
    std::array<std::unique_ptr<ThemeSwatchButton>, 8> themeSwatches;
    std::array<juce::TextButton, voxcraft::i18n::kNumLanguages> langPills;
    juce::TextButton engineBtn, recMuteBtn, lufsBtn, fullSettingsBtn;
};

// -------------------- UNIFIED CENTERED MONITOR STAGE (9 SCREENS + INSIDE CRT HUD + PILL STRIP) --------------------
class MonitorStageComponent : public juce::Component,
                              private juce::Timer
{
public:
    MonitorStageComponent(VoxCraftAudioProcessor& proc,
                          std::function<void()> onUndoClicked,
                          std::function<void(const juce::String&)> onAiApplied,
                          std::function<void()> onOpenFullSettings)
        : processor(proc),
          openFullSettingsCb(std::move(onOpenFullSettings)),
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
          voiceAnalyzerView(proc),
          crtSettingsView(proc,
                          [this] { if (onSettingsUpdatedCb) onSettingsUpdatedCb(); },
                          [this] { if (openFullSettingsCb) openFullSettingsCb(); })
    {
        auto& apvts = processor.getAPVTS();

        // Top CRT HUD controls
        hudHomeBtn.onClick = [this] { selectTab(0); };
        addAndMakeVisible(hudHomeBtn);

        hudEngineBtn.onClick = [this]
        {
            const int cur = static_cast<int>(std::round(processor.getAPVTS().getRawParameterValue(voxcraft::params::ids::tuneMode)->load()));
            const int nxt = (cur == 0) ? 1 : 0;
            if (auto* p = processor.getAPVTS().getParameter(voxcraft::params::ids::tuneMode))
                p->setValueNotifyingHost(static_cast<float>(nxt));
            processor.syncLatencyImmediate();
            refreshTopHudStatus();
            if (onControlInteractCb) onControlInteractCb(hudEngineBtn);
        };
        addAndMakeVisible(hudEngineBtn);

        hudRecMuteBtn.onClick = [this]
        {
            const int cur = static_cast<int>(std::round(processor.getAPVTS().getRawParameterValue(voxcraft::params::ids::recMuteMode)->load()));
            const int nxt = (cur + 1) % 3;
            if (auto* p = processor.getAPVTS().getRawParameterValue(voxcraft::params::ids::recMuteMode) ? processor.getAPVTS().getParameter(voxcraft::params::ids::recMuteMode) : nullptr)
                p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(nxt)));
            refreshTopHudStatus();
            if (onControlInteractCb) onControlInteractCb(hudRecMuteBtn);
        };
        addAndMakeVisible(hudRecMuteBtn);

        hudAbBtn.onClick = [this]
        {
            processor.toggleAB();
            refreshTopHudStatus();
            if (onControlInteractCb) onControlInteractCb(hudAbBtn);
        };
        addAndMakeVisible(hudAbBtn);

        hudCopyAbBtn.setButtonText("A>B");
        hudCopyAbBtn.onClick = [this]
        {
            processor.copyActiveToOtherSlot();
            refreshTopHudStatus();
        };
        addAndMakeVisible(hudCopyAbBtn);

        hudSettingsBtn.setButtonText(voxcraft::u8("\xe2\x9a\x99")); // ⚙
        hudSettingsBtn.onClick = [this]
        {
            selectTab(activeTab == 8 ? 0 : 8);
        };
        addAndMakeVisible(hudSettingsBtn);

        // Wire interaction propagation across all DSP decks -> VoxBot magic lightning bolts
        auto deckInteract = [this](juce::Component& comp)
        {
            if (onControlInteractCb)
                onControlInteractCb(comp);
        };
        tuneDeck.setOnInteract(deckInteract);
        cleanupDeck.setOnInteract(deckInteract);
        toneDeck.setOnInteract(deckInteract);
        dynamicsDeck.setOnInteract(deckInteract);
        spaceDeck.setOnInteract(deckInteract);
        fxDeck.setOnInteract(deckInteract);

        addChildComponent(homeAiView);
        addChildComponent(tuneDeck);
        addChildComponent(cleanupDeck);
        addChildComponent(toneDeck);
        addChildComponent(dynamicsDeck);
        addChildComponent(spaceDeck);
        addChildComponent(fxDeck);
        addChildComponent(voiceAnalyzerView);
        addChildComponent(crtSettingsView);

        struct TabDef
        {
            voxcraft::i18n::StrId strId;
            const char* powerPid;
        };
        static constexpr std::array<TabDef, 8> defs {{
            { voxcraft::i18n::StrId::tabHome,     nullptr },
            { voxcraft::i18n::StrId::tabTune,     voxcraft::params::ids::tuneOn },
            { voxcraft::i18n::StrId::tabCleanup,  voxcraft::params::ids::cleanupOn },
            { voxcraft::i18n::StrId::tabTone,     voxcraft::params::ids::toneOn },
            { voxcraft::i18n::StrId::tabDyn,      voxcraft::params::ids::dynamicsOn },
            { voxcraft::i18n::StrId::tabSpace,    voxcraft::params::ids::spaceOn },
            { voxcraft::i18n::StrId::tabFx,       voxcraft::params::ids::fxOn },
            { voxcraft::i18n::StrId::tabVoice,    nullptr }
        }};

        for (size_t i = 0; i < defs.size(); ++i)
        {
            const int idx = static_cast<int>(i);
            const char* pid = defs[i].powerPid;
            auto pill = std::make_unique<MonitorTabPill>(
                voxcraft::i18n::tr(defs[i].strId),
                tabAccent(idx),
                pid != nullptr,
                [this, idx] { selectTab(idx); },
                [this, pid, idx]
                {
                    if (pid == nullptr) return;
                    if (auto* p = processor.getAPVTS().getParameter(pid))
                    {
                        const bool currentlyOn = processor.getAPVTS().getRawParameterValue(pid)->load() >= 0.5f;
                        p->setValueNotifyingHost(currentlyOn ? 0.0f : 1.0f);
                        refreshPowerStates();
                    }
                    selectTab(idx);
                });
            addAndMakeVisible(*pill);
            tabPills.push_back(std::move(pill));
        }

        juce::ignoreUnused(apvts);
        selectTab(0);
        syncThemeColours();
        refreshLocalizedStrings();
        startTimerHz(20);
    }

    ~MonitorStageComponent() override
    {
        stopTimer();
    }

    void setOnTabChanged(std::function<void(int)> cb)              { onTabChangedCb = std::move(cb); }
    void setOnControlInteract(std::function<void(juce::Component&)> cb) { onControlInteractCb = std::move(cb); }
    void setOnSettingsUpdated(std::function<void()> cb)            { onSettingsUpdatedCb = std::move(cb); }

    int getActiveTab() const noexcept { return activeTab; }

    void selectTab(int idx)
    {
        activeTab = std::clamp(idx, 0, 8);
        homeAiView.setVisible(activeTab == 0);
        tuneDeck.setVisible(activeTab == 1);
        cleanupDeck.setVisible(activeTab == 2);
        toneDeck.setVisible(activeTab == 3);
        dynamicsDeck.setVisible(activeTab == 4);
        spaceDeck.setVisible(activeTab == 5);
        fxDeck.setVisible(activeTab == 6);
        voiceAnalyzerView.setVisible(activeTab == 7);
        crtSettingsView.setVisible(activeTab == 8);

        if (activeTab == 8)
            crtSettingsView.syncFromSettings();

        for (size_t i = 0; i < tabPills.size(); ++i)
            tabPills[i]->setActiveTab(static_cast<int>(i) == activeTab);

        refreshTopHudStatus();
        resized();
        repaint();
        if (onTabChangedCb) onTabChangedCb(activeTab);
    }

    void triggerPresetSplash(const juce::String& name)
    {
        homeAiView.triggerPresetSplash(name);
    }

    void setTalkStatusMessage(const juce::String& msg, const juce::String& prefill = {})
    {
        homeAiView.setTalkStatusMessage(msg, prefill);
    }

    void submitPrompt(const juce::String& prompt)
    {
        selectTab(0);
        homeAiView.submitPrompt(prompt);
    }

    void flashAutoKeyApplied()
    {
        tuneDeck.flashAutoKeyApplied();
    }

    void setSampleRate(double sr)
    {
        toneDeck.setSampleRate(sr);
    }

    void refreshLocalizedStrings()
    {
        static constexpr std::array<voxcraft::i18n::StrId, 8> tabIds {{
            voxcraft::i18n::StrId::tabHome,     voxcraft::i18n::StrId::tabTune,
            voxcraft::i18n::StrId::tabCleanup,  voxcraft::i18n::StrId::tabTone,
            voxcraft::i18n::StrId::tabDyn,      voxcraft::i18n::StrId::tabSpace,
            voxcraft::i18n::StrId::tabFx,       voxcraft::i18n::StrId::tabVoice
        }};
        for (size_t i = 0; i < tabIds.size() && i < tabPills.size(); ++i)
            tabPills[i]->setTitleText(voxcraft::i18n::tr(tabIds[i]));

        hudHomeBtn.setButtonText("< " + voxcraft::i18n::tr(voxcraft::i18n::StrId::tabHome));
        hudSettingsBtn.setTooltip(voxcraft::i18n::tr(voxcraft::i18n::StrId::settingsBtn));

        homeAiView.refreshLocalizedStrings();
        tuneDeck.refreshLocalizedStrings();
        cleanupDeck.refreshLocalizedStrings();
        toneDeck.refreshLocalizedStrings();
        dynamicsDeck.refreshLocalizedStrings();
        spaceDeck.refreshLocalizedStrings();
        fxDeck.refreshLocalizedStrings();
        voiceAnalyzerView.refreshLocalizedStrings();
        crtSettingsView.refreshLocalizedStrings();
        refreshTopHudStatus();
    }

    void syncThemeColours()
    {
        for (size_t i = 0; i < tabPills.size(); ++i)
            tabPills[i]->setAccentColour(tabAccent(static_cast<int>(i)));

        homeAiView.syncThemeColours();
        tuneDeck.syncThemeColours();
        cleanupDeck.syncThemeColours();
        toneDeck.syncThemeColours();
        dynamicsDeck.syncThemeColours();
        spaceDeck.syncThemeColours();
        fxDeck.syncThemeColours();
        voiceAnalyzerView.syncThemeColours();
        crtSettingsView.syncThemeColours();
        refreshTopHudStatus();
        repaint();
    }

    void refreshTopHudStatus()
    {
        const auto th = currentTheme();
        auto& apvts = processor.getAPVTS();

        hudHomeBtn.setColour(juce::TextButton::buttonColourId, activeTab == 0 ? th.accentAI.withAlpha(0.32f) : th.bgInput);
        hudHomeBtn.setColour(juce::TextButton::textColourOffId, activeTab == 0 ? th.textMain : th.textMuted);

        const int modeIdx = static_cast<int>(std::round(apvts.getRawParameterValue(voxcraft::params::ids::tuneMode)->load()));
        const float latMs = processor.getCurrentLatencyMs();
        hudEngineBtn.setButtonText((modeIdx == 0 ? "LIVE " : "STUDIO ") + juce::String(latMs, 1) + " ms");
        hudEngineBtn.setColour(juce::TextButton::buttonColourId, (modeIdx == 0 ? th.amberWarn : th.accentAI).withAlpha(0.24f));
        hudEngineBtn.setColour(juce::TextButton::textColourOffId, (modeIdx == 0 ? th.amberWarn : th.accentAI).brighter(0.32f));

        const int recIdx = static_cast<int>(std::round(apvts.getRawParameterValue(voxcraft::params::ids::recMuteMode)->load()));
        const bool silencing = processor.getVocalChain().isRecMuteCurrentlySilencing();
        const juce::String recLabel = (recIdx == 0) ? voxcraft::i18n::tr(voxcraft::i18n::StrId::recMuteOff)
                                    : ((recIdx == 1) ? voxcraft::i18n::tr(voxcraft::i18n::StrId::recMuteAuto)
                                                     : voxcraft::i18n::tr(voxcraft::i18n::StrId::recMuteLive));
        hudRecMuteBtn.setButtonText(recLabel);
        hudRecMuteBtn.setTooltip(voxcraft::i18n::tr(voxcraft::i18n::StrId::recMuteTooltip));
        hudRecMuteBtn.setColour(juce::TextButton::buttonColourId,
                                silencing ? th.danger.withAlpha(0.75f)
                                          : (recIdx == 0 ? th.bgInput : th.amberWarn.withAlpha(0.24f)));
        hudRecMuteBtn.setColour(juce::TextButton::textColourOffId,
                                silencing ? juce::Colours::white : (recIdx == 0 ? th.textMuted : th.amberWarn.brighter(0.3f)));

        const bool slotB = processor.isSlotBActive();
        hudAbBtn.setButtonText(slotB ? "SLOT B" : "SLOT A");
        hudAbBtn.setColour(juce::TextButton::buttonColourId, (slotB ? th.accentFx : th.accentTune).withAlpha(0.26f));
        hudAbBtn.setColour(juce::TextButton::textColourOffId, th.textMain);

        hudCopyAbBtn.setColour(juce::TextButton::buttonColourId, th.bgInput);
        hudCopyAbBtn.setColour(juce::TextButton::textColourOffId, th.textMuted);

        hudSettingsBtn.setColour(juce::TextButton::buttonColourId, activeTab == 8 ? th.accentTune.withAlpha(0.38f) : th.bgInput);
        hudSettingsBtn.setColour(juce::TextButton::textColourOffId, activeTab == 8 ? th.textMain : th.textMuted);
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        if (! topHudBounds.isEmpty())
        {
            g.setColour(th.bgDeep.withAlpha(0.72f));
            g.fillRoundedRectangle(topHudBounds.toFloat(), 8.0f);
            g.setColour(th.border.withAlpha(0.6f));
            g.drawRoundedRectangle(topHudBounds.toFloat(), 8.0f, 0.9f);

            // Live LUFS badge inside Top HUD
            const auto rep = processor.getVocalChain().getAutoGainReport();
            const juce::String lufsTxt = rep.hasValidMeasurement
                ? (juce::String(rep.rawLufs, 1) + " LUFS")
                : ("TGT " + juce::String(static_cast<int>(std::round(processor.getPluginSettings().get().targetLufs))) + " LUFS");
            g.setColour(rep.hasValidMeasurement ? th.accentClean.brighter(0.2f) : th.textDim);
            g.setFont(makeFont(8.8f, true));
            g.drawText(lufsTxt, lufsBadgeBounds, juce::Justification::centred, false);
        }
    }

    void resized() override
    {
        auto b = getLocalBounds();
        topHudBounds = b.removeFromTop(26);
        auto hud = topHudBounds.reduced(4, 2);
        hudHomeBtn.setBounds(hud.removeFromLeft(78));
        hud.removeFromLeft(5);
        hudEngineBtn.setBounds(hud.removeFromLeft(116));
        hud.removeFromLeft(5);
        hudRecMuteBtn.setBounds(hud.removeFromLeft(112));

        hudSettingsBtn.setBounds(hud.removeFromRight(28));
        hud.removeFromRight(4);
        hudCopyAbBtn.setBounds(hud.removeFromRight(36));
        hud.removeFromRight(3);
        hudAbBtn.setBounds(hud.removeFromRight(62));
        hud.removeFromRight(5);
        lufsBadgeBounds = hud.removeFromRight(std::min(90, std::max(56, hud.getWidth())));

        b.removeFromTop(4);

        auto tabBar = b.removeFromBottom(30);
        const int count = static_cast<int>(tabPills.size());
        const int gap = 4;
        const int tw = (tabBar.getWidth() - (count - 1) * gap) / count;
        for (int i = 0; i < count; ++i)
            tabPills[static_cast<size_t>(i)]->setBounds(tabBar.getX() + i * (tw + gap), tabBar.getY(), tw, tabBar.getHeight());

        b.removeFromBottom(5);

        homeAiView.setBounds(b);
        tuneDeck.setBounds(b);
        cleanupDeck.setBounds(b);
        toneDeck.setBounds(b);
        dynamicsDeck.setBounds(b);
        spaceDeck.setBounds(b);
        fxDeck.setBounds(b);
        voiceAnalyzerView.setBounds(b);
        crtSettingsView.setBounds(b);
    }

private:
    static juce::Colour tabAccent(int idx)
    {
        const auto th = currentTheme();
        switch (idx)
        {
            case 0: return th.accentAI;
            case 1: return th.accentTune;
            case 2: return th.accentClean;
            case 3: return th.accentTone;
            case 4: return th.accentDyn;
            case 5: return th.accentSpace;
            case 6: return th.accentFx;
            default: return th.amberWarn;
        }
    }

    void refreshPowerStates()
    {
        static constexpr std::array<const char*, 8> powerIds {{
            nullptr,
            voxcraft::params::ids::tuneOn,
            voxcraft::params::ids::cleanupOn,
            voxcraft::params::ids::toneOn,
            voxcraft::params::ids::dynamicsOn,
            voxcraft::params::ids::spaceOn,
            voxcraft::params::ids::fxOn,
            nullptr
        }};
        const auto& apvts = processor.getAPVTS();
        for (size_t i = 0; i < tabPills.size(); ++i)
        {
            if (powerIds[i] != nullptr)
                tabPills[i]->setModuleEnabled(apvts.getRawParameterValue(powerIds[i])->load() >= 0.5f);
        }
    }

    void timerCallback() override
    {
        refreshPowerStates();
        refreshTopHudStatus();

        if (activeTab == 1)      tuneDeck.updateLiveVisuals();
        else if (activeTab == 2) cleanupDeck.repaint();
        else if (activeTab == 4) dynamicsDeck.updateLiveVisuals();
        else if (activeTab == 5) spaceDeck.updateLiveVisuals();
        else if (activeTab == 6) fxDeck.advanceAnim(processor.getPluginSettings().get().animationQuality);
        else if (activeTab == 8) crtSettingsView.syncFromSettings();
    }

    VoxCraftAudioProcessor& processor;
    std::function<void()> openFullSettingsCb, onSettingsUpdatedCb;
    std::function<void(int)> onTabChangedCb;
    std::function<void(juce::Component&)> onControlInteractCb;

    juce::Rectangle<int> topHudBounds, lufsBadgeBounds;
    juce::TextButton hudHomeBtn, hudEngineBtn, hudRecMuteBtn, hudAbBtn, hudCopyAbBtn, hudSettingsBtn;

    HomeAiStageView homeAiView;
    TuneDeck tuneDeck;
    CleanupDeck cleanupDeck;
    ToneDeck toneDeck;
    DynamicsDeck dynamicsDeck;
    SpaceDeck spaceDeck;
    FxDeck fxDeck;
    VoiceAnalyzerView voiceAnalyzerView;
    CrtQuickSettingsView crtSettingsView;

    std::vector<std::unique_ptr<MonitorTabPill>> tabPills;
    int activeTab = 0;
};

} // namespace voxcraft::ui
