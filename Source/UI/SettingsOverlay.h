#pragma once

#include "VoxCraftLookAndFeel.h"
#include "../PluginProcessor.h"
#include "../Settings/Localization.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <functional>

namespace voxcraft::ui
{

// Interactive 2-Tone Hardware/CRT Color Theme Swatch Circle Button (used in SettingsOverlay & CRT SettingsView)
class ThemeSwatchButton : public juce::Button
{
public:
    ThemeSwatchButton(int themeIdx, std::function<void(int)> onPick)
        : juce::Button("ThemeSwatch"),
          index(themeIdx),
          pickCb(std::move(onPick))
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        onClick = [this]
        {
            if (pickCb) pickCb(index);
        };
    }

    void setSelected(bool sel) { selected = sel; repaint(); }
    void setThemeTitle(const juce::String& t) { title = t; repaint(); }

    void paintButton(juce::Graphics& g, bool hovered, bool down) override
    {
        const auto th = currentTheme();
        const auto sw = getThemeSwatchColours(index);
        auto b = getLocalBounds().toFloat().reduced(1.5f);

        g.setColour(selected ? sw.primary.withAlpha(0.24f) : (hovered ? th.bgElevated : th.bgInput));
        g.fillRoundedRectangle(b, 9.0f);
        g.setColour(selected ? sw.primary.brighter(0.2f) : (hovered ? th.borderLight : th.border));
        g.drawRoundedRectangle(b, 9.0f, selected ? 1.7f : 1.0f);

        auto in = b.reduced(7.0f, 5.0f);
        const float d = std::min(22.0f, in.getHeight());
        auto circleR = in.removeFromLeft(d).withSizeKeepingCentre(d, d);
        if (down) circleR.translate(0.0f, 1.0f);

        // Two-tone swatch: left chassis + right CRT screen + inner accent dot
        {
            g.saveState();
            juce::Path clip;
            clip.addEllipse(circleR);
            g.reduceClipRegion(clip);
            g.setColour(sw.chassis);
            g.fillRect(circleR.withWidth(d * 0.5f));
            g.setColour(sw.screen);
            g.fillRect(circleR.withTrimmedLeft(d * 0.5f));
            g.setColour(sw.primary);
            g.fillEllipse(circleR.getCentreX() - 4.5f, circleR.getCentreY() - 4.5f, 9.0f, 9.0f);
            g.restoreState();
        }
        g.setColour(selected ? juce::Colours::white : th.borderLight);
        g.drawEllipse(circleR, selected ? 1.5f : 1.0f);

        in.removeFromLeft(7.0f);
        g.setColour(selected ? th.textMain : th.textMuted);
        g.setFont(makeFont(9.4f, selected));
        g.drawFittedText(title, in.toNearestInt(), juce::Justification::centredLeft, 2);
    }

private:
    int index = 0;
    bool selected = false;
    juce::String title;
    std::function<void(int)> pickCb;
};

