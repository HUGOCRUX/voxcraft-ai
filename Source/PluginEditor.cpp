#include "PluginEditor.h"
#include "Parameters.h"
#include <map>

using namespace voxcraft::ui;

VoxCraftAudioProcessorEditor::VoxCraftAudioProcessorEditor(VoxCraftAudioProcessor& p)
    : AudioProcessorEditor(&p),
      audioProcessor(p),
      inKnob(p.getAPVTS(), voxcraft::params::ids::inputGain, "IN", palette::accentTune, " dB", true),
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
          }),
      moduleRack(p),
      settingsOverlay(p.getAIClient(), [this] { refreshHeaderState(); })
{
    setLookAndFeel(&lookAndFeel);

    brandTitle.setText("VOXCRAFT AI", juce::dontSendNotification);
    brandTitle.setFont(makeFont(16.5f, true));
    brandTitle.setColour(juce::Label::textColourId, palette::textMain);
    addAndMakeVisible(brandTitle);

    brandSub.setText("VOCAL SUITE", juce::dontSendNotification);
    brandSub.setFont(makeFont(9.5f, true));
    brandSub.setColour(juce::Label::textColourId, palette::accentAI);
    addAndMakeVisible(brandSub);

    presetMenuBtn.setButtonText(audioProcessor.getCurrentPresetName() + "  v");
    presetMenuBtn.onClick = [this] { showPresetMenu(); };
    addAndMakeVisible(presetMenuBtn);

    savePresetBtn.setButtonText("Save");
    savePresetBtn.onClick = [this] { showSavePresetBar(true); };
    addAndMakeVisible(savePresetBtn);

    saveNameEdit.setTextToShowWhenEmpty("Preset name...", palette::textDim);
    saveNameEdit.onReturnKey = [this]
    {
        if (audioProcessor.getPresetManager().saveUserPreset(saveNameEdit.getText(), audioProcessor.getAPVTS()))
            audioProcessor.setCurrentPresetName(saveNameEdit.getText().trim());
        showSavePresetBar(false);
        refreshHeaderState();
    };
    addChildComponent(saveNameEdit);

    saveConfirmBtn.setButtonText("OK");
    saveConfirmBtn.setColour(juce::TextButton::buttonColourId, palette::accentAI.withAlpha(0.28f));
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

    abBtn.setButtonText("A");
    abBtn.setTooltip("Switch between Slot A and Slot B");
    abBtn.onClick = [this]
    {
        audioProcessor.toggleAB();
        refreshHeaderState();
    };
    addAndMakeVisible(abBtn);

    copyAbBtn.setButtonText("A>B");
    copyAbBtn.setTooltip("Copy current settings to the other A/B slot");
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

    settingsBtn.setButtonText("AI Setup");
    settingsBtn.onClick = [this]
    {
        settingsOverlay.loadFromClient();
        settingsOverlay.setVisible(true);
        settingsOverlay.toFront(true);
    };
    addAndMakeVisible(settingsBtn);

    addAndMakeVisible(inKnob);
    addAndMakeVisible(mixKnob);
    addAndMakeVisible(outKnob);

    addAndMakeVisible(buddyPanel);
    addAndMakeVisible(moduleRack);
    addChildComponent(settingsOverlay);

    setResizable(true, true);
    setResizeLimits(880, 580, 1680, 1080);
    setSize(1080, 690);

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
        saveNameEdit.clear();
        saveNameEdit.grabKeyboardFocus();
    }
    resized();
}

