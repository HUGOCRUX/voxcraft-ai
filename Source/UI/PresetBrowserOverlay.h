#pragma once

#include "VoxCraftLookAndFeel.h"
#include "../PluginProcessor.h"
#include "../Settings/Localization.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <functional>
#include <memory>
#include <vector>

namespace voxcraft::ui
{

// Dark-Glass Tactile Preset Library Modal with Live Search, Categories & ★ Favorites
class PresetBrowserOverlay : public juce::Component
{
public:
    PresetBrowserOverlay(VoxCraftAudioProcessor& proc,
                         std::function<void(const juce::String&)> onApplied,
                         std::function<void()> onClosed)
        : processor(proc),
          appliedCb(std::move(onApplied)),
          closedCb(std::move(onClosed))
    {
        setWantsKeyboardFocus(true);

        titleLbl.setFont(makeFont(14.5f, true));
        addAndMakeVisible(titleLbl);

        searchEdit.setFont(makeFont(12.5f));
        searchEdit.onTextChange = [this] { rebuildCards(); };
        searchEdit.onEscapeKey  = [this] { closeBrowser(); };
        addAndMakeVisible(searchEdit);

        closeBtn.onClick = [this] { closeBrowser(); };
        addAndMakeVisible(closeBtn);

        favHintLbl.setFont(makeFont(10.0f));
        favHintLbl.setJustificationType(juce::Justification::centredRight);
        addAndMakeVisible(favHintLbl);

        emptyLbl.setFont(makeFont(12.0f));
        emptyLbl.setJustificationType(juce::Justification::centred);
        addChildComponent(emptyLbl);

        viewport.setViewedComponent(&gridContent, false);
        viewport.setScrollBarsShown(true, false);
        addAndMakeVisible(viewport);

        refreshLocalizedStrings();
        syncThemeColours();
    }

    void openBrowser()
    {
        rebuildCategories();
        rebuildCards();
        setVisible(true);
        toFront(true);
        resized();
        if (isShowing())
            searchEdit.grabKeyboardFocus();
    }

    void closeBrowser()
    {
        setVisible(false);
        if (closedCb)
            closedCb();
    }

    void setSelectedCategoryKey(const juce::String& key)
    {
        selectedCategory = key;
        updateCategoryButtonStates();
        rebuildCards();
    }

    int getDisplayedCardCount() const noexcept
    {
        return static_cast<int>(cards.size());
    }

