#pragma once

#include "VoxCraftLookAndFeel.h"
#include "../PluginProcessor.h"
#include "../Settings/Localization.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <array>
#include <functional>
#include <memory>
#include <vector>

namespace voxcraft::ui
{

// Modern 2-Pane Preset Browser Modal with Scrollable Category Sidebar + Vibe Chips + 3D Cards + DSP Badges
class PresetBrowserOverlay : public juce::Component
{
public:
    enum class VibeFilter
    {
        All = 0,
        Natural,
        HardTune,
        Dark,
        Bright,
        LoFi,
        Wide
    };

    PresetBrowserOverlay(VoxCraftAudioProcessor& proc,
                         std::function<void(const juce::String&)> onPresetApplied,
                         std::function<void()> onClosed)
        : processor(proc),
          appliedCb(std::move(onPresetApplied)),
          closedCb(std::move(onClosed))
    {
        titleLbl.setFont(makeFont(16.0f, true));
        addAndMakeVisible(titleLbl);

        favHintLbl.setFont(makeFont(10.0f, false));
        favHintLbl.setJustificationType(juce::Justification::centredRight);
        addAndMakeVisible(favHintLbl);

        searchEdit.setMultiLine(false);
        searchEdit.setReturnKeyStartsNewLine(false);
        searchEdit.setFont(makeFont(12.2f));
        searchEdit.onTextChange = [this] { rebuildCards(); };
        addAndMakeVisible(searchEdit);

        closeBtn.onClick = [this] { closeBrowser(); };
        addAndMakeVisible(closeBtn);

        // 7 Vibe Filter Chips
        for (int i = 0; i < 7; ++i)
        {
            vibeBtns[static_cast<size_t>(i)].setClickingTogglesState(false);
            vibeBtns[static_cast<size_t>(i)].onClick = [this, i]
            {
                activeVibe = static_cast<VibeFilter>(i);
                updateVibeButtonStates();
                rebuildCards();
            };
            addAndMakeVisible(vibeBtns[static_cast<size_t>(i)]);
        }

        // Scrollable Left Category Sidebar
        catViewport.setViewedComponent(&catContent, false);
        catViewport.setScrollBarsShown(true, false);
        addAndMakeVisible(catViewport);

        // Scrollable Right Preset Cards Grid
        viewport.setViewedComponent(&gridContent, false);
        viewport.setScrollBarsShown(true, false);
        addAndMakeVisible(viewport);

        emptyLbl.setFont(makeFont(12.5f, true));
        emptyLbl.setJustificationType(juce::Justification::centred);
        gridContent.addChildComponent(emptyLbl);

        refreshLocalizedStrings();
        syncThemeColours();
        refreshCatalog();
    }

