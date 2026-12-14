#pragma once

#include "VoxCraftLookAndFeel.h"
#include "../AI/AIMixClient.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace voxcraft::ui
{

class SettingsOverlay : public juce::Component
{
public:
    explicit SettingsOverlay(voxcraft::ai::AIMixClient& client, std::function<void()> onClosed)
        : aiClient(client), closedCb(std::move(onClosed))
    {
        titleLbl.setText("CONFIGURAÇÃO DA IA (VOXCRAFT BUDDY)", juce::dontSendNotification);
        titleLbl.setFont(makeFont(15.0f, true));
        titleLbl.setColour(juce::Label::textColourId, palette::textMain);
        addAndMakeVisible(titleLbl);

        helpLbl.setText(
            "Auto deteta automaticamente a API Key (AIza=Gemini, sk-ant=Claude, sk-=OpenAI) ou usa o Motor Offline.\n"
            "Recomendado: OpenAI (gpt-4.1-mini) ou Google Gemini (gemini-2.5-flash, gratuito no Google AI Studio).\n"
            "Para uso comercial futuro, aponta Custom Proxy para o teu Cloudflare Worker (/api/mix).",
            juce::dontSendNotification);
        helpLbl.setFont(makeFont(11.5f));
        helpLbl.setColour(juce::Label::textColourId, palette::textMuted);
        addAndMakeVisible(helpLbl);

        provLbl.setText("Provider:", juce::dontSendNotification);
        provLbl.setFont(makeFont(12.0f, true));
        addAndMakeVisible(provLbl);

        providerBox.addItem("Auto (Cloud if Key set, else Offline)", 1);
        providerBox.addItem("OpenAI (GPT-4.1-mini / GPT-4.1)", 2);
        providerBox.addItem("Google Gemini (gemini-2.5-flash)", 3);
        providerBox.addItem("Anthropic Claude (claude-sonnet-4-6)", 4);
        providerBox.addItem("Custom Proxy / Cloudflare / Ollama", 5);
        providerBox.addItem("Offline Smart Engine Only", 6);
        addAndMakeVisible(providerBox);

        keyLbl.setText("API Key:", juce::dontSendNotification);
        keyLbl.setFont(makeFont(12.0f, true));
        addAndMakeVisible(keyLbl);

        apiKeyEdit.setPasswordCharacter('*');
        apiKeyEdit.setTextToShowWhenEmpty("Cola aqui a tua API key (opcional se usares Offline)...", palette::textDim);
        addAndMakeVisible(apiKeyEdit);

        showKeyBtn.setButtonText("Show");
        showKeyBtn.setClickingTogglesState(true);
        showKeyBtn.onClick = [this]
        {
            apiKeyEdit.setPasswordCharacter(showKeyBtn.getToggleState() ? 0 : '*');
        };
        addAndMakeVisible(showKeyBtn);

        modelLbl.setText("Model (opcional):", juce::dontSendNotification);
        modelLbl.setFont(makeFont(12.0f, true));
        addAndMakeVisible(modelLbl);

        modelEdit.setTextToShowWhenEmpty("Default: gpt-4.1-mini / gemini-2.5-flash / claude-sonnet-4-6", palette::textDim);
        addAndMakeVisible(modelEdit);

        urlLbl.setText("Custom Endpoint URL:", juce::dontSendNotification);
        urlLbl.setFont(makeFont(12.0f, true));
        addAndMakeVisible(urlLbl);

        urlEdit.setTextToShowWhenEmpty("https://your-worker.workers.dev/api/mix  (ou http://localhost:11434/v1/chat/completions)", palette::textDim);
        addAndMakeVisible(urlEdit);

        fallbackBtn.setButtonText("Usar Motor Offline automaticamente se a Cloud falhar ou estiver sem internet");
        fallbackBtn.setToggleState(true, juce::dontSendNotification);
        addAndMakeVisible(fallbackBtn);

        saveBtn.setButtonText("Guardar");
        saveBtn.setColour(juce::TextButton::buttonColourId, palette::accentAI.withAlpha(0.28f));
        saveBtn.setColour(juce::TextButton::textColourOffId, palette::accentAI.brighter(0.3f));
        saveBtn.onClick = [this]
        {
            voxcraft::ai::AIConfig cfg;
            cfg.provider = static_cast<voxcraft::ai::AIProvider>(std::clamp(providerBox.getSelectedId() - 1, 0, 5));
            cfg.apiKey = apiKeyEdit.getText().trim();
            cfg.model  = modelEdit.getText().trim();
            cfg.customEndpointUrl = urlEdit.getText().trim();
            cfg.fallbackToOfflineOnError = fallbackBtn.getToggleState();
            aiClient.saveConfig(cfg);
            setVisible(false);
            if (closedCb) closedCb();
        };
        addAndMakeVisible(saveBtn);

        cancelBtn.setButtonText("Fechar");
        cancelBtn.onClick = [this]
        {
            setVisible(false);
            if (closedCb) closedCb();
        };
        addAndMakeVisible(cancelBtn);
    }

    void loadFromClient()
    {
        const auto cfg = aiClient.getConfig();
        providerBox.setSelectedId(static_cast<int>(cfg.provider) + 1, juce::dontSendNotification);
        apiKeyEdit.setText(cfg.apiKey, juce::dontSendNotification);
        modelEdit.setText(cfg.model, juce::dontSendNotification);
        urlEdit.setText(cfg.customEndpointUrl, juce::dontSendNotification);
        fallbackBtn.setToggleState(cfg.fallbackToOfflineOnError, juce::dontSendNotification);
    }

    void paint(juce::Graphics& g) override
    {
        g.setColour(juce::Colours::black.withAlpha(0.72f));
        g.fillAll();

        auto modal = getModalBounds().toFloat();
        g.setColour(palette::bgPanel);
        g.fillRoundedRectangle(modal, 12.0f);
        g.setColour(palette::accentTune.withAlpha(0.65f));
        g.drawRoundedRectangle(modal, 12.0f, 1.5f);
    }

    void resized() override
    {
        auto modal = getModalBounds().reduced(22);

        titleLbl.setBounds(modal.removeFromTop(26));
        modal.removeFromTop(6);
        helpLbl.setBounds(modal.removeFromTop(52));
        modal.removeFromTop(10);

        auto row = [&](juce::Label& l, juce::Component& c, int h = 30)
        {
            auto r = modal.removeFromTop(h);
            l.setBounds(r.removeFromLeft(155));
            c.setBounds(r);
            modal.removeFromTop(10);
        };

        row(provLbl, providerBox);

        auto kr = modal.removeFromTop(30);
        keyLbl.setBounds(kr.removeFromLeft(155));
        showKeyBtn.setBounds(kr.removeFromRight(62));
        kr.removeFromRight(6);
        apiKeyEdit.setBounds(kr);
        modal.removeFromTop(10);

        row(modelLbl, modelEdit);
        row(urlLbl, urlEdit);

        fallbackBtn.setBounds(modal.removeFromTop(28));

        auto btns = modal.removeFromBottom(32);
        saveBtn.setBounds(btns.removeFromRight(110));
        btns.removeFromRight(8);
        cancelBtn.setBounds(btns.removeFromRight(95));
    }

private:
    juce::Rectangle<int> getModalBounds() const
    {
        const int w = std::min(620, getWidth() - 40);
        const int h = std::min(400, getHeight() - 40);
        return getLocalBounds().withSizeKeepingCentre(w, h);
    }

    voxcraft::ai::AIMixClient& aiClient;
    std::function<void()> closedCb;

    juce::Label titleLbl, helpLbl, provLbl, keyLbl, modelLbl, urlLbl;
    juce::ComboBox providerBox;
    juce::TextEditor apiKeyEdit, modelEdit, urlEdit;
    juce::TextButton showKeyBtn, saveBtn, cancelBtn;
    juce::ToggleButton fallbackBtn;
};

} // namespace voxcraft::ui