    void refreshLocalizedStrings()
    {
        titleLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::pbTitle), juce::dontSendNotification);
        searchEdit.setTextToShowWhenEmpty(voxcraft::i18n::tr(voxcraft::i18n::StrId::pbSearchHint),
                                          currentTheme().textDim);
        closeBtn.setButtonText(voxcraft::i18n::tr(voxcraft::i18n::StrId::pbClose));
        emptyLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::pbEmpty), juce::dontSendNotification);
        favHintLbl.setText(voxcraft::i18n::tr(voxcraft::i18n::StrId::pbFavHint), juce::dontSendNotification);
        rebuildCategories();
        rebuildCards();
    }

    void syncThemeColours()
    {
        const auto th = currentTheme();
        titleLbl.setColour(juce::Label::textColourId, th.textMain);
        favHintLbl.setColour(juce::Label::textColourId, th.textMuted);
        emptyLbl.setColour(juce::Label::textColourId, th.textMuted);
        searchEdit.setColour(juce::TextEditor::backgroundColourId, th.bgDeep);
        searchEdit.setColour(juce::TextEditor::textColourId, th.textMain);
        searchEdit.setColour(juce::TextEditor::outlineColourId, th.borderLight);
        searchEdit.setColour(juce::TextEditor::focusedOutlineColourId, th.accentTune);
        searchEdit.setTextToShowWhenEmpty(voxcraft::i18n::tr(voxcraft::i18n::StrId::pbSearchHint), th.textDim);
        closeBtn.setColour(juce::TextButton::buttonColourId, th.bgElevated);
        closeBtn.setColour(juce::TextButton::textColourOffId, th.textMain);
        updateCategoryButtonStates();
        for (auto& c : cards)
            c->syncThemeColours();
        repaint();
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey)
        {
            closeBrowser();
            return true;
        }
        return false;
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
        drawGlassCard(g, modal, 16.0f, th.accentAI, true);

        auto hdrBg = modal.reduced(2.0f, 2.0f).removeFromTop(52.0f);
        g.setColour(th.bgDeep.withAlpha(0.65f));
        g.fillRoundedRectangle(hdrBg, 14.0f);
    }

    void resized() override
    {
        auto modal = getModalBounds().reduced(20, 16);

        // Header row: title + search + favHint + close
        auto hdr = modal.removeFromTop(34);
        titleLbl.setBounds(hdr.removeFromLeft(220));
        closeBtn.setBounds(hdr.removeFromRight(84));
        hdr.removeFromRight(10);
        favHintLbl.setBounds(hdr.removeFromRight(140));
        hdr.removeFromRight(8);
        searchEdit.setBounds(hdr);

        modal.removeFromTop(10);

        // Wrapping horizontal category pills (2 compact rows if needed)
        int cx = modal.getX();
        int cy = modal.getY();
        constexpr int pillH = 25;
        constexpr int gap = 6;
        int maxRowsUsed = 1;
        for (auto& cat : catButtons)
        {
            const int tw = std::max(72, std::min(176, static_cast<int>(cat.btn->getButtonText().length() * 7 + 22)));
            if (cx + tw > modal.getRight() && cx > modal.getX())
            {
                cx = modal.getX();
                cy += pillH + gap;
                ++maxRowsUsed;
            }
            cat.btn->setBounds(cx, cy, tw, pillH);
            cx += tw + gap;
        }
        modal.removeFromTop(maxRowsUsed * (pillH + gap) + 4);

        viewport.setBounds(modal);
        emptyLbl.setBounds(modal);
        layoutCards();
    }