    void refreshLocalizedStrings()
    {
        titleLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::pbTitle), juce::dontSendNotification);
        favHintLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::pbFavHint), juce::dontSendNotification);
        closeBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::pbClose));
        emptyLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::pbEmpty), juce::dontSendNotification);
        searchEdit.setTextToShowWhenEmpty(voxcraft::i18n::tr(voxcraft::i18n::StrId::pbSearchHint),
                                          currentTheme().textDim);

        static constexpr std::array<voxcraft::i18n::StrId, 7> vibeIds {
            voxcraft::i18n::StrId::pbFilterAll,
            voxcraft::i18n::StrId::pbFilterNatural,
            voxcraft::i18n::StrId::pbFilterHard,
            voxcraft::i18n::StrId::pbFilterDark,
            voxcraft::i18n::StrId::pbFilterBright,
            voxcraft::i18n::StrId::pbFilterLoFi,
            voxcraft::i18n::StrId::pbFilterWide
        };
        for (size_t i = 0; i < 7; ++i)
            vibeBtns[i].setButtonText(voxcraft::i18n::tr(vibeIds[i]));

        rebuildCategories();
    }

    void syncThemeColours()
    {
        const auto th = currentTheme();
        titleLbl.setColour(juce::Label::textColourId, th.textMain);
        favHintLbl.setColour(juce::Label::textColourId, th.amberWarn.withAlpha(0.9f));
        emptyLbl.setColour(juce::Label::textColourId, th.textMuted);

        searchEdit.setColour(juce::TextEditor::backgroundColourId, th.bgDeep);
        searchEdit.setColour(juce::TextEditor::textColourId, th.textMain);
        searchEdit.setColour(juce::TextEditor::outlineColourId, th.borderLight);
        searchEdit.setTextToShowWhenEmpty(voxcraft::i18n::tr(voxcraft::i18n::StrId::pbSearchHint), th.textDim);

        closeBtn.setColour(juce::TextButton::buttonColourId, th.bgElevated);
        closeBtn.setColour(juce::TextButton::textColourOffId, th.textMain);

        updateVibeButtonStates();
        updateCategoryButtonStates();
        for (auto& c : cards)
            c->repaint();
        repaint();
    }

    void refreshCatalog()
    {
        rebuildCategories();
        rebuildCards();
    }

    void openBrowser()
    {
        refreshLocalizedStrings();
        refreshCatalog();
        setVisible(true);
        toFront(true);
        searchEdit.grabKeyboardFocus();
    }

    void closeBrowser()
    {
        setVisible(false);
        if (closedCb) closedCb();
    }

    void setSelectedCategoryKey(const juce::String& catKey)
    {
        selectedCategory = catKey;
        updateCategoryButtonStates();
        rebuildCards();
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (! getModalBounds().contains(e.getPosition()))
            closeBrowser();
    }

    void paint(juce::Graphics& g) override
    {
        const auto th = currentTheme();
        g.setColour(juce::Colours::black.withAlpha(0.76f));
        g.fillAll();

        auto modal = getModalBounds().toFloat();
        drawGlassCard(g, modal, 18.0f, th.accentAI, true);

        // Left Sidebar Background Well
        auto sb = sidebarBounds.toFloat();
        g.setColour(th.bgDeep.withAlpha(0.75f));
        g.fillRoundedRectangle(sb, 12.0f);
        g.setColour(th.border.withAlpha(0.65f));
        g.drawRoundedRectangle(sb, 12.0f, 1.0f);
    }

    void resized() override
    {
        auto modal = getModalBounds().reduced(20, 16);

        // Header Row
        auto topBar = modal.removeFromTop(28);
        closeBtn.setBounds(topBar.removeFromRight(84));
        topBar.removeFromRight(10);
        favHintLbl.setBounds(topBar.removeFromRight(230));
        titleLbl.setBounds(topBar);
        modal.removeFromTop(10);

        // 2-Pane Split: Left Category Sidebar + Right Browser Workspace
        sidebarBounds = modal.removeFromLeft(std::min(212, std::max(165, modal.getWidth() / 4)));
        catViewport.setBounds(sidebarBounds.reduced(6, 6));
        layoutCategoryButtons();

        modal.removeFromLeft(12);

        // Search Bar
        searchEdit.setBounds(modal.removeFromTop(30));
        modal.removeFromTop(8);

        // 7 Vibe Filter Chips
        auto chipRow = modal.removeFromTop(25);
        const int vw = (chipRow.getWidth() - 6 * 5) / 7;
        for (int i = 0; i < 7; ++i)
            vibeBtns[static_cast<size_t>(i)].setBounds(chipRow.getX() + i * (vw + 5), chipRow.getY(), vw, 25);
        modal.removeFromTop(8);

        viewport.setBounds(modal);
        layoutCards();
        emptyLbl.setBounds(0, 44, std::max(200, viewport.getWidth()), 36);
    }