// Complete 4-Tab Pro Settings Modal: Audio/Engine | Auto-Gain/Tuning | Visual (8 Swatches + 7 Lang Pills) | AI/Talk
class SettingsOverlay : public juce::Component
{
public:
    SettingsOverlay(VoxCraftAudioProcessor& proc,
                    std::function<void()> onSettingsChanged)
        : processor(proc),
          changedCb(std::move(onSettingsChanged))
    {
        titleLbl.setFont(makeFont(15.5f, true));
        addAndMakeVisible(titleLbl);

        for (int i = 0; i < 4; ++i)
        {
            tabBtns[static_cast<size_t>(i)].setClickingTogglesState(false);
            tabBtns[static_cast<size_t>(i)].onClick = [this, i] { selectTab(i); };
            addAndMakeVisible(tabBtns[static_cast<size_t>(i)]);
        }

        // ---- TAB 0: AUDIO & MOTOR ----
        addLabel(t0EngineLbl);
        t0EngineBox.addItem("Live (~5ms Ultra-Low Latency PSOLA)", 1);
        t0EngineBox.addItem("Studio HQ (8x Overlap + 4x True-Peak)", 2);
        addAndMakeVisible(t0EngineBox);

        addAndMakeVisible(t0Os4xBtn);
        addAndMakeVisible(t0MuteTalkBtn);

        addLabel(t0TalkSrcLbl);
        t0TalkSrcBox.addItem("Auto (DAW Input -> System Mic)", 1);
        t0TalkSrcBox.addItem("DAW Input Only", 2);
        t0TalkSrcBox.addItem("System Mic Only", 3);
        addAndMakeVisible(t0TalkSrcBox);

        addLabel(t0ScanDurLbl);
        t0ScanDurBox.addItem("Guided 5 s", 1);
        t0ScanDurBox.addItem("Deep 8 s (Recommended)", 2);
        t0ScanDurBox.addItem("Extended 12 s", 3);
        t0ScanDurBox.addItem("Manual", 4);
        addAndMakeVisible(t0ScanDurBox);

        addAndMakeVisible(t0AutoKeyBtn);

        // ---- TAB 1: AUTO-GAIN & CALIBRATION ----
        addLabel(t1LufsLbl);
        t1LufsBox.addItem("-16 LUFS (Dynamic / Ballad)", 1);
        t1LufsBox.addItem("-14 LUFS (Streaming Standard)", 2);
        t1LufsBox.addItem("-12 LUFS (Modern Pop / Trap)", 3);
        t1LufsBox.addItem("-10 LUFS (Loud Broadcast)", 4);
        addAndMakeVisible(t1LufsBox);

        addLabel(t1CeilLbl);
        t1CeilBox.addItem("-1.0 dBTP (Safe Streaming)", 1);
        t1CeilBox.addItem("-0.5 dBTP (Studio Loud)", 2);
        t1CeilBox.addItem("-0.3 dBTP (Max)", 3);
        addAndMakeVisible(t1CeilBox);

        addAndMakeVisible(t1LevelPresetBtn);
        addAndMakeVisible(t1BypassMatchBtn);

        addLabel(t1RefA4Lbl);
        t1RefA4Box.addItem("440 Hz (Standard)", 1);
        t1RefA4Box.addItem("432 Hz (Warm / Relaxed)", 2);
        t1RefA4Box.addItem("442 Hz (Orchestral)", 3);
        addAndMakeVisible(t1RefA4Box);

        // ---- TAB 2: VISUAL (8 SWATCH CIRCLES + 7 LANGUAGE PILLS) ----
        addLabel(t2ThemeLbl);
        for (int i = 0; i < 8; ++i)
        {
            themeSwatches[static_cast<size_t>(i)] = std::make_unique<ThemeSwatchButton>(i, [this](int idx)
            {
                selectedTheme = std::clamp(idx, 0, 7);
                setActiveTheme(selectedTheme);
                updateSwatchSelection();
                syncThemeColours();
                if (auto* p = getParentComponent())
                    p->repaint();
            });
            addAndMakeVisible(*themeSwatches[static_cast<size_t>(i)]);
        }

        addLabel(t2LangLbl);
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
                selectedLang = i;
                voxcraft::i18n::setActiveLanguage(i);
                updateLangPillStates();
                refreshLocalizedStrings();
            };
            addAndMakeVisible(btn);
        }

        addLabel(t2AnimLbl);
        t2AnimBox.addItem("Full (60 fps Fluid)", 1);
        t2AnimBox.addItem("Reduced (20 fps Eco)", 2);
        t2AnimBox.addItem("Static (Low CPU)", 3);
        addAndMakeVisible(t2AnimBox);

        addLabel(t2SizeLbl);
        t2SizeBox.addItem("Compact (1060 x 690)", 1);
        t2SizeBox.addItem("Default (1220 x 780)", 2);
        t2SizeBox.addItem("Large Studio (1380 x 870)", 3);
        addAndMakeVisible(t2SizeBox);

        addAndMakeVisible(t2TooltipsBtn);

        // ---- TAB 3: AI & VOICE (TALK) ----
        addLabel(t3ProvLbl);
        t3ProvBox.addItem("Auto (Cloud if API Key, else Offline)", 1);
        t3ProvBox.addItem("OpenAI (GPT-4.1-mini / GPT-4.1)", 2);
        t3ProvBox.addItem("Google Gemini (gemini-2.5-flash)", 3);
        t3ProvBox.addItem("Anthropic Claude (claude-sonnet-4-6)", 4);
        t3ProvBox.addItem("Custom Proxy / Cloudflare / Ollama", 5);
        t3ProvBox.addItem("Offline Smart Engine Only", 6);
        addAndMakeVisible(t3ProvBox);

        addLabel(t3KeyLbl);
        t3KeyEdit.setPasswordCharacter('*');
        t3KeyEdit.setTextToShowWhenEmpty("Gemini / OpenAI / Claude API key (optional)...", juce::Colour(0xFF7E8A9C));
        addAndMakeVisible(t3KeyEdit);

        t3ShowKeyBtn.setClickingTogglesState(true);
        t3ShowKeyBtn.onClick = [this] { t3KeyEdit.setPasswordCharacter(t3ShowKeyBtn.getToggleState() ? 0 : '*'); };
        addAndMakeVisible(t3ShowKeyBtn);

        addLabel(t3ModelLbl);
        t3ModelEdit.setTextToShowWhenEmpty("Default: gemini-2.5-flash / gpt-4.1-mini", juce::Colour(0xFF7E8A9C));
        addAndMakeVisible(t3ModelEdit);

        addLabel(t3UrlLbl);
        t3UrlEdit.setTextToShowWhenEmpty("https://your-worker.workers.dev/api/mix", juce::Colour(0xFF7E8A9C));
        addAndMakeVisible(t3UrlEdit);

        addAndMakeVisible(t3FallbackBtn);

        addLabel(t3SpeechEngLbl);
        t3SpeechEngBox.addItem("Auto (Cloud Gemini/Whisper -> OS Offline)", 1);
        t3SpeechEngBox.addItem("OS Offline Speech Only", 2);
        addAndMakeVisible(t3SpeechEngBox);

        addLabel(t3SpeechLangLbl);
        for (int i = 0; i < voxcraft::i18n::kNumLanguages; ++i)
            t3SpeechLangBox.addItem(juce::String(voxcraft::u8(voxcraft::i18n::getLanguageDisplayName(i)))
                                    + " (" + voxcraft::i18n::getLanguageIsoCode(i) + ")", i + 1);
        addAndMakeVisible(t3SpeechLangBox);

        addAndMakeVisible(t3AutoSubmitBtn);

        // ---- FOOTER BUTTONS ----
        saveBtn.onClick = [this] { saveAllAndClose(); };
        addAndMakeVisible(saveBtn);

        cancelBtn.onClick = [this]
        {
            const auto orig = processor.getPluginSettings().get();
            setActiveTheme(orig.themeIndex);
            voxcraft::i18n::setActiveLanguage(orig.uiLanguage);
            setVisible(false);
            if (changedCb) changedCb();
        };
        addAndMakeVisible(cancelBtn);

        refreshLocalizedStrings();
        syncThemeColours();
        selectTab(0);
    }

    void refreshLocalizedStrings()
    {
        titleLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setTitle), juce::dontSendNotification);
        tabBtns[0].setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setTabAudio));
        tabBtns[1].setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setTabGain));
        tabBtns[2].setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setTabVisual));
        tabBtns[3].setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setTabAi));
        saveBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setSaveBtn));
        cancelBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setCancelBtn));

        t0EngineLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setDefaultEngine), juce::dontSendNotification);
        t0Os4xBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::set4xOs));
        t0MuteTalkBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setMuteTalk));
        t0TalkSrcLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setTalkSrc), juce::dontSendNotification);
        t0ScanDurLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setScanDur), juce::dontSendNotification);
        t0AutoKeyBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setAutoKey));

        t1LufsLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setTargetLufs), juce::dontSendNotification);
        t1CeilLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setTpCeil), juce::dontSendNotification);
        t1LevelPresetBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setKeepGain));
        t1BypassMatchBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setBypassMatch));
        t1RefA4Lbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setRefA4), juce::dontSendNotification);

        t2ThemeLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setTheme), juce::dontSendNotification);
        t2AnimLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setAnimQual), juce::dontSendNotification);
        t2SizeLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setWinSize), juce::dontSendNotification);
        t2TooltipsBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setTooltips));
        t2LangLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setUiLang), juce::dontSendNotification);

        static constexpr std::array<voxcraft::i18n::StrId, 8> themeIds {
            voxcraft::i18n::StrId::theme0, voxcraft::i18n::StrId::theme1,
            voxcraft::i18n::StrId::theme2, voxcraft::i18n::StrId::theme3,
            voxcraft::i18n::StrId::theme4, voxcraft::i18n::StrId::theme5,
            voxcraft::i18n::StrId::theme6, voxcraft::i18n::StrId::theme7
        };
        for (int i = 0; i < 8; ++i)
            themeSwatches[static_cast<size_t>(i)]->setThemeTitle(voxcraft::i18n::tr(themeIds[static_cast<size_t>(i)]));

        t3ProvLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setAiProv), juce::dontSendNotification);
        t3KeyLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setApiKey), juce::dontSendNotification);
        t3ModelLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setModel), juce::dontSendNotification);
        t3UrlLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setProxyUrl), juce::dontSendNotification);
        t3FallbackBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setFallback));
        t3SpeechEngLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setSpeechEng), juce::dontSendNotification);
        t3SpeechLangLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setSpeechLang), juce::dontSendNotification);
        t3AutoSubmitBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setAutoSubmit));
        t3ShowKeyBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::setShowBtn));
    }

    void openOnTab(int tabIdx = 0)
    {
        refreshLocalizedStrings();
        loadFromProcessor();
        selectTab(std::clamp(tabIdx, 0, 3));
        setVisible(true);
        toFront(true);
    }

    void loadFromProcessor()
    {
        const auto s = processor.getPluginSettings().get();
        const auto c = processor.getAIClient().getConfig();

        t0EngineBox.setSelectedId(s.defaultEngineMode == 0 ? 1 : 2, juce::dontSendNotification);
        t0Os4xBtn.setToggleState(s.studio4xOversampling, juce::dontSendNotification);
        t0MuteTalkBtn.setToggleState(s.muteOutputDuringTalk, juce::dontSendNotification);
        t0TalkSrcBox.setSelectedId(std::clamp(s.talkInputSource + 1, 1, 3), juce::dontSendNotification);
        if      (s.voiceScanDurationSec <= 0.1f)  t0ScanDurBox.setSelectedId(4, juce::dontSendNotification);
        else if (s.voiceScanDurationSec <= 6.0f)  t0ScanDurBox.setSelectedId(1, juce::dontSendNotification);
        else if (s.voiceScanDurationSec <= 10.0f) t0ScanDurBox.setSelectedId(2, juce::dontSendNotification);
        else                                      t0ScanDurBox.setSelectedId(3, juce::dontSendNotification);
        t0AutoKeyBtn.setToggleState(s.autoApplyDetectedKey, juce::dontSendNotification);

        if      (s.targetLufs <= -15.0f) t1LufsBox.setSelectedId(1, juce::dontSendNotification);
        else if (s.targetLufs <= -13.0f) t1LufsBox.setSelectedId(2, juce::dontSendNotification);
        else if (s.targetLufs <= -11.0f) t1LufsBox.setSelectedId(3, juce::dontSendNotification);
        else                             t1LufsBox.setSelectedId(4, juce::dontSendNotification);

        if      (s.truePeakCeilingDb <= -0.8f) t1CeilBox.setSelectedId(1, juce::dontSendNotification);
        else if (s.truePeakCeilingDb <= -0.4f) t1CeilBox.setSelectedId(2, juce::dontSendNotification);
        else                                   t1CeilBox.setSelectedId(3, juce::dontSendNotification);

        t1LevelPresetBtn.setToggleState(s.autoLevelPresetSwitch, juce::dontSendNotification);
        t1BypassMatchBtn.setToggleState(s.bypassLoudnessMatch, juce::dontSendNotification);
        if      (std::abs(s.referenceA4Hz - 432.0f) < 2.0f) t1RefA4Box.setSelectedId(2, juce::dontSendNotification);
        else if (std::abs(s.referenceA4Hz - 442.0f) < 2.0f) t1RefA4Box.setSelectedId(3, juce::dontSendNotification);
        else                                                t1RefA4Box.setSelectedId(1, juce::dontSendNotification);

        selectedTheme = std::clamp(s.themeIndex, 0, 7);
        selectedLang  = std::clamp(s.uiLanguage, 0, voxcraft::i18n::kNumLanguages - 1);
        updateSwatchSelection();
        updateLangPillStates();
        t2AnimBox.setSelectedId(std::clamp(s.animationQuality + 1, 1, 3), juce::dontSendNotification);
        t2SizeBox.setSelectedId(std::clamp(s.uiSizePreset + 1, 1, 3), juce::dontSendNotification);
        t2TooltipsBtn.setToggleState(s.showTooltips, juce::dontSendNotification);

        t3ProvBox.setSelectedId(static_cast<int>(c.provider) + 1, juce::dontSendNotification);
        t3KeyEdit.setText(c.apiKey, juce::dontSendNotification);
        t3ModelEdit.setText(c.model, juce::dontSendNotification);
        t3UrlEdit.setText(c.customEndpointUrl, juce::dontSendNotification);
        t3FallbackBtn.setToggleState(c.fallbackToOfflineOnError, juce::dontSendNotification);
        t3SpeechEngBox.setSelectedId(std::clamp(s.speechEngineMode + 1, 1, 2), juce::dontSendNotification);
        t3SpeechLangBox.setSelectedId(std::clamp(s.speechLanguage + 1, 1, voxcraft::i18n::kNumLanguages), juce::dontSendNotification);
        t3AutoSubmitBtn.setToggleState(s.autoSubmitVoicePrompt, juce::dontSendNotification);
    }

    void selectTab(int idx)
    {
        activeTab = std::clamp(idx, 0, 3);
        const auto th = currentTheme();
        for (int i = 0; i < 4; ++i)
        {
            const bool sel = (i == activeTab);
            tabBtns[static_cast<size_t>(i)].setToggleState(sel, juce::dontSendNotification);
            tabBtns[static_cast<size_t>(i)].setColour(juce::TextButton::buttonColourId,
                                                      sel ? th.accentTune.withAlpha(0.32f) : th.bgCard);
            tabBtns[static_cast<size_t>(i)].setColour(juce::TextButton::textColourOffId,
                                                      sel ? th.accentTune.brighter(0.35f) : th.textMuted);
        }

        const bool a = (activeTab == 0);
        t0EngineLbl.setVisible(a); t0EngineBox.setVisible(a);
        t0Os4xBtn.setVisible(a);   t0MuteTalkBtn.setVisible(a);
        t0TalkSrcLbl.setVisible(a);t0TalkSrcBox.setVisible(a);
        t0ScanDurLbl.setVisible(a);t0ScanDurBox.setVisible(a);
        t0AutoKeyBtn.setVisible(a);

        const bool b = (activeTab == 1);
        t1LufsLbl.setVisible(b);   t1LufsBox.setVisible(b);
        t1CeilLbl.setVisible(b);   t1CeilBox.setVisible(b);
        t1LevelPresetBtn.setVisible(b); t1BypassMatchBtn.setVisible(b);
        t1RefA4Lbl.setVisible(b);  t1RefA4Box.setVisible(b);

        const bool c = (activeTab == 2);
        t2ThemeLbl.setVisible(c);
        for (auto& sw : themeSwatches)
            sw->setVisible(c);
        t2LangLbl.setVisible(c);
        for (auto& lp : langPills)
            lp.setVisible(c);
        t2AnimLbl.setVisible(c);   t2AnimBox.setVisible(c);
        t2SizeLbl.setVisible(c);   t2SizeBox.setVisible(c);
        t2TooltipsBtn.setVisible(c);

        const bool d = (activeTab == 3);
        t3ProvLbl.setVisible(d);   t3ProvBox.setVisible(d);
        t3KeyLbl.setVisible(d);    t3KeyEdit.setVisible(d); t3ShowKeyBtn.setVisible(d);
        t3ModelLbl.setVisible(d);  t3ModelEdit.setVisible(d);
        t3UrlLbl.setVisible(d);    t3UrlEdit.setVisible(d);
        t3FallbackBtn.setVisible(d);
        t3SpeechEngLbl.setVisible(d);  t3SpeechEngBox.setVisible(d);
        t3SpeechLangLbl.setVisible(d); t3SpeechLangBox.setVisible(d);
        t3AutoSubmitBtn.setVisible(d);

        resized();
        repaint();
    }

    void syncThemeColours()
    {
        const auto th = currentTheme();
        titleLbl.setColour(juce::Label::textColourId, th.textMain);
        saveBtn.setColour(juce::TextButton::buttonColourId, th.accentAI.withAlpha(0.34f));
        saveBtn.setColour(juce::TextButton::textColourOffId, th.accentAI.brighter(0.35f));
        cancelBtn.setColour(juce::TextButton::buttonColourId, th.bgElevated);
        cancelBtn.setColour(juce::TextButton::textColourOffId, th.textMain);

        for (auto* l : { &t0EngineLbl, &t0TalkSrcLbl, &t0ScanDurLbl,
                         &t1LufsLbl, &t1CeilLbl, &t1RefA4Lbl,
                         &t2ThemeLbl, &t2AnimLbl, &t2SizeLbl, &t2LangLbl,
                         &t3ProvLbl, &t3KeyLbl, &t3ModelLbl, &t3UrlLbl, &t3SpeechEngLbl, &t3SpeechLangLbl })
            l->setColour(juce::Label::textColourId, th.textMuted);

        updateLangPillStates();
        updateSwatchSelection();
        selectTab(activeTab);
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        g.setColour(juce::Colours::black.withAlpha(0.76f));
        g.fillAll();

        auto modal = getModalBounds().toFloat();
        drawGlassCard(g, modal, 18.0f, th.accentTune, true);
    }

    void resized() override
    {
        auto modal = getModalBounds().reduced(22, 16);
        titleLbl.setBounds(modal.removeFromTop(26));
        modal.removeFromTop(8);

        auto tabBar = modal.removeFromTop(30);
        const int tw = (tabBar.getWidth() - 18) / 4;
        for (int i = 0; i < 4; ++i)
            tabBtns[static_cast<size_t>(i)].setBounds(tabBar.getX() + i * (tw + 6), tabBar.getY(), tw, 30);

        modal.removeFromTop(12);

        auto btns = modal.removeFromBottom(32);
        saveBtn.setBounds(btns.removeFromRight(164));
        btns.removeFromRight(8);
        cancelBtn.setBounds(btns.removeFromRight(96));
        modal.removeFromBottom(8);

        auto row = [&](juce::Label& l, juce::Component& c, int h = 28)
        {
            auto r = modal.removeFromTop(h);
            l.setBounds(r.removeFromLeft(165));
            c.setBounds(r);
            modal.removeFromTop(8);
        };

        if (activeTab == 0)
        {
            row(t0EngineLbl, t0EngineBox);
            t0Os4xBtn.setBounds(modal.removeFromTop(26)); modal.removeFromTop(6);
            t0MuteTalkBtn.setBounds(modal.removeFromTop(26)); modal.removeFromTop(9);
            row(t0TalkSrcLbl, t0TalkSrcBox);
            row(t0ScanDurLbl, t0ScanDurBox);
            t0AutoKeyBtn.setBounds(modal.removeFromTop(26));
        }
        else if (activeTab == 1)
        {
            row(t1LufsLbl, t1LufsBox);
            row(t1CeilLbl, t1CeilBox);
            row(t1RefA4Lbl, t1RefA4Box);
            t1LevelPresetBtn.setBounds(modal.removeFromTop(26)); modal.removeFromTop(6);
            t1BypassMatchBtn.setBounds(modal.removeFromTop(26));
        }
        else if (activeTab == 2)
        {
            t2ThemeLbl.setBounds(modal.removeFromTop(16));
            modal.removeFromTop(4);
            auto swGrid = modal.removeFromTop(84);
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
            modal.removeFromTop(10);

            t2LangLbl.setBounds(modal.removeFromTop(16));
            modal.removeFromTop(4);
            auto lRow = modal.removeFromTop(28);
            const int lw = (lRow.getWidth() - 6 * 5) / 7;
            for (int i = 0; i < voxcraft::i18n::kNumLanguages; ++i)
                langPills[static_cast<size_t>(i)].setBounds(lRow.getX() + i * (lw + 5), lRow.getY(), lw, 28);
            modal.removeFromTop(10);

            row(t2AnimLbl, t2AnimBox, 26);
            row(t2SizeLbl, t2SizeBox, 26);
            t2TooltipsBtn.setBounds(modal.removeFromTop(26));
        }
        else
        {
            row(t3ProvLbl, t3ProvBox, 26);
            auto kr = modal.removeFromTop(26);
            t3KeyLbl.setBounds(kr.removeFromLeft(165));
            t3ShowKeyBtn.setBounds(kr.removeFromRight(62));
            kr.removeFromRight(5);
            t3KeyEdit.setBounds(kr);
            modal.removeFromTop(8);
            row(t3ModelLbl, t3ModelEdit, 26);
            row(t3UrlLbl, t3UrlEdit, 26);
            t3FallbackBtn.setBounds(modal.removeFromTop(24)); modal.removeFromTop(8);
            row(t3SpeechEngLbl, t3SpeechEngBox, 26);
            row(t3SpeechLangLbl, t3SpeechLangBox, 26);
            t3AutoSubmitBtn.setBounds(modal.removeFromTop(24));
        }
    }