private:
    class PresetCard : public juce::Component
    {
    public:
        PresetCard(voxcraft::presets::Preset p,
                   bool isCur,
                   bool isFav,
                   std::function<void(const voxcraft::presets::Preset&)> onPick,
                   std::function<void(const juce::String&)> onFavToggle,
                   std::function<void(const juce::String&)> onDel)
            : preset(std::move(p)),
              isCurrent(isCur),
              isFavorite(isFav),
              pickCb(std::move(onPick)),
              favCb(std::move(onFavToggle)),
              delCb(std::move(onDel))
        {
            setMouseCursor(juce::MouseCursor::PointingHandCursor);

            favBtn.setButtonText(voxcraft::u8(isFavorite ? "\xe2\x98\x85" : "\xe2\x98\x86"));
            favBtn.onClick = [this]
            {
                if (favCb) favCb(preset.name);
            };
            addAndMakeVisible(favBtn);

            if (! preset.isFactory)
            {
                delBtn.setButtonText("X");
                delBtn.onClick = [this]
                {
                    if (delCb) delCb(preset.name);
                };
                addAndMakeVisible(delBtn);
            }

            syncThemeColours();
        }

        void syncThemeColours()
        {
            const auto th = currentTheme();
            favBtn.setColour(juce::TextButton::buttonColourId, th.bgDeep.withAlpha(0.7f));
            favBtn.setColour(juce::TextButton::textColourOffId, isFavorite ? th.amberWarn : th.textMuted);
            delBtn.setColour(juce::TextButton::buttonColourId, th.danger.withAlpha(0.28f));
            delBtn.setColour(juce::TextButton::textColourOffId, th.danger.brighter(0.3f));
            repaint();
        }

        void mouseEnter(const juce::MouseEvent&) override { hovered = true; repaint(); }
        void mouseExit(const juce::MouseEvent&) override  { hovered = false; repaint(); }
        void mouseUp(const juce::MouseEvent& e) override
        {
            if (e.mouseWasClicked() && pickCb)
                pickCb(preset);
        }

        void paint(juce::Graphics& g) override
        {
            const auto th = currentTheme();
            auto r = getLocalBounds().toFloat().reduced(2.0f);

            const juce::Colour accent = isCurrent ? th.accentAI : (isFavorite ? th.amberWarn : th.accentTune);

            // Tactile drop shadow + rounded glass fill
            g.setColour(juce::Colours::black.withAlpha(hovered ? 0.36f : 0.24f));
            g.fillRoundedRectangle(r.translated(0.0f, 1.8f), 11.0f);

            juce::ColourGradient grad(
                (hovered || isCurrent ? th.bgElevated : th.bgCard).brighter(hovered ? 0.08f : 0.0f), r.getX(), r.getY(),
                th.bgDeep.brighter(0.03f), r.getX(), r.getBottom(), false);
            g.setGradientFill(grad);
            g.fillRoundedRectangle(r, 11.0f);

            g.setColour(isCurrent ? accent.withAlpha(0.95f)
                                  : (hovered ? accent.withAlpha(0.62f) : th.borderLight.withAlpha(0.75f)));
            g.drawRoundedRectangle(r, 11.0f, isCurrent ? 1.7f : 1.0f);

            // Top specular highlight
            g.setColour(juce::Colours::white.withAlpha(hovered ? 0.14f : 0.07f));
            g.drawHorizontalLine(static_cast<int>(r.getY()) + 1, r.getX() + 9.0f, r.getRight() - 9.0f);

            // Active neon status dot + Title + Category badge
            auto txtR = r.reduced(10.0f, 6.0f).withTrimmedRight(preset.isFactory ? 30.0f : 56.0f);
            if (isCurrent)
            {
                g.setColour(th.accentAI);
                g.fillEllipse(txtR.getX(), txtR.getY() + 6.0f, 6.0f, 6.0f);
                txtR.removeFromLeft(10.0f);
            }

            g.setColour(isCurrent ? th.accentAI.brighter(0.25f) : th.textMain);
            g.setFont(makeFont(11.8f, true));
            g.drawText(preset.name, txtR.removeFromTop(18.0f).toNearestInt(), juce::Justification::centredLeft, true);

            g.setColour(th.textMuted);
            g.setFont(makeFont(9.5f));
            g.drawText(preset.category, txtR.toNearestInt(), juce::Justification::centredLeft, true);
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

    void rebuildCategories()
    {
        for (auto& cb : catButtons)
            removeChildComponent(cb.btn.get());
        catButtons.clear();

        const auto all = processor.getPresetManager().getAllPresets();
        auto addCat = [&](const juce::String& key, const juce::String& label)
        {
            auto b = std::make_unique<juce::TextButton>(label);
            b->setClickingTogglesState(false);
            b->onClick = [this, key] { setSelectedCategoryKey(key); };
            addAndMakeVisible(*b);
            catButtons.push_back({ key, std::move(b) });
        };

        addCat("__ALL__", voxcraft::i18n::tr(voxcraft::i18n::StrId::pbCatAll) + " (" + juce::String(all.size()) + ")");
        addCat("__FAV__", voxcraft::i18n::tr(voxcraft::i18n::StrId::pbCatFav) + " (" + juce::String(processor.getPresetManager().getFavoriteNames().size()) + ")");
        addCat("My Presets", voxcraft::i18n::tr(voxcraft::i18n::StrId::pbCatUser));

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
        if (getWidth() > 0 && getHeight() > 0)
            resized();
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
        const int vw = std::max(280, viewport.getWidth() - 12);
        const int cols = (vw >= 760) ? 3 : ((vw >= 460) ? 2 : 1);
        constexpr int gap = 8;
        constexpr int cardH = 48;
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
        const int w = std::min(900, std::max(320, getWidth() - 40));
        const int h = std::min(580, std::max(280, getHeight() - 40));
        return juce::Rectangle<int>((getWidth() - w) / 2, (getHeight() - h) / 2, w, h);
    }

    VoxCraftAudioProcessor& processor;
    std::function<void(const juce::String&)> appliedCb;
    std::function<void()> closedCb;

    juce::Label titleLbl, favHintLbl, emptyLbl;
    juce::TextEditor searchEdit;
    juce::TextButton closeBtn;

    juce::String selectedCategory { "__ALL__" };
    std::vector<CatButtonEntry> catButtons;

    juce::Viewport viewport;
    juce::Component gridContent;
    std::vector<std::unique_ptr<PresetCard>> cards;
};

} // namespace voxcraft::ui
