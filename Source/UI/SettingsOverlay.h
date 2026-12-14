#pragma once

#include "VoxCraftLookAndFeel.h"
#include "../PluginProcessor.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <functional>

namespace voxcraft::ui
{

// Complete 4-Tab Pro Settings Modal: Audio/Engine | Auto-Gain/Tuning | Visual/Theme | AI/Talk
class SettingsOverlay : public juce::Component
{
public:
    SettingsOverlay(VoxCraftAudioProcessor& proc,
                    std::function<void()> onSettingsChanged)
        : processor(proc),
          changedCb(std::move(onSettingsChanged))
    {
        titleLbl.setText(voxcraft::u8("DEFINI\xc3\x87\xc3\x95" "ES DO VOXCRAFT AI 3.0"), juce::dontSendNotification);
        titleLbl.setFont(makeFont(15.5f, true));
        addAndMakeVisible(titleLbl);

        static const std::array<const char*, 4> tabTitles {{
            "Audio & Motor", "Auto-Gain & Tom", "Visual & Tema", "IA & Voz (TALK)"
        }};
        for (int i = 0; i < 4; ++i)
        {
            tabBtns[static_cast<size_t>(i)].setButtonText(tabTitles[static_cast<size_t>(i)]);
            tabBtns[static_cast<size_t>(i)].setClickingTogglesState(false);
            tabBtns[static_cast<size_t>(i)].onClick = [this, i] { selectTab(i); };
            addAndMakeVisible(tabBtns[static_cast<size_t>(i)]);
        }

        // ---- TAB 0: AUDIO & MOTOR ----
        addLabel(t0EngineLbl, "Motor Padrao:");
        t0EngineBox.addItem("Live (Baixa Latencia ~22ms)", 1);
        t0EngineBox.addItem("Studio HQ (Maxima Qualidade + 4x OS)", 2);
        addAndMakeVisible(t0EngineBox);

        t0Os4xBtn.setButtonText(voxcraft::u8("Usar 4x Oversampling em Tape & Exciter no modo Studio HQ"));
        addAndMakeVisible(t0Os4xBtn);

        t0MuteTalkBtn.setButtonText(voxcraft::u8("Silenciar retorno de voz enquanto TALK est\xc3\xa1 ativo"));
        addAndMakeVisible(t0MuteTalkBtn);

        addLabel(t0TalkSrcLbl, "Captura de Voz (TALK):");
        t0TalkSrcBox.addItem("Auto (Canal DAW -> Mic Sistema)", 1);
        t0TalkSrcBox.addItem("Apenas Entrada do Canal DAW", 2);
        t0TalkSrcBox.addItem("Apenas Microfone do Sistema", 3);
        addAndMakeVisible(t0TalkSrcBox);

        addLabel(t0ScanDurLbl, "Analise Vocal:");
        t0ScanDurBox.addItem("Guiada 5 segundos", 1);
        t0ScanDurBox.addItem("Profunda 8 segundos (Recomendado)", 2);
        t0ScanDurBox.addItem("Estendida 12 segundos", 3);
        t0ScanDurBox.addItem("Livre (Ate clicares Concluir)", 4);
        addAndMakeVisible(t0ScanDurBox);

        t0AutoKeyBtn.setButtonText(voxcraft::u8("Aplicar automaticamente o Tom detetado ao concluir an\xc3\xa1lise"));
        addAndMakeVisible(t0AutoKeyBtn);

        // ---- TAB 1: AUTO-GAIN & CALIBRACAO ----
        addLabel(t1LufsLbl, "Volume Alvo Auto-Gain:");
        t1LufsBox.addItem("-16 LUFS (Dinamico / Balada)", 1);
        t1LufsBox.addItem("-14 LUFS (Padrao Estereo / Streaming)", 2);
        t1LufsBox.addItem("-12 LUFS (Pop / Trap Alto)", 3);
        t1LufsBox.addItem("-10 LUFS (Broadcast / Agressivo)", 4);
        addAndMakeVisible(t1LufsBox);

        addLabel(t1CeilLbl, "Teto True-Peak Limiter:");
        t1CeilBox.addItem("-1.0 dBTP (Seguro Streaming)", 1);
        t1CeilBox.addItem("-0.5 dBTP (Estudio Alto)", 2);
        t1CeilBox.addItem("-0.3 dBTP (Maximo)", 3);
        addAndMakeVisible(t1CeilBox);

        t1LevelPresetBtn.setButtonText(voxcraft::u8("Manter calibra\xc3\xa7\xc3\xa3o Auto-Gain ao trocar presets"));
        addAndMakeVisible(t1LevelPresetBtn);

        t1BypassMatchBtn.setButtonText(voxcraft::u8("Equalizar volume do BYPASS para compara\xc3\xa7\xc3\xa3o justa"));
        addAndMakeVisible(t1BypassMatchBtn);

        addLabel(t1RefA4Lbl, "Afinacao A4 Referencia:");
        t1RefA4Box.addItem("440 Hz (Padrao Internacional)", 1);
        t1RefA4Box.addItem("432 Hz (Suave)", 2);
        t1RefA4Box.addItem("442 Hz (Orquestral)", 3);
        addAndMakeVisible(t1RefA4Box);

        // ---- TAB 2: VISUAL & TEMA ----
        addLabel(t2ThemeLbl, "Tema Visual:");
        t2ThemeBox.addItem("Boutique Neon Cream (Padrao)", 1);
        t2ThemeBox.addItem("Midnight Neon Studio", 2);
        t2ThemeBox.addItem("Sunset Analog Gold", 3);
        t2ThemeBox.onChange = [this]
        {
            setActiveTheme(std::max(0, t2ThemeBox.getSelectedId() - 1));
            syncThemeColours();
            if (auto* p = getParentComponent())
                p->repaint();
        };
        addAndMakeVisible(t2ThemeBox);

        addLabel(t2AnimLbl, "Qualidade Animacoes:");
        t2AnimBox.addItem("Completa (60 fps fluidos)", 1);
        t2AnimBox.addItem("Leve (20 fps / Poupa CPU)", 2);
        t2AnimBox.addItem("Estatica (Sem movimento)", 3);
        addAndMakeVisible(t2AnimBox);

        addLabel(t2SizeLbl, "Tamanho da Janela:");
        t2SizeBox.addItem("Compacto (1040 x 670)", 1);
        t2SizeBox.addItem("Padrao (1200 x 760)", 2);
        t2SizeBox.addItem("Estudio Grande (1360 x 840)", 3);
        addAndMakeVisible(t2SizeBox);

        t2TooltipsBtn.setButtonText("Mostrar dicas (tooltips) nos controlos");
        addAndMakeVisible(t2TooltipsBtn);

        addLabel(t2LangLbl, "Idioma Principal:");
        t2LangBox.addItem("Portugues (PT-PT)", 1);
        t2LangBox.addItem("English", 2);
        addAndMakeVisible(t2LangBox);

        // ---- TAB 3: IA & VOZ (TALK) ----
        addLabel(t3ProvLbl, "Fornecedor IA:");
        t3ProvBox.addItem("Auto (Cloud se houver API Key, senao Offline)", 1);
        t3ProvBox.addItem("OpenAI (GPT-4.1-mini / GPT-4.1)", 2);
        t3ProvBox.addItem("Google Gemini (gemini-2.5-flash)", 3);
        t3ProvBox.addItem("Anthropic Claude (claude-sonnet-4-6)", 4);
        t3ProvBox.addItem("Custom Proxy / Cloudflare / Ollama", 5);
        t3ProvBox.addItem("Offline Smart Engine Only", 6);
        addAndMakeVisible(t3ProvBox);

        addLabel(t3KeyLbl, "API Key (Cloud/Voz):");
        t3KeyEdit.setPasswordCharacter('*');
        t3KeyEdit.setTextToShowWhenEmpty("Cola aqui a tua Gemini/OpenAI/Claude key (opcional)...", juce::Colour(0xFF7E8A9C));
        addAndMakeVisible(t3KeyEdit);

        t3ShowKeyBtn.setButtonText("Ver");
        t3ShowKeyBtn.setClickingTogglesState(true);
        t3ShowKeyBtn.onClick = [this] { t3KeyEdit.setPasswordCharacter(t3ShowKeyBtn.getToggleState() ? 0 : '*'); };
        addAndMakeVisible(t3ShowKeyBtn);

        addLabel(t3ModelLbl, "Modelo IA (opcional):");
        t3ModelEdit.setTextToShowWhenEmpty("Default: gemini-2.5-flash / gpt-4.1-mini", juce::Colour(0xFF7E8A9C));
        addAndMakeVisible(t3ModelEdit);

        addLabel(t3UrlLbl, "Custom Proxy URL:");
        t3UrlEdit.setTextToShowWhenEmpty("https://your-worker.workers.dev/api/mix", juce::Colour(0xFF7E8A9C));
        addAndMakeVisible(t3UrlEdit);

        t3FallbackBtn.setButtonText(voxcraft::u8("Usar Motor Offline se a Cloud falhar ou estiver sem rede"));
        addAndMakeVisible(t3FallbackBtn);

        addLabel(t3SpeechEngLbl, "Motor Ditado (TALK):");
        t3SpeechEngBox.addItem("Auto (Cloud Gemini/Whisper -> Windows Offline)", 1);
        t3SpeechEngBox.addItem("Apenas Sistema Offline", 2);
        addAndMakeVisible(t3SpeechEngBox);

        addLabel(t3SpeechLangLbl, "Idioma do Microfone:");
        t3SpeechLangBox.addItem("Portugues (pt-PT)", 1);
        t3SpeechLangBox.addItem("Portugues (pt-BR)", 2);
        t3SpeechLangBox.addItem("English (en-US)", 3);
        addAndMakeVisible(t3SpeechLangBox);

        t3AutoSubmitBtn.setButtonText(voxcraft::u8("Aplicar Mix IA automaticamente ao terminar de ditar"));
        addAndMakeVisible(t3AutoSubmitBtn);

        // ---- FOOTER BUTTONS ----
        saveBtn.setButtonText("Guardar Definicoes");
        saveBtn.onClick = [this] { saveAllAndClose(); };
        addAndMakeVisible(saveBtn);

        cancelBtn.setButtonText("Cancelar");
        cancelBtn.onClick = [this]
        {
            // Restore original theme if cancelled
            setActiveTheme(processor.getPluginSettings().get().themeIndex);
            setVisible(false);
            if (changedCb) changedCb();
        };
        addAndMakeVisible(cancelBtn);

        syncThemeColours();
        selectTab(0);
    }

