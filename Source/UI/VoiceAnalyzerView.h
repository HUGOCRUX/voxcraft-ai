#pragma once

#include "VoxCraftLookAndFeel.h"
#include "../PluginProcessor.h"
#include "../Settings/Localization.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace voxcraft::ui
{

// CRT Voice DNA Scanner + Post-Recording EBU R128 Auto-Gain Stage
// Voice DNA NEVER overwrites Tune Key automatically; user can apply suggested key manually or use Tune AUTO-KEY (5s).
class VoiceAnalyzerView : public juce::Component,
                          private juce::Timer
{
public:
    explicit VoiceAnalyzerView(VoxCraftAudioProcessor& proc)
        : processor(proc)
    {
        scanBtn.onClick = [this]
        {
            const auto st = processor.getVocalAnalyzer().getScanState();
            if (st == voxcraft::ai::ScanState::Scanning)
            {
                processor.getVocalAnalyzer().finishScanNow();
            }
            else
            {
                const float dur = processor.getPluginSettings().get().voiceScanDurationSec;
                processor.getVocalAnalyzer().startGuidedScan(dur);
                autoCalibratedHint = false;
            }
            refreshButtons();
            repaint();
        };
        addAndMakeVisible(scanBtn);

        applyKeyBtn.onClick = [this]
        {
            const auto prof = processor.getVocalAnalyzer().getProfile();
            if (prof.hasSignal)
            {
                processor.applyDetectedKeyToTune();
                manualKeyAppliedFlash = 1.6f;
                repaint();
            }
        };
        addAndMakeVisible(applyKeyBtn);

        autoGainBtn.onClick = [this]
        {
            if ((processor.getVocalChain().getAutoGainState() == voxcraft::dsp::AutoGainScanState::Measuring))
            {
                processor.finalizeAutoGainCalibration();
            }
            else
            {
                processor.startAutoGainCalibration();
            }
            refreshButtons();
            repaint();
        };
        addAndMakeVisible(autoGainBtn);

        resetGainBtn.onClick = [this]
        {
            processor.resetAutoGainCalibration();
            refreshButtons();
            repaint();
        };
        addAndMakeVisible(resetGainBtn);

        refreshLocalizedStrings();
        syncThemeColours();
        startTimerHz(24);
    }

    ~VoiceAnalyzerView() override
    {
        stopTimer();
    }

    void refreshLocalizedStrings()
    {
        refreshButtons();
        repaint();
    }

    void syncThemeColours()
    {
        const auto th = currentTheme();
        scanBtn.setColour(juce::TextButton::buttonColourId, th.accentTune.withAlpha(0.28f));
        scanBtn.setColour(juce::TextButton::textColourOffId, th.accentTune.brighter(0.35f));
        applyKeyBtn.setColour(juce::TextButton::buttonColourId, th.accentAI.withAlpha(0.26f));
        applyKeyBtn.setColour(juce::TextButton::textColourOffId, th.accentAI.brighter(0.35f));
        autoGainBtn.setColour(juce::TextButton::buttonColourId, th.accentClean.withAlpha(0.28f));
        autoGainBtn.setColour(juce::TextButton::textColourOffId, th.accentClean.brighter(0.35f));
        resetGainBtn.setColour(juce::TextButton::buttonColourId, th.bgElevated);
        resetGainBtn.setColour(juce::TextButton::textColourOffId, th.textMuted);
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto b = getLocalBounds().toFloat().reduced(8.0f, 4.0f);

        auto topCard = b.removeFromTop(b.getHeight() * 0.57f);
        b.removeFromTop(8.0f);
        auto botCard = b;

        drawGlassCard(g, topCard, 12.0f, th.accentTune, false);
        drawGlassCard(g, botCard, 12.0f, th.accentClean, false);

        const auto prof = processor.getVocalAnalyzer().getProfile();
        const auto scanState = processor.getVocalAnalyzer().getScanState();

        // ---- TOP CARD: VOICE DNA TIMBRE & RANGE ----
        auto tIn = topCard.reduced(14.0f, 10.0f);
        auto tHdr = tIn.removeFromTop(22.0f);
        g.setColour(th.accentTune.brighter(0.25f));
        g.setFont(makeFont(12.2f, true));
        g.drawText(voxcraft::i18n::tr(voxcraft::i18n::StrId::dnaTitle),
                   tHdr.removeFromLeft(tHdr.getWidth() * 0.65f).toNearestInt(), juce::Justification::centredLeft);

        if (scanState == voxcraft::ai::ScanState::Scanning)
        {
            g.setColour(th.amberWarn);
            g.setFont(makeFont(10.0f, true));
            g.drawText(juce::String(prof.analyzedSeconds, 1) + " / " + juce::String(prof.scanTargetSeconds, 0) + " s",
                       tHdr.toNearestInt(), juce::Justification::centredRight);
        }
        else if (prof.hasSignal)
        {
            g.setColour(th.accentClean.brighter(0.2f));
            g.setFont(makeFont(10.0f, true));
            g.drawText(prof.registerLabel + "  (" + prof.rangeLabel + ")",
                       tHdr.toNearestInt(), juce::Justification::centredRight);
        }

        tIn.removeFromTop(4.0f);
        // Reserve space for action buttons row at bottom of top card
        tIn.removeFromBottom(32.0f);

        // Progress bar during scan
        if (scanState == voxcraft::ai::ScanState::Scanning)
        {
            auto bar = tIn.removeFromTop(10.0f).reduced(2.0f, 1.0f);
            g.setColour(th.bgDeep);
            g.fillRoundedRectangle(bar, 4.0f);
            g.setColour(th.amberWarn);
            g.fillRoundedRectangle(bar.withWidth(bar.getWidth() * std::clamp(prof.scanProgress01, 0.0f, 1.0f)), 4.0f);
            tIn.removeFromTop(6.0f);
        }

        // Telemetry metric pills (2 rows x 3 columns)
        const int cols = 3;
        const float gap = 6.0f;
        const float cw = (tIn.getWidth() - gap * (cols - 1)) / cols;
        const float ch = std::max(28.0f, (tIn.getHeight() - gap) * 0.5f);

        auto drawMetric = [&](int idx, const juce::String& title, const juce::String& val, juce::Colour accent)
        {
            const int r = idx / cols;
            const int c = idx % cols;
            auto box = juce::Rectangle<float>(tIn.getX() + c * (cw + gap), tIn.getY() + r * (ch + gap), cw, ch);
            g.setColour(th.bgInput.withAlpha(0.82f));
            g.fillRoundedRectangle(box, 7.5f);
            g.setColour(th.border.withAlpha(0.75f));
            g.drawRoundedRectangle(box, 7.5f, 0.9f);

            auto bi = box.reduced(8.0f, 3.0f);
            g.setColour(th.textDim);
            g.setFont(makeFont(8.4f, true));
            g.drawText(title, bi.removeFromTop(11.0f).toNearestInt(), juce::Justification::centredLeft, true);

            g.setColour(accent);
            g.setFont(makeFont(10.6f, true));
            g.drawText(val, bi.toNearestInt(), juce::Justification::centredLeft, true);
        };

        const auto& keyNames = voxcraft::params::keyChoices();
        const juce::String sugKeyStr = prof.hasSignal
            ? (juce::String(keyNames[static_cast<size_t>(std::clamp(prof.detectedKey, 0, 11))])
               + (prof.detectedScale == 1 ? " Maj" : " Min")
               + " (" + juce::String(static_cast<int>(std::round(prof.keyConfidence * 100.0f))) + "%)")
            : "--";

        drawMetric(0, "VOCAL REGISTER", prof.hasSignal ? (prof.registerLabel + " " + prof.rangeLabel) : "Waiting audio...", th.textMain);
        drawMetric(1, "STABILITY / VIB", prof.hasSignal
                                              ? (juce::String(static_cast<int>(std::round(prof.pitchStabilityPct))) + "%  /  "
                                                 + juce::String(static_cast<int>(std::round(prof.vibratoDepthCents))) + " ct")
                                              : "--", th.accentTune);
        drawMetric(2, "SUGGESTED KEY (MANUAL)", sugKeyStr, manualKeyAppliedFlash > 0.0f ? th.accentClean : th.accentAI);

        drawMetric(3, "SIBILANCE PEAK", prof.hasSignal
                                             ? (juce::String(static_cast<int>(std::round(prof.sibilancePeakHz))) + " Hz ("
                                                + juce::String(prof.sibilanceDb, 1) + " dB)")
                                             : "--", th.accentFx);
        drawMetric(4, "TONAL RESONANCE", prof.hasSignal
                                              ? ("Mud " + juce::String(prof.mudDb, 1) + " | Nasal " + juce::String(prof.nasalDb, 1))
                                              : "--", th.accentTone);
        drawMetric(5, "NOISE FLOOR / SNR", prof.hasSignal
                                                ? (juce::String(prof.noiseFloorDb, 0) + " dBFS | " + juce::String(prof.snrDb, 0) + " dB")
                                                : "--", th.accentClean);

        // ---- BOTTOM CARD: POST-RECORDING TRUE EBU R128 AUTO-GAIN ----
        auto bIn = botCard.reduced(14.0f, 10.0f);
        auto bHdr = bIn.removeFromTop(22.0f);
        g.setColour(th.accentClean.brighter(0.25f));
        g.setFont(makeFont(12.0f, true));
        g.drawText(voxcraft::i18n::tr(voxcraft::i18n::StrId::agTitle),
                   bHdr.removeFromLeft(bHdr.getWidth() * 0.65f).toNearestInt(), juce::Justification::centredLeft);

        const auto rep = processor.getVocalChain().getAutoGainReport();
        const bool isCal = (processor.getVocalChain().getAutoGainState() == voxcraft::dsp::AutoGainScanState::Measuring);
        const juce::String statusBadge = isCal
            ? "CALIBRATING... PLAY FULL VOCAL PASS"
            : (rep.hasValidMeasurement
                ? ("EBU R128 ACTIVE (" + juce::String(rep.measuredSec, 1) + "s)")
                : "READY FOR POST-REC PASS");
        g.setColour(isCal ? th.amberWarn : (rep.hasValidMeasurement ? th.accentClean : th.textMuted));
        g.setFont(makeFont(9.5f, true));
        g.drawText(statusBadge, bHdr.toNearestInt(), juce::Justification::centredRight);

        bIn.removeFromTop(4.0f);
        bIn.removeFromBottom(30.0f);

        const float bw = (bIn.getWidth() - gap * 2.0f) / 3.0f;
        auto drawAgBox = [&](int col, const juce::String& lbl, const juce::String& val, juce::Colour colAccent)
        {
            auto box = juce::Rectangle<float>(bIn.getX() + col * (bw + gap), bIn.getY(), bw, bIn.getHeight());
            g.setColour(th.bgInput.withAlpha(0.82f));
            g.fillRoundedRectangle(box, 7.5f);
            g.setColour(th.border.withAlpha(0.75f));
            g.drawRoundedRectangle(box, 7.5f, 0.9f);
            auto bi = box.reduced(8.0f, 4.0f);
            g.setColour(th.textDim);
            g.setFont(makeFont(8.4f, true));
            g.drawText(lbl, bi.removeFromTop(11.0f).toNearestInt(), juce::Justification::centredLeft, true);
            g.setColour(colAccent);
            g.setFont(makeFont(10.8f, true));
            g.drawText(val, bi.toNearestInt(), juce::Justification::centredLeft, true);
        };

        const float targetLufs = processor.getPluginSettings().get().targetLufs;
        drawAgBox(0, "MEASURED INPUT LUFS",
                  rep.hasValidMeasurement ? (juce::String(rep.rawLufs, 1) + " LUFS -> " + juce::String(targetLufs, 0)) : "--",
                  th.accentTune);
        drawAgBox(1, "APPLIED IN / OUT TRIM",
                  rep.hasValidMeasurement
                      ? ((rep.appliedInTrimDb >= 0 ? "+" : "") + juce::String(rep.appliedInTrimDb, 1) + " / "
                         + (rep.appliedOutTrimDb >= 0 ? "+" : "") + juce::String(rep.appliedOutTrimDb, 1) + " dB")
                      : "0.0 / 0.0 dB",
                  th.accentClean);
        const float avgGrDb = processor.getVocalChain().getDynamicsModule().getAverageTotalGrDb();
        drawAgBox(2, "HEADROOM / TRUE PEAK",
                  rep.hasValidMeasurement
                      ? ("Pk " + juce::String(rep.postPeakDb, 1) + " dBFS (GR " + juce::String(avgGrDb, 1) + " dB)")
                      : juce::String(processor.getPluginSettings().get().truePeakCeilingDb, 1) + " dBTP Safe",
                  th.amberWarn);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced(8, 4);
        auto topCard = b.removeFromTop(static_cast<int>(b.getHeight() * 0.57f)).reduced(14, 10);
        b.removeFromTop(8);
        auto botCard = b.reduced(14, 10);

        auto tBtns = topCard.removeFromBottom(26);
        const int keyW = std::min(190, (tBtns.getWidth() - 10) / 2);
        applyKeyBtn.setBounds(tBtns.removeFromRight(keyW));
        tBtns.removeFromRight(8);
        scanBtn.setBounds(tBtns);

        auto bBtns = botCard.removeFromBottom(26);
        resetGainBtn.setBounds(bBtns.removeFromRight(124));
        bBtns.removeFromRight(8);
        autoGainBtn.setBounds(bBtns);
    }

private:
    void refreshButtons()
    {
        const auto st = processor.getVocalAnalyzer().getScanState();
        const auto prof = processor.getVocalAnalyzer().getProfile();

        if (st == voxcraft::ai::ScanState::Scanning)
            scanBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::dnaFinishBtn));
        else
            scanBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::dnaStartBtn));

        if (manualKeyAppliedFlash > 0.0f)
        {
            applyKeyBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::autoKeyDone));
        }
        else if (prof.hasSignal)
        {
            const auto& keys = voxcraft::params::keyChoices();
            const juce::String kName = juce::String(keys[static_cast<size_t>(std::clamp(prof.detectedKey, 0, 11))])
                + (prof.detectedScale == 1 ? " Maj" : " Min");
            applyKeyBtn.setButtonText("APPLY " + kName);
        }
        else
        {
            applyKeyBtn.setButtonText("APPLY DETECTED KEY");
        }
        applyKeyBtn.setEnabled(prof.hasSignal);

        if ((processor.getVocalChain().getAutoGainState() == voxcraft::dsp::AutoGainScanState::Measuring))
            autoGainBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::agFinishBtn));
        else
            autoGainBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::agAnalyzeBtn));

        resetGainBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::agResetBtn));
    }

    void timerCallback() override
    {
        if (manualKeyAppliedFlash > 0.0f)
            manualKeyAppliedFlash = std::max(0.0f, manualKeyAppliedFlash - (1.0f / 24.0f));
        refreshButtons();
        repaint();
    }

    VoxCraftAudioProcessor& processor;
    juce::TextButton scanBtn, applyKeyBtn, autoGainBtn, resetGainBtn;
    bool autoCalibratedHint = false;
    float manualKeyAppliedFlash = 0.0f;
};

} // namespace voxcraft::ui
