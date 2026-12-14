#pragma once

#include "VoxCraftLookAndFeel.h"
#include "../PluginProcessor.h"
#include "../Settings/Localization.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>

namespace voxcraft::ui
{

// Dedicated Voice DNA + Post-Recording Full-Track Auto-Gain Calibrator screen
class VoiceAnalyzerView : public juce::Component,
                          private juce::Timer
{
public:
    explicit VoiceAnalyzerView(VoxCraftAudioProcessor& proc)
        : processor(proc)
    {
        // --- Voice DNA Buttons ---
        startScanBtn.onClick = [this]
        {
            auto& an = processor.getVocalAnalyzer();
            if (an.getScanState() == voxcraft::ai::ScanState::Scanning)
            {
                if (! an.finishScanNow())
                    an.cancelGuidedScan();
                else if (processor.getPluginSettings().get().autoApplyDetectedKey)
                    processor.applyDetectedKeyToTune();
            }
            else
            {
                const float dur = processor.getPluginSettings().get().voiceScanDurationSec;
                processor.getVocalChain().resetPitchHistory();
                an.startGuidedScan(dur);
            }
            refreshControls();
        };
        addAndMakeVisible(startScanBtn);

        applyKeyBtn.onClick = [this]
        {
            processor.applyDetectedKeyToTune();
            refreshControls();
        };
        addAndMakeVisible(applyKeyBtn);

        resetScanBtn.onClick = [this]
        {
            processor.getVocalAnalyzer().reset();
            processor.getVocalChain().resetPitchHistory();
            refreshControls();
        };
        addAndMakeVisible(resetScanBtn);

        // --- Post-Recording Auto-Gain Calibrator Buttons ---
        agScanBtn.onClick = [this]
        {
            const auto st = processor.getVocalChain().getAutoGainState();
            if (st == voxcraft::dsp::AutoGainScanState::Measuring)
                processor.finalizeAutoGainCalibration();
            else
                processor.startAutoGainCalibration();
            refreshControls();
        };
        addAndMakeVisible(agScanBtn);

        agApplyBtn.onClick = [this]
        {
            const auto st = processor.getVocalChain().getAutoGainState();
            if (st == voxcraft::dsp::AutoGainScanState::Measuring)
                processor.finalizeAutoGainCalibration();
            else if (auto* p = processor.getAPVTS().getParameter(voxcraft::params::ids::autoGain))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost(1.0f);
                p->endChangeGesture();
            }
            refreshControls();
        };
        addAndMakeVisible(agApplyBtn);

        agResetBtn.onClick = [this]
        {
            processor.resetAutoGainCalibration();
            refreshControls();
        };
        addAndMakeVisible(agResetBtn);

        refreshLocalizedStrings();
        startTimerHz(20);
    }

    ~VoiceAnalyzerView() override { stopTimer(); }