    void openOnTab(int tabIdx = 0)
    {
        loadFromProcessor();
        selectTab(std::clamp(tabIdx, 0, 3));
        setVisible(true);
        toFront(true);
    }

    void loadFromProcessor()
    {
        const auto s = processor.getPluginSettings().get();
        const auto c = processor.getAIClient().getConfig();

        // Tab 0
        t0EngineBox.setSelectedId(s.defaultEngineMode == 0 ? 1 : 2, juce::dontSendNotification);
        t0Os4xBtn.setToggleState(s.studio4xOversampling, juce::dontSendNotification);
        t0MuteTalkBtn.setToggleState(s.muteOutputDuringTalk, juce::dontSendNotification);
        t0TalkSrcBox.setSelectedId(std::clamp(s.talkInputSource + 1, 1, 3), juce::dontSendNotification);
        if      (s.voiceScanDurationSec <= 0.1f)  t0ScanDurBox.setSelectedId(4, juce::dontSendNotification);
        else if (s.voiceScanDurationSec <= 6.0f)  t0ScanDurBox.setSelectedId(1, juce::dontSendNotification);
        else if (s.voiceScanDurationSec <= 10.0f) t0ScanDurBox.setSelectedId(2, juce::dontSendNotification);
        else                                      t0ScanDurBox.setSelectedId(3, juce::dontSendNotification);
        t0AutoKeyBtn.setToggleState(s.autoApplyDetectedKey, juce::dontSendNotification);

        // Tab 1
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

        // Tab 2
        t2ThemeBox.setSelectedId(std::clamp(s.themeIndex + 1, 1, 3), juce::dontSendNotification);
        t2AnimBox.setSelectedId(std::clamp(s.animationQuality + 1, 1, 3), juce::dontSendNotification);
        t2SizeBox.setSelectedId(std::clamp(s.uiSizePreset + 1, 1, 3), juce::dontSendNotification);
        t2TooltipsBtn.setToggleState(s.showTooltips, juce::dontSendNotification);
        t2LangBox.setSelectedId(std::clamp(s.uiLanguage + 1, 1, 2), juce::dontSendNotification);

        // Tab 3
        t3ProvBox.setSelectedId(static_cast<int>(c.provider) + 1, juce::dontSendNotification);
        t3KeyEdit.setText(c.apiKey, juce::dontSendNotification);
        t3ModelEdit.setText(c.model, juce::dontSendNotification);
        t3UrlEdit.setText(c.customEndpointUrl, juce::dontSendNotification);
        t3FallbackBtn.setToggleState(c.fallbackToOfflineOnError, juce::dontSendNotification);
        t3SpeechEngBox.setSelectedId(std::clamp(s.speechEngineMode + 1, 1, 2), juce::dontSendNotification);
        t3SpeechLangBox.setSelectedId(std::clamp(s.speechLanguage + 1, 1, 3), juce::dontSendNotification);
        t3AutoSubmitBtn.setToggleState(s.autoSubmitVoicePrompt, juce::dontSendNotification);
    }

