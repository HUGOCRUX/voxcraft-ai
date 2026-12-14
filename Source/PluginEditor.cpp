#include "PluginEditor.h"
#include "Parameters.h"
#include <map>

using namespace voxcraft::ui;

namespace
{
juce::String formatPanValue(double v)
{
    if (std::abs(v) < 0.8)
        return "C";
    const int pct = static_cast<int>(std::round(std::abs(v)));
    return (v < 0.0) ? (juce::String(pct) + "% L") : (juce::String(pct) + "% R");
}
}

VoxCraftAudioProcessorEditor::VoxCraftAudioProcessorEditor(VoxCraftAudioProcessor& p)
    : AudioProcessorEditor(&p),
      audioProcessor(p),
      inKnob(p.getAPVTS(), voxcraft::params::ids::inputGain, "IN", palette::accentTune, " dB", true),
      panKnob(p.getAPVTS(), voxcraft::params::ids::globalPan, "PAN", palette::accentSpace, "", true, formatPanValue),
      mixKnob(p.getAPVTS(), voxcraft::params::ids::globalMix, "MIX", palette::accentAI, "%"),
      outKnob(p.getAPVTS(), voxcraft::params::ids::outputGain, "OUT", palette::accentTune, " dB", true),
      buddyPanel(
          p,
          [this]
          {
              settingsOverlay.loadFromClient();
              settingsOverlay.setVisible(true);
              settingsOverlay.toFront(true);
          },
          [this]
          {
              juce::String desc;
              audioProcessor.undoLastChange(desc);
              refreshHeaderState();
          },
          [this](const juce::String&)
          {
              refreshHeaderState();
          }),
      moduleRack(p),
      settingsOverlay(p.getAIClient(), [this] { refreshHeaderState(); })
{
    setLookAndFeel(&lookAndFeel);

    brandTitle.setText("VOXCRAFT AI", juce::dontSendNotification);
    brandTitle.setFont(makeFont(16.0f, true));
    brandTitle.setColour(juce::Label::textColourId, palette::textMain);
    addAndMakeVisible(brandTitle);

    brandSub.setText("STUDIO SUITE 2.0", juce::dontSendNotification);
    brandSub.setFont(makeFont(9.0f, true));
    brandSub.setColour(juce::Label::textColourId, palette::accentAI);
    addAndMakeVisible(brandSub);

    presetMenuBtn.setButtonText(audioProcessor.getCurrentPresetName() + "  v");
    presetMenuBtn.onClick = [this] { showPresetMenu(); };
    addAndMakeVisible(presetMenuBtn);

    savePresetBtn.setButtonText("Guardar");
    savePresetBtn.onClick = [this] { showSavePresetBar(true); };
    addAndMakeVisible(savePresetBtn);

    saveNameEdit.setTextToShowWhenEmpty("Nome do preset...", palette::textDim);
    saveNameEdit.onReturnKey = [this]
    {
        if (audioProcessor.getPresetManager().saveUserPreset(saveNameEdit.getText(), audioProcessor.getAPVTS()))
            audioProcessor.setCurrentPresetName(saveNameEdit.getText().trim());
        showSavePresetBar(false);
        refreshHeaderState();
    };
    addChildComponent(saveNameEdit);

    saveConfirmBtn.setButtonText("OK");
    saveConfirmBtn.setColour(juce::TextButton::buttonColourId, palette::accentAI.withAlpha(0.32f));
    saveConfirmBtn.onClick = [this]
    {
        if (audioProcessor.getPresetManager().saveUserPreset(saveNameEdit.getText(), audioProcessor.getAPVTS()))
            audioProcessor.setCurrentPresetName(saveNameEdit.getText().trim());
        showSavePresetBar(false);
        refreshHeaderState();
    };
    addChildComponent(saveConfirmBtn);

    saveCancelBtn.setButtonText("X");
    saveCancelBtn.onClick = [this] { showSavePresetBar(false); };
    addChildComponent(saveCancelBtn);

    bypassBtn.setButtonText("BYPASS");
    bypassBtn.setClickingTogglesState(true);
    bypassBtn.setTooltip(voxcraft::u8("Comparar rapidamente o \xc3\xa1udio original seco vs processado (sem cliques)"));
    bypassBtn.setColour(juce::TextButton::buttonOnColourId, palette::danger.withAlpha(0.38f));
    addAndMakeVisible(bypassBtn);
    bypassAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        p.getAPVTS(), voxcraft::params::ids::masterBypass, bypassBtn);

    autoGainBtn.setButtonText("AUTO-GAIN");
    autoGainBtn.setClickingTogglesState(true);
    autoGainBtn.setTooltip(voxcraft::u8("Controla automaticamente os ganhos de entrada (-18 dBFS) e nivela a sa\xc3\xad" "da"));
    autoGainBtn.setColour(juce::TextButton::buttonOnColourId, palette::accentAI.withAlpha(0.30f));
    addAndMakeVisible(autoGainBtn);
    autoGainAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        p.getAPVTS(), voxcraft::params::ids::autoGain, autoGainBtn);

    abBtn.setButtonText("A");
    abBtn.setTooltip("Alternar entre Slot A e Slot B");
    abBtn.onClick = [this]
    {
        audioProcessor.toggleAB();
        refreshHeaderState();
    };
    addAndMakeVisible(abBtn);

    copyAbBtn.setButtonText("A>B");
    copyAbBtn.setTooltip("Copiar estado atual para o outro slot A/B");
    copyAbBtn.onClick = [this]
    {
        audioProcessor.copyActiveToOtherSlot();
    };
    addAndMakeVisible(copyAbBtn);

    undoBtn.setButtonText("Undo");
    undoBtn.onClick = [this]
    {
        juce::String d;
        audioProcessor.undoLastChange(d);
        refreshHeaderState();
    };
    addAndMakeVisible(undoBtn);

    redoBtn.setButtonText("Redo");
    redoBtn.onClick = [this]
    {
        juce::String d;
        audioProcessor.redoLastChange(d);
        refreshHeaderState();
    };
    addAndMakeVisible(redoBtn);

    settingsBtn.setButtonText("Config IA");
    settingsBtn.onClick = [this]
    {
        settingsOverlay.loadFromClient();
        settingsOverlay.setVisible(true);
        settingsOverlay.toFront(true);
    };
    addAndMakeVisible(settingsBtn);

    addAndMakeVisible(inKnob);
    addAndMakeVisible(panKnob);
    addAndMakeVisible(mixKnob);
    addAndMakeVisible(outKnob);

    addAndMakeVisible(buddyPanel);
    addAndMakeVisible(moduleRack);
    addChildComponent(settingsOverlay);

    setResizable(true, true);
    setResizeLimits(960, 620, 1800, 1120);
    setSize(1180, 740);

    refreshHeaderState();
    startTimerHz(24);
}