void VoxCraftAudioProcessorEditor::showPresetMenu()
{
    juce::PopupMenu menu;
    const auto allPresets = audioProcessor.getPresetManager().getAllPresets();

    // Group by category preserving order
    std::vector<juce::String> catOrder {
        "My Presets", "Artist Vibes", "Hip-Hop & Trap", "R&B & Pop", "Rock & Acoustic", "Studio Strips", "Space & FX"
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
                const bool isCurrent = (pr.name == audioProcessor.getCurrentPresetName());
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
    presetMenuBtn.setButtonText(audioProcessor.getCurrentPresetName() + "  v");

    const bool isB = audioProcessor.isSlotBActive();
    abBtn.setButtonText(isB ? "B" : "A");
    abBtn.setToggleState(isB, juce::dontSendNotification);
    copyAbBtn.setButtonText(isB ? "B>A" : "A>B");

    undoBtn.setEnabled(audioProcessor.getPresetManager().canUndo());
    redoBtn.setEnabled(audioProcessor.getPresetManager().canRedo());
}

void VoxCraftAudioProcessorEditor::timerCallback()
{
    const float rawIn  = audioProcessor.getVocalChain().getInputPeak();
    const float rawOut = audioProcessor.getVocalChain().getOutputPeak();
    inPeakDisplay  = std::max(rawIn,  inPeakDisplay  * 0.80f);
    outPeakDisplay = std::max(rawOut, outPeakDisplay * 0.80f);
    repaint(metersBounds);
}

void VoxCraftAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(palette::bgDark);

    // Header bar background
    auto header = getLocalBounds().removeFromTop(68).toFloat();
    g.setColour(palette::bgPanel);
    g.fillRect(header);
    g.setColour(palette::border);
    g.drawHorizontalLine(67, 0.0f, static_cast<float>(getWidth()));

    // Draw IN / OUT peak meters
    if (! metersBounds.isEmpty())
    {
        auto mb = metersBounds.toFloat();
        auto leftM = mb.removeFromLeft(mb.getWidth() * 0.44f);
        auto rightM = mb.removeFromRight(mb.getWidth() * 0.80f);

        auto drawMeter = [&](juce::Rectangle<float> r, float peak, const char* lbl)
        {
            g.setColour(palette::textDim);
            g.setFont(makeFont(8.5f, true));
            g.drawText(lbl, r.removeFromBottom(11.0f), juce::Justification::centred);

            g.setColour(palette::bgInput);
            g.fillRoundedRectangle(r, 3.0f);
            const float db = 20.0f * std::log10(std::max(1e-4f, peak));
            const float norm = std::clamp((db + 54.0f) / 54.0f, 0.0f, 1.0f);
            if (norm > 0.01f)
            {
                const float h = r.getHeight() * norm;
                g.setColour(peak > 0.94f ? palette::danger : palette::accentAI);
                g.fillRoundedRectangle(r.getX(), r.getBottom() - h, r.getWidth(), h, 3.0f);
            }
        };

        drawMeter(leftM,  inPeakDisplay,  "IN");
        drawMeter(rightM, outPeakDisplay, "OUT");
    }
}

void VoxCraftAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds();
    auto header = bounds.removeFromTop(68).reduced(12, 6);

    // Brand left
    auto brandArea = header.removeFromLeft(138);
    brandTitle.setBounds(brandArea.removeFromTop(26));
    brandSub.setBounds(brandArea.removeFromTop(14));

    // Right: I/O meters + IN/MIX/OUT knobs + Settings
    metersBounds = header.removeFromRight(36).reduced(2, 4);
    header.removeFromRight(6);

    outKnob.setBounds(header.removeFromRight(58));
    mixKnob.setBounds(header.removeFromRight(58));
    inKnob.setBounds(header.removeFromRight(58));
    header.removeFromRight(10);

    settingsBtn.setBounds(header.removeFromRight(76).withSizeKeepingCentre(74, 28));
    header.removeFromRight(8);

    // Center: Presets + A/B + Undo/Redo
    auto centerCtrl = header.withSizeKeepingCentre(header.getWidth(), 30);
    if (showingSaveBar)
    {
        saveCancelBtn.setBounds(centerCtrl.removeFromRight(28));
        centerCtrl.removeFromRight(4);
        saveConfirmBtn.setBounds(centerCtrl.removeFromRight(40));
        centerCtrl.removeFromRight(4);
        saveNameEdit.setBounds(centerCtrl.removeFromLeft(std::min(220, centerCtrl.getWidth())));
    }
    else
    {
        const int presetW = std::clamp(centerCtrl.getWidth() - 250, 140, 260);
        presetMenuBtn.setBounds(centerCtrl.removeFromLeft(presetW));
        centerCtrl.removeFromLeft(6);
        savePresetBtn.setBounds(centerCtrl.removeFromLeft(50));
        centerCtrl.removeFromLeft(12);

        abBtn.setBounds(centerCtrl.removeFromLeft(30));
        centerCtrl.removeFromLeft(4);
        copyAbBtn.setBounds(centerCtrl.removeFromLeft(40));
        centerCtrl.removeFromLeft(10);
        undoBtn.setBounds(centerCtrl.removeFromLeft(48));
        centerCtrl.removeFromLeft(4);
        redoBtn.setBounds(centerCtrl.removeFromLeft(48));
    }

    // Body: Left Buddy Panel + Right 6-Module Rack
    auto body = bounds.reduced(10);
    const int buddyW = std::clamp(static_cast<int>(body.getWidth() * 0.295f), 275, 345);
    buddyPanel.setBounds(body.removeFromLeft(buddyW));
    body.removeFromLeft(10);
    moduleRack.setBounds(body);

    settingsOverlay.setBounds(getLocalBounds());
}