    void selectTab(int idx)
    {
        activeTab = std::clamp(idx, 0, 3);
        const auto th = currentTheme();
        for (int i = 0; i < 4; ++i)
        {
            const bool sel = (i == activeTab);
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
        t2ThemeLbl.setVisible(c);  t2ThemeBox.setVisible(c);
        t2AnimLbl.setVisible(c);   t2AnimBox.setVisible(c);
        t2SizeLbl.setVisible(c);   t2SizeBox.setVisible(c);
        t2TooltipsBtn.setVisible(c);
        t2LangLbl.setVisible(c);   t2LangBox.setVisible(c);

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
        saveBtn.setColour(juce::TextButton::buttonColourId, th.accentAI.withAlpha(0.32f));
        saveBtn.setColour(juce::TextButton::textColourOffId, th.accentAI.brighter(0.35f));
        for (auto* l : { &t0EngineLbl, &t0TalkSrcLbl, &t0ScanDurLbl,
                         &t1LufsLbl, &t1CeilLbl, &t1RefA4Lbl,
                         &t2ThemeLbl, &t2AnimLbl, &t2SizeLbl, &t2LangLbl,
                         &t3ProvLbl, &t3KeyLbl, &t3ModelLbl, &t3UrlLbl, &t3SpeechEngLbl, &t3SpeechLangLbl })
            l->setColour(juce::Label::textColourId, th.textMuted);

        selectTab(activeTab);
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        g.setColour(juce::Colours::black.withAlpha(0.76f));
        g.fillAll();

        auto modal = getModalBounds().toFloat();
        drawGlassCard(g, modal, 14.0f, th.accentTune, true);
    }

    void resized() override
    {
        auto modal = getModalBounds().reduced(22, 18);
        titleLbl.setBounds(modal.removeFromTop(26));
        modal.removeFromTop(8);

        auto tabBar = modal.removeFromTop(30);
        const int tw = (tabBar.getWidth() - 18) / 4;
        for (int i = 0; i < 4; ++i)
            tabBtns[static_cast<size_t>(i)].setBounds(tabBar.getX() + i * (tw + 6), tabBar.getY(), tw, 30);

        modal.removeFromTop(14);
        auto btns = modal.removeFromBottom(32);
        saveBtn.setBounds(btns.removeFromRight(154));
        btns.removeFromRight(8);
        cancelBtn.setBounds(btns.removeFromRight(92));
        modal.removeFromBottom(8);

        auto row = [&](juce::Label& l, juce::Component& c, int h = 28)
        {
            auto r = modal.removeFromTop(h);
            l.setBounds(r.removeFromLeft(165));
            c.setBounds(r);
            modal.removeFromTop(9);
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
            row(t2ThemeLbl, t2ThemeBox);
            row(t2AnimLbl, t2AnimBox);
            row(t2SizeLbl, t2SizeBox);
            row(t2LangLbl, t2LangBox);
            t2TooltipsBtn.setBounds(modal.removeFromTop(26));
        }
        else
        {
            row(t3ProvLbl, t3ProvBox, 26);
            auto kr = modal.removeFromTop(26);
            t3KeyLbl.setBounds(kr.removeFromLeft(165));
            t3ShowKeyBtn.setBounds(kr.removeFromRight(56));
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
    void addLabel(juce::Label& l, const char* txt)
    {
        l.setText(voxcraft::u8(txt), juce::dontSendNotification);
        l.setFont(makeFont(11.5f, true));
        addAndMakeVisible(l);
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
        s.themeIndex       = std::clamp(t2ThemeBox.getSelectedId() - 1, 0, 2);
        s.animationQuality = std::clamp(t2AnimBox.getSelectedId() - 1, 0, 2);
        s.uiSizePreset     = std::clamp(t2SizeBox.getSelectedId() - 1, 0, 2);
        s.uiLanguage       = std::clamp(t2LangBox.getSelectedId() - 1, 0, 1);
        s.showTooltips     = t2TooltipsBtn.getToggleState();

        // Tab 3
        s.speechEngineMode      = std::clamp(t3SpeechEngBox.getSelectedId() - 1, 0, 1);
        s.speechLanguage        = std::clamp(t3SpeechLangBox.getSelectedId() - 1, 0, 2);
        s.autoSubmitVoicePrompt = t3AutoSubmitBtn.getToggleState();

        setActiveTheme(s.themeIndex);
        processor.applyPluginSettings(s);

        voxcraft::ai::AIConfig cfg;
        cfg.provider = static_cast<voxcraft::ai::AIProvider>(std::clamp(t3ProvBox.getSelectedId() - 1, 0, 5));
        cfg.apiKey = t3KeyEdit.getText().trim();
        cfg.model  = t3ModelEdit.getText().trim();
        cfg.customEndpointUrl = t3UrlEdit.getText().trim();
        cfg.fallbackToOfflineOnError = t3FallbackBtn.getToggleState();
        processor.getAIClient().saveConfig(cfg);

        setVisible(false);
        if (changedCb) changedCb();
    }

    juce::Rectangle<int> getModalBounds() const
    {
        const int w = std::min(680, getWidth() - 36);
        const int h = std::min(460, getHeight() - 36);
        return juce::Rectangle<int>((getWidth() - w) / 2, (getHeight() - h) / 2, w, h);
    }

    VoxCraftAudioProcessor& processor;
    std::function<void()> changedCb;
    int activeTab = 0;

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
    juce::ComboBox t2ThemeBox, t2AnimBox, t2SizeBox, t2LangBox;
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