VoxCraftAudioProcessorEditor::~VoxCraftAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void VoxCraftAudioProcessorEditor::showSavePresetBar(bool show)
{
    showingSaveBar = show;
    presetMenuBtn.setVisible(! show);
    savePresetBtn.setVisible(! show);
    saveNameEdit.setVisible(show);
    saveConfirmBtn.setVisible(show);
    saveCancelBtn.setVisible(show);
    if (show)
    {
        juce::String prefill = audioProcessor.getCurrentPresetName();
        if (prefill.startsWithIgnoreCase("AI: "))
            prefill = prefill.substring(4).trim();
        else if (! audioProcessor.isTemporaryAIPreset())
            prefill.clear();

        saveNameEdit.setText(prefill, juce::dontSendNotification);
        saveNameEdit.selectAll();
        saveNameEdit.grabKeyboardFocus();
    }
    resized();
}

void VoxCraftAudioProcessorEditor::showPresetMenu()
{
    juce::PopupMenu menu;
    const auto allPresets = audioProcessor.getPresetManager().getAllPresets();

    const std::vector<juce::String> catOrder {
        "My Presets",
        "Studio Strips",
        "Artists - Male",
        "Artists - Female",
        "Background & Harmonies",
        "Spatial & Single-Ear",
        "Hip-Hop & Trap",
        "R&B & Pop",
        "Rock, Indie & Acoustic",
        "Creative & Lo-Fi FX"
    };

    int itemId = 1;
    std::map<int, voxcraft::presets::Preset> idMap;

    for (const auto& cat : catOrder)
    {
        juce::PopupMenu sub;
        int countInCat = 0;
        for (const auto& pr : allPresets)
        {
            if (pr.category == cat)
            {
                const bool isCurrent = (! audioProcessor.isTemporaryAIPreset())
                                    && (pr.name == audioProcessor.getCurrentPresetName());
                sub.addItem(itemId, pr.name, true, isCurrent);
                idMap[itemId] = pr;
                ++itemId;
                ++countInCat;
            }
        }
        if (countInCat > 0)
            menu.addSubMenu(cat + " (" + juce::String(countInCat) + ")", sub);
    }

    juce::Component::SafePointer<VoxCraftAudioProcessorEditor> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&presetMenuBtn),
        [safeThis, idMap = std::move(idMap)](int chosen)
        {
            if (safeThis == nullptr || chosen <= 0)
                return;
            auto it = idMap.find(chosen);
            if (it != idMap.end())
            {
                safeThis->audioProcessor.applyPreset(it->second, true);
                safeThis->refreshHeaderState();
            }
        });
}