private:
    class PresetCard : public juce::Component
    {
    public:
        PresetCard(const voxcraft::presets::Preset& p,
                   bool active,
                   bool fav,
                   std::function<void(const voxcraft::presets::Preset&)> onPick,
                   std::function<void(const juce::String&)> onToggleFav,
                   std::function<void(const juce::String&)> onDeleteUser)
            : preset(p),
              isCurrent(active),
              isFavorite(fav),
              pickCb(std::move(onPick)),
              favCb(std::move(onToggleFav)),
              delCb(std::move(onDeleteUser))
        {
            setMouseCursor(juce::MouseCursor::PointingHandCursor);

            favBtn.setButtonText(isFavorite ? voxcraft::u8("\xe2\x98\x85") : voxcraft::u8("\xe2\x98\x86"));
            favBtn.setClickingTogglesState(false);
            favBtn.setColour(juce::TextButton::buttonColourId, currentTheme().bgDeep);
            favBtn.setColour(juce::TextButton::textColourOffId, isFavorite ? currentTheme().amberWarn : currentTheme().textMuted);
            favBtn.onClick = [this]
            {
                if (favCb) favCb(preset.name);
            };
            addAndMakeVisible(favBtn);

            if (! preset.isFactory)
            {
                delBtn.setButtonText(voxcraft::u8("\xc3\x97"));
                delBtn.setClickingTogglesState(false);
                delBtn.setColour(juce::TextButton::buttonColourId, currentTheme().danger.withAlpha(0.24f));
                delBtn.setColour(juce::TextButton::textColourOffId, currentTheme().danger.brighter(0.3f));
                delBtn.onClick = [this]
                {
                    if (delCb) delCb(preset.name);
                };
                addAndMakeVisible(delBtn);
            }
        }

        void mouseEnter(const juce::MouseEvent&) override { hovered = true; repaint(); }
        void mouseExit(const juce::MouseEvent&) override { hovered = false; repaint(); }
        void mouseUp(const juce::MouseEvent& e) override
        {
            if (e.eventComponent == this && getLocalBounds().contains(e.getPosition()))
                if (pickCb) pickCb(preset);
        }

        void paint(juce::Graphics& g) override
        {
            const auto th = currentTheme();
            auto r = getLocalBounds().toFloat().reduced(1.5f);
            const auto accent = isCurrent ? th.accentAI : th.accentTune;

            g.setColour(juce::Colours::black.withAlpha(hovered ? 0.36f : 0.24f));
            g.fillRoundedRectangle(r.translated(0.0f, 2.0f), 11.0f);

            juce::ColourGradient grad(
                (hovered || isCurrent ? th.bgElevated : th.bgCard).brighter(hovered ? 0.08f : 0.0f), r.getX(), r.getY(),
                th.bgDeep.brighter(0.03f), r.getX(), r.getBottom(), false);
            g.setGradientFill(grad);
            g.fillRoundedRectangle(r, 11.0f);

            g.setColour(isCurrent ? accent.withAlpha(0.95f)
                                  : (hovered ? accent.withAlpha(0.65f) : th.borderLight.withAlpha(0.75f)));
            g.drawRoundedRectangle(r, 11.0f, isCurrent ? 1.8f : 1.0f);

            g.setColour(juce::Colours::white.withAlpha(hovered ? 0.14f : 0.07f));
            g.drawHorizontalLine(static_cast<int>(r.getY()) + 1, r.getX() + 9.0f, r.getRight() - 9.0f);

            auto txtR = r.reduced(10.0f, 5.0f).withTrimmedRight(preset.isFactory ? 30.0f : 56.0f);
            if (isCurrent)
            {
                g.setColour(th.accentAI);
                g.fillEllipse(txtR.getX(), txtR.getY() + 6.0f, 6.0f, 6.0f);
                txtR.removeFromLeft(10.0f);
            }

            g.setColour(isCurrent ? th.accentAI.brighter(0.25f) : th.textMain);
            g.setFont(makeFont(11.6f, true));
            g.drawText(preset.name, txtR.removeFromTop(17.0f).toNearestInt(), juce::Justification::centredLeft, true);

            // Category + DSP Micro-Badges row
            auto botRow = txtR.reduced(0.0f, 1.0f);
            auto getV = [&](const char* pid, float defVal)
            {
                const auto it = preset.values.find(pid);
                return (it != preset.values.end()) ? it->second : defVal;
            };

            auto drawMicroBadge = [&](const juce::String& tag, juce::Colour col)
            {
                if (botRow.getWidth() < 34.0f) return;
                const float bw = std::max(26.0f, static_cast<float>(tag.length()) * 5.8f + 10.0f);
                auto pill = botRow.removeFromLeft(bw).reduced(0.0f, 1.0f);
                g.setColour(col.withAlpha(0.18f));
                g.fillRoundedRectangle(pill, 4.5f);
                g.setColour(col.withAlpha(0.72f));
                g.drawRoundedRectangle(pill, 4.5f, 0.75f);
                g.setColour(col.brighter(0.3f));
                g.setFont(makeFont(7.6f, true));
                g.drawText(tag, pill.toNearestInt(), juce::Justification::centred, false);
                botRow.removeFromLeft(4.0f);
            };

            if (getV(voxcraft::params::ids::tuneOn, 1.0f) >= 0.5f)
            {
                const float spd = getV(voxcraft::params::ids::tuneRetuneSpeed, 30.0f);
                drawMicroBadge(spd >= 75.0f ? "HARD TUNE" : "TUNE", th.accentTune);
            }
            if (getV(voxcraft::params::ids::delayOn, 0.0f) >= 0.5f && getV(voxcraft::params::ids::delayMix, 0.0f) >= 3.0f)
                drawMicroBadge("DLY", th.accentFx);
            if (getV(voxcraft::params::ids::fxOn, 0.0f) >= 0.5f && getV(voxcraft::params::ids::fx1Type, 0.0f) >= 0.5f)
                drawMicroBadge("FX", th.accentAI);
            if (std::abs(getV(voxcraft::params::ids::globalPan, 0.0f)) >= 12.0f)
                drawMicroBadge("PAN", th.amberWarn);

            g.setColour(th.textDim);
            g.setFont(makeFont(8.8f));
            g.drawText(preset.category, botRow.toNearestInt(), juce::Justification::centredLeft, true);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced(6, 7);
            if (! preset.isFactory)
            {
                delBtn.setBounds(r.removeFromRight(22).withSizeKeepingCentre(22, 22));
                r.removeFromRight(3);
            }
            favBtn.setBounds(r.removeFromRight(26).withSizeKeepingCentre(24, 24));
        }

    private:
        voxcraft::presets::Preset preset;
        bool isCurrent = false;
        bool isFavorite = false;
        bool hovered = false;
        juce::TextButton favBtn, delBtn;
        std::function<void(const voxcraft::presets::Preset&)> pickCb;
        std::function<void(const juce::String&)> favCb, delCb;
    };

    struct CatButtonEntry
    {
        juce::String key;
        std::unique_ptr<juce::TextButton> btn;
    };

    bool matchesVibeFilter(const voxcraft::presets::Preset& p) const
    {
        if (activeVibe == VibeFilter::All)
            return true;

        auto val = [&](const char* pid, float def) -> float
        {
            const auto it = p.values.find(pid);
            return (it != p.values.end()) ? it->second : def;
        };

        const bool tuneOn = val(voxcraft::params::ids::tuneOn, 1.0f) >= 0.5f;
        const float retune = val(voxcraft::params::ids::tuneRetuneSpeed, 28.0f);
        const float revTone = val(voxcraft::params::ids::reverbTone, 0.0f);
        const float air = val(voxcraft::params::ids::eqAir, 18.0f);
        const float highCut = val(voxcraft::params::ids::eqHighCut, 18500.0f);
        const bool fxOn = val(voxcraft::params::ids::fxOn, 0.0f) >= 0.5f;
        const int fx1 = static_cast<int>(std::round(val(voxcraft::params::ids::fx1Type, 0.0f)));
        const int fx2 = static_cast<int>(std::round(val(voxcraft::params::ids::fx2Type, 0.0f)));
        const float pan = std::abs(val(voxcraft::params::ids::globalPan, 0.0f));

        switch (activeVibe)
        {
            case VibeFilter::Natural:  return (! tuneOn) || retune <= 42.0f;
            case VibeFilter::HardTune: return tuneOn && retune >= 70.0f;
            case VibeFilter::Dark:     return revTone <= -16.0f || highCut <= 15500.0f || p.name.containsIgnoreCase("Dark");
            case VibeFilter::Bright:   return air >= 28.0f || val(voxcraft::params::ids::eqHighGain, 0.0f) >= 2.2f;
            case VibeFilter::LoFi:     return (fxOn && (fx1 == 9 || fx1 == 10 || fx2 == 9 || fx2 == 10))
                                           || p.name.containsIgnoreCase("Lo-Fi") || p.name.containsIgnoreCase("Phone");
            case VibeFilter::Wide:     return (fxOn && (fx1 == 1 || fx1 == 2 || fx1 == 5 || fx2 == 1 || fx2 == 5))
                                           || pan >= 15.0f || p.category.containsIgnoreCase("Background") || p.category.containsIgnoreCase("Spatial");
            case VibeFilter::All:
            default:                   return true;
        }
    }

    void rebuildCategories()
    {
        for (auto& cb : catButtons)
            catContent.removeChildComponent(cb.btn.get());
        catButtons.clear();

        const auto all = processor.getPresetManager().getAllPresets();
        auto addCat = [&](const juce::String& key, const juce::String& label)
        {
            auto b = std::make_unique<juce::TextButton>(label);
            b->setClickingTogglesState(false);
            b->onClick = [this, key] { setSelectedCategoryKey(key); };
            catContent.addAndMakeVisible(*b);
            catButtons.push_back({ key, std::move(b) });
        };

        addCat("__ALL__", voxcraft::i18n::tr(voxcraft::i18n::StrId::pbCatAll) + " (" + juce::String(all.size()) + ")");
        addCat("__FAV__", voxcraft::i18n::tr(voxcraft::i18n::StrId::pbCatFav) + " (" + juce::String(processor.getPresetManager().getFavoriteNames().size()) + ")");
        addCat("My Presets", voxcraft::i18n::tr(voxcraft::i18n::StrId::pbCatUser) + " (" + juce::String(processor.getPresetManager().getUserPresets().size()) + ")");

        static const std::vector<juce::String> catOrder {
            "Artist Eras",
            "Artists - Male",
            "Artists - Female",
            "Studio Strips",
            "Background & Harmonies",
            "Spatial & Single-Ear",
            "Hip-Hop & Trap",
            "R&B & Pop",
            "Rock, Indie & Acoustic",
            "Creative & Lo-Fi FX",
            "Podcast & Utility"
        };

        for (const auto& cat : catOrder)
        {
            int cnt = 0;
            for (const auto& p : all)
                if (p.category == cat) ++cnt;
            if (cnt > 0)
                addCat(cat, cat + " (" + juce::String(cnt) + ")");
        }

        updateCategoryButtonStates();
        layoutCategoryButtons();
    }

    void layoutCategoryButtons()
    {
        const int w = std::max(130, catViewport.getWidth() - 10);
        constexpr int h = 28;
        constexpr int gap = 5;
        for (size_t i = 0; i < catButtons.size(); ++i)
            catButtons[i].btn->setBounds(0, static_cast<int>(i) * (h + gap), w, h);

        catContent.setSize(w, std::max(80, static_cast<int>(catButtons.size()) * (h + gap)));
    }

    void updateCategoryButtonStates()
    {
        const auto th = currentTheme();
        for (auto& cb : catButtons)
        {
            const bool active = (cb.key == selectedCategory);
            cb.btn->setToggleState(active, juce::dontSendNotification);
            cb.btn->setColour(juce::TextButton::buttonColourId, active ? th.accentTune.withAlpha(0.32f) : th.bgInput);
            cb.btn->setColour(juce::TextButton::buttonOnColourId, th.accentTune.withAlpha(0.38f));
            cb.btn->setColour(juce::TextButton::textColourOffId, active ? th.textMain : th.textMuted);
            cb.btn->setColour(juce::TextButton::textColourOnId, th.textMain);
        }
    }

    void updateVibeButtonStates()
    {
        const auto th = currentTheme();
        for (int i = 0; i < 7; ++i)
        {
            const bool active = (static_cast<int>(activeVibe) == i);
            vibeBtns[static_cast<size_t>(i)].setToggleState(active, juce::dontSendNotification);
            vibeBtns[static_cast<size_t>(i)].setColour(juce::TextButton::buttonColourId,
                                                       active ? th.accentAI.withAlpha(0.34f) : th.bgInput);
            vibeBtns[static_cast<size_t>(i)].setColour(juce::TextButton::buttonOnColourId,
                                                       th.accentAI.withAlpha(0.42f));
            vibeBtns[static_cast<size_t>(i)].setColour(juce::TextButton::textColourOffId,
                                                       active ? th.textMain : th.textMuted);
            vibeBtns[static_cast<size_t>(i)].setColour(juce::TextButton::textColourOnId, th.textMain);
        }
    }

    void rebuildCards()
    {
        cards.clear();
        const auto& pm = processor.getPresetManager();
        const auto all = pm.getAllPresets();
        const juce::String query = searchEdit.getText().trim().toLowerCase();
        const juce::String activeName = processor.getCurrentPresetName();
        const bool isTempAi = processor.isTemporaryAIPreset();

        for (const auto& p : all)
        {
            const bool fav = pm.isFavorite(p.name);
            if (selectedCategory == "__FAV__" && ! fav)
                continue;
            else if (selectedCategory != "__ALL__" && selectedCategory != "__FAV__" && p.category != selectedCategory)
                continue;

            if (! matchesVibeFilter(p))
                continue;

            if (query.isNotEmpty())
            {
                const bool matchName = p.name.toLowerCase().contains(query);
                const bool matchCat  = p.category.toLowerCase().contains(query);
                if (! matchName && ! matchCat)
                    continue;
            }

            const bool isCurrent = (! isTempAi) && (p.name == activeName);
            auto card = std::make_unique<PresetCard>(
                p, isCurrent, fav,
                [this](const voxcraft::presets::Preset& chosen)
                {
                    processor.applyPreset(chosen, true);
                    if (appliedCb) appliedCb(chosen.name);
                    closeBrowser();
                },
                [this](const juce::String& name)
                {
                    processor.getPresetManager().toggleFavorite(name);
                    rebuildCategories();
                    rebuildCards();
                },
                [this](const juce::String& name)
                {
                    processor.getPresetManager().deleteUserPreset(name);
                    rebuildCategories();
                    rebuildCards();
                });

            gridContent.addAndMakeVisible(*card);
            cards.push_back(std::move(card));
        }

        emptyLbl.setVisible(cards.empty());
        layoutCards();
    }

    void layoutCards()
    {
        const int vw = std::max(260, viewport.getWidth() - 12);
        const int cols = (vw >= 580) ? 2 : 1;
        constexpr int gap = 8;
        constexpr int cardH = 56;
        const int cardW = (vw - (cols - 1) * gap) / cols;

        for (size_t i = 0; i < cards.size(); ++i)
        {
            const int r = static_cast<int>(i) / cols;
            const int c = static_cast<int>(i) % cols;
            cards[i]->setBounds(c * (cardW + gap), r * (cardH + gap), cardW, cardH);
        }

        const int rows = (static_cast<int>(cards.size()) + cols - 1) / cols;
        const int totalH = std::max(100, rows * (cardH + gap));
        gridContent.setSize(vw, totalH);
    }

    juce::Rectangle<int> getModalBounds() const
    {
        const int w = std::min(940, std::max(360, getWidth() - 36));
        const int h = std::min(600, std::max(300, getHeight() - 36));
        return juce::Rectangle<int>((getWidth() - w) / 2, (getHeight() - h) / 2, w, h);
    }

    VoxCraftAudioProcessor& processor;
    std::function<void(const juce::String&)> appliedCb;
    std::function<void()> closedCb;

    juce::Label titleLbl, favHintLbl, emptyLbl;
    juce::TextEditor searchEdit;
    juce::TextButton closeBtn;
    std::array<juce::TextButton, 7> vibeBtns;
    VibeFilter activeVibe = VibeFilter::All;

    juce::String selectedCategory { "__ALL__" };
    juce::Rectangle<int> sidebarBounds;
    juce::Viewport catViewport;
    juce::Component catContent;
    std::vector<CatButtonEntry> catButtons;

    juce::Viewport viewport;
    juce::Component gridContent;
    std::vector<std::unique_ptr<PresetCard>> cards;
};

} // namespace voxcraft::ui