private:
    void addLabel(juce::Label& l)
    {
        l.setFont(makeFont(11.0f, true));
        addAndMakeVisible(l);
    }

    void updateSwatchSelection()
    {
        for (int i = 0; i < 8; ++i)
            themeSwatches[static_cast<size_t>(i)]->setSelected(i == selectedTheme);
    }

    void updateLangPillStates()
    {
        const auto th = currentTheme();
        for (int i = 0; i < voxcraft::i18n::kNumLanguages; ++i)
        {
            const bool active = (i == selectedLang);
            auto& btn = langPills[static_cast<size_t>(i)];
            btn.setToggleState(active, juce::dontSendNotification);
            btn.setColour(juce::TextButton::buttonColourId, active ? th.accentTune.withAlpha(0.32f) : th.bgInput);
            btn.setColour(juce::TextButton::buttonOnColourId, th.accentTune.withAlpha(0.42f));
            btn.setColour(juce::TextButton::textColourOffId, active ? th.textMain : th.textMuted);
            btn.setColour(juce::TextButton::textColourOnId, th.textMain);
        }
    }

    void saveAllAndClose()
    {
        voxcraft::settings::PluginSettingsData s = processor.getPluginSettings().get();

        // Tab 0
        s.defaultEngineMode    = (t0EngineBox.getSelectedId() == 1) ? 0 : 1;
        s.studio4xOversampling = t0Os4xBtn.getToggleState();
        s.muteOutputDuringTalk = t0MuteTalkBtn.getToggleState();
        s.talkInputSource      = std::clamp(t0TalkSrcBox.getSelectedId() - 1, 0, 2);
        switch (t0ScanDurBox.getSelectedId())
        {
            case 1: s.voiceScanDurationSec = 5.0f;  break;
            case 3: s.voiceScanDurationSec = 12.0f; break;
            case 4: s.voiceScanDurationSec = 0.0f;  break;
            default: s.voiceScanDurationSec = 8.0f; break;
        }
        s.autoApplyDetectedKey = t0AutoKeyBtn.getToggleState();

        // Tab 1
        static constexpr std::array<float, 4> lufsMap { -16.0f, -14.0f, -12.0f, -10.0f };
        static constexpr std::array<float, 3> ceilMap { -1.0f, -0.5f, -0.3f };
        static constexpr std::array<float, 3> refMap  { 440.0f, 432.0f, 442.0f };
        s.targetLufs            = lufsMap[static_cast<size_t>(std::clamp(t1LufsBox.getSelectedId() - 1, 0, 3))];
        s.truePeakCeilingDb     = ceilMap[static_cast<size_t>(std::clamp(t1CeilBox.getSelectedId() - 1, 0, 2))];
        s.referenceA4Hz         = refMap[static_cast<size_t>(std::clamp(t1RefA4Box.getSelectedId() - 1, 0, 2))];
        s.autoLevelPresetSwitch = t1LevelPresetBtn.getToggleState();
        s.bypassLoudnessMatch   = t1BypassMatchBtn.getToggleState();

        // Tab 2
        s.themeIndex       = std::clamp(selectedTheme, 0, 7);
        s.animationQuality = std::clamp(t2AnimBox.getSelectedId() - 1, 0, 2);
        s.uiSizePreset     = std::clamp(t2SizeBox.getSelectedId() - 1, 0, 2);
        s.uiLanguage       = std::clamp(selectedLang, 0, voxcraft::i18n::kNumLanguages - 1);
        s.showTooltips     = t2TooltipsBtn.getToggleState();

        // Tab 3
        s.speechEngineMode      = std::clamp(t3SpeechEngBox.getSelectedId() - 1, 0, 1);
        s.speechLanguage        = std::clamp(t3SpeechLangBox.getSelectedId() - 1, 0, voxcraft::i18n::kNumLanguages - 1);
        s.autoSubmitVoicePrompt = t3AutoSubmitBtn.getToggleState();

        setActiveTheme(s.themeIndex);
        voxcraft::i18n::setActiveLanguage(s.uiLanguage);
        processor.applyPluginSettings(s);

        voxcraft::ai::AIConfig cfg;
        cfg.provider = static_cast<voxcraft::ai::AIProvider>(std::clamp(t3ProvBox.getSelectedId() - 1, 0, 5));
        cfg.apiKey = t3KeyEdit.getText().trim();
        cfg.model  = t3ModelEdit.getText().trim();
        cfg.customEndpointUrl = t3UrlEdit.getText().trim();
        cfg.fallbackToOfflineOnError = t3FallbackBtn.getToggleState();
        processor.getAIClient().saveConfig(cfg);

        refreshLocalizedStrings();
        setVisible(false);
        if (changedCb) changedCb();
    }

    juce::Rectangle<int> getModalBounds() const
    {
        const int w = std::min(740, std::max(360, getWidth() - 36));
        const int h = std::min(510, std::max(320, getHeight() - 36));
        return juce::Rectangle<int>((getWidth() - w) / 2, (getHeight() - h) / 2, w, h);
    }

    VoxCraftAudioProcessor& processor;
    std::function<void()> changedCb;
    int activeTab = 0;
    int selectedTheme = 0;
    int selectedLang = 0;

    juce::Label titleLbl;
    std::array<juce::TextButton, 4> tabBtns;

    // Tab 0
    juce::Label t0EngineLbl, t0TalkSrcLbl, t0ScanDurLbl;
    juce::ComboBox t0EngineBox, t0TalkSrcBox, t0ScanDurBox;
    juce::ToggleButton t0Os4xBtn, t0MuteTalkBtn, t0AutoKeyBtn;

    // Tab 1
    juce::Label t1LufsLbl, t1CeilLbl, t1RefA4Lbl;
    juce::ComboBox t1LufsBox, t1CeilBox, t1RefA4Box;
    juce::ToggleButton t1LevelPresetBtn, t1BypassMatchBtn;

    // Tab 2
    juce::Label t2ThemeLbl, t2AnimLbl, t2SizeLbl, t2LangLbl;
    std::array<std::unique_ptr<ThemeSwatchButton>, 8> themeSwatches;
    std::array<juce::TextButton, voxcraft::i18n::kNumLanguages> langPills;
    juce::ComboBox t2AnimBox, t2SizeBox;
    juce::ToggleButton t2TooltipsBtn;

    // Tab 3
    juce::Label t3ProvLbl, t3KeyLbl, t3ModelLbl, t3UrlLbl, t3SpeechEngLbl, t3SpeechLangLbl;
    juce::ComboBox t3ProvBox, t3SpeechEngBox, t3SpeechLangBox;
    juce::TextEditor t3KeyEdit, t3ModelEdit, t3UrlEdit;
    juce::TextButton t3ShowKeyBtn;
    juce::ToggleButton t3FallbackBtn, t3AutoSubmitBtn;

    juce::TextButton saveBtn, cancelBtn;
};

} // namespace voxcraft::ui