void VoxCraftAudioProcessorEditor::refreshHeaderState()
{
    const bool isTempAI = audioProcessor.isTemporaryAIPreset();
    const juce::String name = audioProcessor.getCurrentPresetName();

    if (isTempAI)
    {
        presetMenuBtn.setButtonText(voxcraft::u8("\xe2\x97\x8f ") + name + " *  v");
        presetMenuBtn.setColour(juce::TextButton::buttonColourId, palette::amberWarn.withAlpha(0.22f));
        presetMenuBtn.setColour(juce::TextButton::textColourOffId, palette::amberWarn.brighter(0.45f));

        savePresetBtn.setButtonText("Guardar *");
        savePresetBtn.setColour(juce::TextButton::buttonColourId, palette::accentAI.withAlpha(0.32f));
        savePresetBtn.setColour(juce::TextButton::textColourOffId, palette::accentAI.brighter(0.4f));
    }
    else
    {
        presetMenuBtn.setButtonText(name + "  v");
        presetMenuBtn.setColour(juce::TextButton::buttonColourId, palette::bgCard);
        presetMenuBtn.setColour(juce::TextButton::textColourOffId, palette::textMain);

        savePresetBtn.setButtonText("Guardar");
        savePresetBtn.setColour(juce::TextButton::buttonColourId, palette::bgCard);
        savePresetBtn.setColour(juce::TextButton::textColourOffId, palette::textMain);
    }

    const bool isBypassed = bypassBtn.getToggleState();
    bypassBtn.setButtonText(isBypassed ? "BYPASSED" : "BYPASS");
    bypassBtn.setColour(juce::TextButton::textColourOnId, palette::danger.brighter(0.45f));
    bypassBtn.setColour(juce::TextButton::textColourOffId, palette::textMuted);

    const bool autoG = autoGainBtn.getToggleState();
    if (autoG)
    {
        const float agIn  = audioProcessor.getVocalChain().getAutoInGainDb();
        const float agOut = audioProcessor.getVocalChain().getAutoOutGainDb();
        juce::String agStr = "AUTO ";
        agStr << (agIn >= 0 ? "+" : "") << juce::String(agIn, 1) << "/"
              << (agOut >= 0 ? "+" : "") << juce::String(agOut, 1);
        autoGainBtn.setButtonText(agStr);
        autoGainBtn.setColour(juce::TextButton::textColourOnId, palette::accentAI.brighter(0.35f));
    }
    else
    {
        autoGainBtn.setButtonText("AUTO-GAIN OFF");
        autoGainBtn.setColour(juce::TextButton::textColourOffId, palette::textDim);
    }

    const bool isB = audioProcessor.isSlotBActive();
    abBtn.setButtonText(isB ? "B" : "A");
    abBtn.setToggleState(isB, juce::dontSendNotification);
    copyAbBtn.setButtonText(isB ? "B>A" : "A>B");

    undoBtn.setEnabled(audioProcessor.getPresetManager().canUndo());
    redoBtn.setEnabled(audioProcessor.getPresetManager().canRedo());
}