    void refreshLocalizedStrings()
    {
        refreshControls();
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        auto area = getLocalBounds().reduced(10, 6).toFloat();

        auto topCard = area.removeFromTop(area.getHeight() * 0.56f);
        area.removeFromTop(8.0f);
        auto botCard = area;

        drawGlassCard(g, topCard, 12.0f, th.accentTune, false);
        drawGlassCard(g, botCard, 12.0f, th.accentAI, false);

        const auto prof = processor.getVocalAnalyzer().getProfile();
        const auto agRep = processor.getVocalChain().getAutoGainReport();

        // ==================== TOP CARD: VOICE DNA ====================
        auto tIn = topCard.reduced(12.0f, 8.0f);
        auto tHdr = tIn.removeFromTop(26.0f);
        g.setColour(th.accentTune);
        g.setFont(makeFont(12.2f, true));
        g.drawText(voxcraft::i18n::tr(voxcraft::i18n::StrId::dnaTitle), tHdr.removeFromLeft(280.0f), juce::Justification::left);

        tIn.removeFromTop(6.0f);

        // 10-Band Voice DNA Fingerprint Bars (Left half)
        auto leftDna = tIn.removeFromLeft(tIn.getWidth() * 0.48f);
        tIn.removeFromLeft(10.0f);
        auto rightStats = tIn;

        g.setColour(th.bgInput);
        g.fillRoundedRectangle(leftDna, 9.0f);
        g.setColour(th.border);
        g.drawRoundedRectangle(leftDna, 9.0f, 1.0f);

        auto dnaPlot = leftDna.reduced(8.0f, 6.0f);
        g.setColour(th.textMuted);
        g.setFont(makeFont(9.2f, true));
        g.drawText(voxcraft::i18n::tr(voxcraft::i18n::StrId::dnaSpectralProfile), dnaPlot.removeFromTop(14.0f), juce::Justification::left);
        dnaPlot.removeFromTop(4.0f);

        static constexpr std::array<const char*, 10> bNames { "Sub", "Chest", "Mud", "L-Mid", "Nasal", "Mid", "Pres", "Harsh", "Sib", "Air" };
        auto lblRow = dnaPlot.removeFromBottom(13.0f);
        const float bw = dnaPlot.getWidth() / 10.0f;
        for (int i = 0; i < 10; ++i)
        {
            const float val01 = prof.hasSignal ? prof.dnaBands01[static_cast<size_t>(i)] : 0.14f;
            const float bh = dnaPlot.getHeight() * val01;
            juce::Rectangle<float> bar(dnaPlot.getX() + static_cast<float>(i) * bw + 3.0f,
                                       dnaPlot.getBottom() - bh, bw - 6.0f, bh);

            const bool problem = (i == 2 && prof.mudDb > 2.8f) || (i == 4 && prof.nasalDb > 2.2f)
                              || (i == 7 && prof.harshDb > 1.8f) || (i == 8 && prof.sibilanceDb > -4.5f);
            const auto barCol = ! prof.hasSignal ? th.textDim.withAlpha(0.35f)
                              : (problem ? th.amberWarn : th.accentTune);
            g.setColour(barCol.withAlpha(0.24f));
            g.fillRoundedRectangle(bar.expanded(1.0f, 0.0f), 4.0f);
            g.setColour(barCol.withAlpha(0.90f));
            g.fillRoundedRectangle(bar, 3.5f);

            g.setColour(problem ? th.amberWarn : th.textDim);
            g.setFont(makeFont(8.2f, problem));
            g.drawText(bNames[static_cast<size_t>(i)],
                       static_cast<int>(lblRow.getX() + static_cast<float>(i) * bw),
                       static_cast<int>(lblRow.getY()), static_cast<int>(bw), 13,
                       juce::Justification::centred);
        }

        // Diagnostic 6 pills grid (Right half)
        const auto& keys = voxcraft::params::keyChoices();
        const juce::String keyTxt = (prof.hasSignal && prof.keyConfidence > 0.25f)
            ? (juce::String(keys[static_cast<size_t>(std::clamp(prof.detectedKey, 0, 11))])
               + (prof.detectedScale == 1 ? " Maj" : " Min")
               + " (" + juce::String(static_cast<int>(prof.keyConfidence * 100.0f)) + "%)")
            : "--";

        const juce::String regTxt = prof.hasSignal
            ? (prof.registerLabel + (prof.rangeLabel.isNotEmpty() ? (" [" + prof.rangeLabel + "]") : ""))
            : voxcraft::i18n::tr(voxcraft::i18n::StrId::dnaNoSignal);
        const juce::String stabTxt = prof.hasSignal
            ? (juce::String(static_cast<int>(prof.pitchStabilityPct)) + "% | Vib ~" + juce::String(static_cast<int>(prof.vibratoDepthCents)) + "ct")
            : "--";
        const juce::String timbTxt = prof.hasSignal
            ? (prof.timbreLabel + " (" + juce::String(static_cast<int>(prof.spectralCentroidHz)) + "Hz)")
            : "--";
        const juce::String snrTxt = prof.hasSignal
            ? ("SNR " + juce::String(prof.snrDb, 0) + " dB | " + juce::String(prof.noiseFloorDb, 0) + " dB")
            : "--";
        const juce::String resTxt = prof.hasSignal
            ? ("Sib " + juce::String(prof.sibilancePeakHz / 1000.0f, 1) + "k | Mud " + juce::String(static_cast<int>(prof.mudPeakHz)) + "Hz")
            : "--";

        struct StatCell { juce::String k; juce::String v; juce::Colour c; };
        std::array<StatCell, 6> cells {{
            { voxcraft::i18n::tr(voxcraft::i18n::StrId::dnaStatReg),   regTxt,  th.accentTune },
            { voxcraft::i18n::tr(voxcraft::i18n::StrId::dnaStatKey),   keyTxt,  th.accentAI },
            { voxcraft::i18n::tr(voxcraft::i18n::StrId::dnaStatStab),  stabTxt, th.accentClean },
            { voxcraft::i18n::tr(voxcraft::i18n::StrId::dnaStatTimb),  timbTxt, th.accentTone },
            { voxcraft::i18n::tr(voxcraft::i18n::StrId::dnaStatSnr),   snrTxt,  prof.snrDb < 28.0f && prof.hasSignal ? th.amberWarn : th.accentAI },
            { voxcraft::i18n::tr(voxcraft::i18n::StrId::dnaStatPeaks), resTxt,  th.accentFx }
        }};

        const float cw = (rightStats.getWidth() - 6.0f) * 0.5f;
        const float ch = (rightStats.getHeight() - 8.0f) / 3.0f;
        for (size_t i = 0; i < cells.size(); ++i)
        {
            const int r = static_cast<int>(i / 2);
            const int c = static_cast<int>(i % 2);
            juce::Rectangle<float> box(rightStats.getX() + static_cast<float>(c) * (cw + 6.0f),
                                       rightStats.getY() + static_cast<float>(r) * (ch + 4.0f), cw, ch);
            g.setColour(th.bgInput);
            g.fillRoundedRectangle(box, 8.0f);
            g.setColour(cells[i].c.withAlpha(0.75f));
            g.fillEllipse(box.getX() + 7.0f, box.getCentreY() - 2.5f, 5.0f, 5.0f);
            g.setColour(th.textDim);
            g.setFont(makeFont(8.2f, true));
            g.drawText(cells[i].k, static_cast<int>(box.getX()) + 16, static_cast<int>(box.getY()) + 2,
                       static_cast<int>(box.getWidth()) - 19, 11, juce::Justification::left);
            g.setColour(th.textMain);
            g.setFont(makeFont(10.0f, true));
            g.drawText(cells[i].v, static_cast<int>(box.getX()) + 16, static_cast<int>(box.getY()) + 13,
                       static_cast<int>(box.getWidth()) - 19, 15, juce::Justification::left, true);
        }

        // ==================== BOTTOM CARD: POST-RECORDING AUTO-GAIN ====================
        auto bIn = botCard.reduced(12.0f, 8.0f);
        auto bHdr = bIn.removeFromTop(26.0f);
        g.setColour(th.accentAI);
        g.setFont(makeFont(12.0f, true));
        g.drawText(voxcraft::i18n::tr(voxcraft::i18n::StrId::agTitle), bHdr.removeFromLeft(280.0f), juce::Justification::left);

        bIn.removeFromTop(3.0f);
        const bool isMeas = (agRep.state == voxcraft::dsp::AutoGainScanState::Measuring);
        const bool isApp  = agRep.hasValidMeasurement && (processor.getAPVTS().getRawParameterValue(voxcraft::params::ids::autoGain)->load() >= 0.5f);

        const juce::String statusLine = isMeas
            ? voxcraft::i18n::tr(voxcraft::i18n::StrId::agStatusMeasuring)
            : (agRep.hasValidMeasurement
                ? voxcraft::i18n::tr(voxcraft::i18n::StrId::agStatusReady)
                : voxcraft::i18n::tr(voxcraft::i18n::StrId::agStatusIdle));
        g.setColour(isMeas ? th.amberWarn : (isApp ? th.accentAI : th.textMuted));
        g.setFont(makeFont(10.0f, isMeas || isApp));
        g.drawText(statusLine, bIn.removeFromTop(16.0f), juce::Justification::left, true);
        bIn.removeFromTop(6.0f);

        const auto cfg = processor.getPluginSettings().get();
        const float boxW = (bIn.getWidth() - 18.0f) / 4.0f;
        struct AgTile { juce::String title; juce::String value; juce::Colour col; };
        std::array<AgTile, 4> tiles {{
            { voxcraft::i18n::tr(voxcraft::i18n::StrId::agMetricRawLufs),
              agRep.measuredSec > 0.1f ? (juce::String(agRep.rawRmsDb, 1) + " dB / Pk " + juce::String(agRep.rawPeakDb, 1)) : "--",
              th.textMain },
            { voxcraft::i18n::tr(voxcraft::i18n::StrId::agMetricInTrim),
              agRep.hasValidMeasurement ? ((agRep.appliedInTrimDb >= 0 ? "+" : "") + juce::String(agRep.appliedInTrimDb, 1) + " dB") : "--",
              th.accentTune },
            { voxcraft::i18n::tr(voxcraft::i18n::StrId::agMetricOutTrim),
              agRep.hasValidMeasurement ? ((agRep.appliedOutTrimDb >= 0 ? "+" : "") + juce::String(agRep.appliedOutTrimDb, 1) + " dB") : "--",
              th.accentTone },
            { voxcraft::i18n::tr(voxcraft::i18n::StrId::agMetricEstFinal),
              agRep.measuredSec > 0.1f
                  ? (juce::String(agRep.postLufs, 1) + " -> " + juce::String(cfg.targetLufs, 0) + " LUFS (" + juce::String(agRep.measuredSec, 1) + "s)")
                  : (juce::String(cfg.targetLufs, 0) + " LUFS / " + juce::String(cfg.truePeakCeilingDb, 1) + " dBTP"),
              isApp ? th.accentAI : (isMeas ? th.amberWarn : th.textDim) }
        }};

        for (size_t i = 0; i < tiles.size(); ++i)
        {
            juce::Rectangle<float> r(bIn.getX() + static_cast<float>(i) * (boxW + 6.0f), bIn.getY(), boxW, bIn.getHeight());
            g.setColour(th.bgInput);
            g.fillRoundedRectangle(r, 8.5f);
            g.setColour((isApp && i == 3) ? th.accentAI.withAlpha(0.85f) : th.border);
            g.drawRoundedRectangle(r, 8.5f, 1.0f);

            g.setColour(th.textDim);
            g.setFont(makeFont(8.4f, true));
            g.drawText(tiles[i].title, static_cast<int>(r.getX()) + 8, static_cast<int>(r.getY()) + 6,
                       static_cast<int>(r.getWidth()) - 16, 12, juce::Justification::left);

            g.setColour(tiles[i].col);
            g.setFont(makeFont(10.8f, true));
            g.drawText(tiles[i].value, static_cast<int>(r.getX()) + 8, static_cast<int>(r.getY()) + 22,
                       static_cast<int>(r.getWidth()) - 16, 20, juce::Justification::left, true);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(10, 6);
        auto topCard = area.removeFromTop(static_cast<int>(area.getHeight() * 0.56f));
        area.removeFromTop(8);
        auto botCard = area;

        auto tHdr = topCard.reduced(12, 8).removeFromTop(26);
        tHdr.removeFromLeft(275);
        resetScanBtn.setBounds(tHdr.removeFromRight(62));
        tHdr.removeFromRight(5);
        applyKeyBtn.setBounds(tHdr.removeFromRight(142));
        tHdr.removeFromRight(5);
        startScanBtn.setBounds(tHdr.removeFromRight(148));

        auto bHdr = botCard.reduced(12, 8).removeFromTop(26);
        bHdr.removeFromLeft(275);
        agResetBtn.setBounds(bHdr.removeFromRight(82));
        bHdr.removeFromRight(5);
        agApplyBtn.setBounds(bHdr.removeFromRight(126));
        bHdr.removeFromRight(5);
        agScanBtn.setBounds(bHdr.removeFromRight(164));
    }

private:
    void refreshControls()
    {
        const auto th = currentTheme();
        const auto prof = processor.getVocalAnalyzer().getProfile();
        const auto agRep = processor.getVocalChain().getAutoGainReport();

        if (prof.scanState == voxcraft::ai::ScanState::Scanning)
        {
            startScanBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::dnaFinishBtn)
                                       + " (" + juce::String(prof.analyzedSeconds, 1) + "s)");
            startScanBtn.setColour(juce::TextButton::buttonColourId, th.amberWarn.withAlpha(0.36f));
        }
        else
        {
            startScanBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::dnaStartBtn));
            startScanBtn.setColour(juce::TextButton::buttonColourId, th.accentTune.withAlpha(0.32f));
        }

        applyKeyBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::dnaApplyKeyBtn));
        resetScanBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::dnaResetBtn));
        applyKeyBtn.setEnabled(prof.hasSignal && prof.keyConfidence >= 0.20f);

        if (agRep.state == voxcraft::dsp::AutoGainScanState::Measuring)
        {
            agScanBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::agFinishBtn)
                                    + " (" + juce::String(agRep.measuredSec, 1) + "s)");
            agScanBtn.setColour(juce::TextButton::buttonColourId, th.amberWarn.withAlpha(0.36f));
        }
        else
        {
            agScanBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::agAnalyzeBtn));
            agScanBtn.setColour(juce::TextButton::buttonColourId, th.accentAI.withAlpha(0.32f));
        }

        agApplyBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::agApplyBtn));
        agResetBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::agResetBtn));
        agApplyBtn.setEnabled(agRep.state == voxcraft::dsp::AutoGainScanState::Measuring || agRep.hasValidMeasurement);
        agResetBtn.setEnabled(agRep.hasValidMeasurement || agRep.state == voxcraft::dsp::AutoGainScanState::Measuring);
    }

    void timerCallback() override
    {
        refreshControls();
        repaint();
    }

    VoxCraftAudioProcessor& processor;
    juce::TextButton startScanBtn, applyKeyBtn, resetScanBtn;
    juce::TextButton agScanBtn, agApplyBtn, agResetBtn;
};

} // namespace voxcraft::ui