void VoxCraftAudioProcessorEditor::timerCallback()
{
    const auto& chain = audioProcessor.getVocalChain();
    inPeakL  = std::max(chain.getInputPeakL(),  inPeakL  * 0.80f);
    inPeakR  = std::max(chain.getInputPeakR(),  inPeakR  * 0.80f);
    outPeakL = std::max(chain.getOutputPeakL(), outPeakL * 0.80f);
    outPeakR = std::max(chain.getOutputPeakR(), outPeakR * 0.80f);

    inPeakHoldL  = std::max(inPeakL,  inPeakHoldL  * 0.96f);
    outPeakHoldR = std::max(outPeakR, outPeakHoldR * 0.96f);

    const bool bp = bypassBtn.getToggleState();
    const bool ag = autoGainBtn.getToggleState();
    if (bp != lastBypassState || ag != lastAutoGainState)
    {
        lastBypassState = bp;
        lastAutoGainState = ag;
        refreshHeaderState();
        repaint();
    }
    else if (ag)
    {
        const float agIn  = chain.getAutoInGainDb();
        const float agOut = chain.getAutoOutGainDb();
        juce::String agStr = "AUTO ";
        agStr << (agIn >= 0 ? "+" : "") << juce::String(agIn, 1) << "/"
              << (agOut >= 0 ? "+" : "") << juce::String(agOut, 1);
        if (autoGainBtn.getButtonText() != agStr)
            autoGainBtn.setButtonText(agStr);
    }

    repaint(metersBounds);
}

void VoxCraftAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(palette::bgDeep);

    // Subtle radial workspace wash matching active module accent
    const auto accent = moduleRack.getActiveAccentColour();
    juce::ColourGradient workspaceWash(accent.withAlpha(0.05f), static_cast<float>(getWidth()) * 0.65f, 80.0f,
                                       palette::bgDeep, static_cast<float>(getWidth()) * 0.65f, static_cast<float>(getHeight()), false);
    g.setGradientFill(workspaceWash);
    g.fillRect(getLocalBounds());

    // Header studio panel gradient
    auto header = getLocalBounds().removeFromTop(78).toFloat();
    juce::ColourGradient hdrGrad(palette::bgPanel.brighter(0.08f), 0.0f, 0.0f,
                                 palette::bgDark, 0.0f, header.getBottom(), false);
    g.setGradientFill(hdrGrad);
    g.fillRect(header);

    g.setColour(accent.withAlpha(0.35f));
    g.drawHorizontalLine(77, 0.0f, static_cast<float>(getWidth()));

    // Custom vector VoxCraft AI neon wave emblem
    if (! brandLogoBounds.isEmpty())
    {
        auto lb = brandLogoBounds.toFloat();
        drawGlassCard(g, lb, 8.0f, palette::accentAI, true);
        juce::Path wave;
        const float cy = lb.getCentreY();
        const float x0 = lb.getX() + 5.0f;
        const float w  = lb.getWidth() - 10.0f;
        wave.startNewSubPath(x0, cy);
        wave.lineTo(x0 + w * 0.22f, cy - 5.0f);
        wave.lineTo(x0 + w * 0.44f, cy + 7.0f);
        wave.lineTo(x0 + w * 0.68f, cy - 8.0f);
        wave.lineTo(x0 + w * 0.85f, cy + 4.0f);
        wave.lineTo(x0 + w, cy);
        g.setColour(palette::accentAI);
        g.strokePath(wave, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Dual Stereo Peak Meters (IN L/R & OUT L/R with Clip LEDs)
    if (! metersBounds.isEmpty())
    {
        auto mb = metersBounds.toFloat();
        auto inArea  = mb.removeFromLeft(mb.getWidth() * 0.45f);
        auto outArea = mb.removeFromRight(mb.getWidth() * 0.82f);

        auto drawStereoPair = [&](juce::Rectangle<float> area, float pL, float pR, const char* lbl)
        {
            g.setColour(palette::textDim);
            g.setFont(makeFont(8.5f, true));
            g.drawText(lbl, area.removeFromBottom(11.0f), juce::Justification::centred);

            auto clipBox = area.removeFromTop(5.0f);
            const bool clipped = (std::max(pL, pR) > 0.94f);
            g.setColour(clipped ? palette::danger : palette::bgInput);
            g.fillRoundedRectangle(clipBox.reduced(1.0f, 0.5f), 2.0f);
            area.removeFromTop(2.0f);

            auto barL = area.removeFromLeft(area.getWidth() * 0.45f);
            auto barR = area.removeFromRight(area.getWidth() * 0.82f);

            for (auto pair : { std::pair(barL, pL), std::pair(barR, pR) })
            {
                const auto r = pair.first;
                const float pk = pair.second;
                g.setColour(palette::bgInput);
                g.fillRoundedRectangle(r, 2.0f);

                const float db = 20.0f * std::log10(std::max(1e-4f, pk));
                const float norm = std::clamp((db + 54.0f) / 54.0f, 0.0f, 1.0f);
                if (norm > 0.01f)
                {
                    const float h = r.getHeight() * norm;
                    juce::ColourGradient mg(palette::accentAI, r.getX(), r.getBottom(),
                                            palette::danger, r.getX(), r.getY(), false);
                    mg.addColour(0.68, palette::accentTone);
                    g.setGradientFill(mg);
                    g.fillRoundedRectangle(r.getX(), r.getBottom() - h, r.getWidth(), h, 2.0f);
                }
            }
        };

        drawStereoPair(inArea,  inPeakL,  inPeakR,  "IN");
        drawStereoPair(outArea, outPeakL, outPeakR, "OUT");
    }
}

void VoxCraftAudioProcessorEditor::paintOverChildren(juce::Graphics& g)
{
    if (bypassBtn.getToggleState())
    {
        auto rackArea = moduleRack.getBounds().toFloat();
        g.setColour(palette::bgDeep.withAlpha(0.45f));
        g.fillRoundedRectangle(rackArea, 10.0f);

        auto pill = rackArea.withSizeKeepingCentre(300.0f, 36.0f);
        g.setColour(palette::bgPanel.withAlpha(0.95f));
        g.fillRoundedRectangle(pill, 18.0f);
        g.setColour(palette::danger.withAlpha(0.85f));
        g.drawRoundedRectangle(pill, 18.0f, 1.5f);
        g.setColour(palette::danger.brighter(0.35f));
        g.setFont(makeFont(12.5f, true));
        g.drawText(voxcraft::u8("MASTER BYPASS ATIVO - \xc3\x81UDIO ORIGINAL"), pill, juce::Justification::centred);
    }
}

void VoxCraftAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds();
    auto header = bounds.removeFromTop(78).reduced(10, 6);

    // Left: Emblem + Brand Title
    brandLogoBounds = header.removeFromLeft(36).withSizeKeepingCentre(32, 32);
    header.removeFromLeft(8);
    auto brandArea = header.removeFromLeft(118).withSizeKeepingCentre(118, 42);
    brandTitle.setBounds(brandArea.removeFromTop(24));
    brandSub.setBounds(brandArea.removeFromTop(14));
    header.removeFromLeft(8);

    // Right: Stereo Meters + 4 Global Knobs + Settings
    metersBounds = header.removeFromRight(56).reduced(1, 3);
    header.removeFromRight(6);

    outKnob.setBounds(header.removeFromRight(55));
    mixKnob.setBounds(header.removeFromRight(55));
    panKnob.setBounds(header.removeFromRight(58));
    inKnob.setBounds(header.removeFromRight(55));
    header.removeFromRight(6);

    settingsBtn.setBounds(header.removeFromRight(72).withSizeKeepingCentre(70, 28));
    header.removeFromRight(10);

    // Center 2-row studio transport/preset stack
    auto centerCtrl = header;
    auto topRow = centerCtrl.removeFromTop(30);
    centerCtrl.removeFromTop(4);
    auto botRow = centerCtrl.removeFromTop(28);

    if (showingSaveBar)
    {
        saveCancelBtn.setBounds(topRow.removeFromRight(28));
        topRow.removeFromRight(4);
        saveConfirmBtn.setBounds(topRow.removeFromRight(42));
        topRow.removeFromRight(4);
        saveNameEdit.setBounds(topRow);
    }
    else
    {
        savePresetBtn.setBounds(topRow.removeFromRight(84));
        topRow.removeFromRight(6);
        presetMenuBtn.setBounds(topRow);
    }

    bypassBtn.setBounds(botRow.removeFromLeft(86));
    botRow.removeFromLeft(6);
    autoGainBtn.setBounds(botRow.removeFromLeft(138));
    botRow.removeFromLeft(10);

    redoBtn.setBounds(botRow.removeFromRight(50));
    botRow.removeFromRight(4);
    undoBtn.setBounds(botRow.removeFromRight(50));
    botRow.removeFromRight(8);
    copyAbBtn.setBounds(botRow.removeFromRight(42));
    botRow.removeFromRight(4);
    abBtn.setBounds(botRow.removeFromRight(32));

    // Main Workspace: Left Buddy Panel + Right 6-Module Rack
    auto body = bounds.reduced(10);
    const int buddyW = std::clamp(static_cast<int>(body.getWidth() * 0.285f), 285, 360);
    buddyPanel.setBounds(body.removeFromLeft(buddyW));
    body.removeFromLeft(10);
    moduleRack.setBounds(body);

    settingsOverlay.setBounds(getLocalBounds());
}
