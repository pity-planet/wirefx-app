#pragma once
#include "ClearKey.h"
#include "Theme.h"
#include "Kinds.h"
#include "Search.h"
#include "../dsp/core/Effect.h"

class RigEditor;

// One effect as people look for it. names: its own first, then what other units call it, then the rest a search may find.
struct EffectEntry { const mr::EffectDef* def; juce::String maker, model, units; std::vector<SearchText> names; juce::String kind; int category, order, rank; bool fromUnit; };   // rank: see popularity(); fromUnit: a type out of a multi-effects unit, not a device of its own
std::vector<EffectEntry> effectEntries (const mr::Registry&, bool replacedToo = false);           // by category, kind, maker and model
// The thing itself first, best: how many of these there are; behind them, by category, what fits as well.
std::vector<const EffectEntry*> findEffects (const std::vector<EffectEntry>&, const juce::String& query, int* best = nullptr);

// All effects, always at hand beside the rig. First the categories in the order of the
// signal; behind each its effects, grouped by how they sound. Words only: a row is dragged
// into the rig, or added behind the chosen effect with its plus.
class Library : public juce::Component, public juce::KeyListener
{
public:
    static constexpr int kSmall = 248, kWidth = 272, kBeside = 1180;          // the narrowest window that has room for it beside the rig; 1240 is what a 1920 screen at 150 % leaves
    explicit Library (RigEditor&);
    ~Library() override;
    void lookFor (const juce::String& words = {});              // puts the keys into the search
    juce::String words() const                                  { return search_.getText().trim(); }
    std::vector<const EffectEntry*> like (const std::string& id) const;      // all of the same kind, in the order of the list
    void lookAmong (const std::string& id)                      { go (kindOf (id).category); }      // opens the category of this effect
    void openKind (const std::string& category)                 { const auto& all = categories(); for (int i = 0; i < (int) all.size(); ++i) if (all[(size_t) i].id == category) go (i); }
    bool bassFirst() const;                                     // a bass is plugged in: what is made for it stands at the top
    void used (const std::string& id);                          // for the list of those used last
    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override           { hover_ = -1; repaint(); }

    enum Page { home = -1, favourites = -2, recent = -3, presets = -4, makers = -5, firstShelf = -20 };      // or the number of a category; firstShelf - n: the n-th shelf
    static bool isShelf (int page)                              { return page <= firstShelf; }
    int above (int category) const;                             // the page a category is opened from: its shelf, or the first page when it stands there alone
    struct Row { enum class Type { link, heading, effect, choice } type; const EffectEntry* entry; juce::String title; int page, count, y, height; };
    void go (int page, const juce::String& kind = {});
    void open (const Row& r);
    // A maker that was opened inside a category leads back to it.
    void back()                                                 { if (page_ == makers && kind_.isNotEmpty() && from_ >= 0) go (from_); else if (kind_.isNotEmpty()) go (page_); else go (page_ >= 0 ? above (page_) : home); }
    juce::String title() const;

private:
    class List : public juce::Component, public juce::TooltipClient
    {
    public:
        explicit List (Library& l) : owner (l) {}
        void paint (juce::Graphics&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override       { over = -1; part = 0; repaint(); owner.repaint(); }
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        juce::String getTooltip() override;
        int at (float y) const;
        juce::Rectangle<float> spot (const Row& r, int which) const { return juce::Rectangle<float> (26.0f, 26.0f).withCentre ({ (float) getWidth() - (which == 1 ? 18.0f : 46.0f), (float) r.y + (float) r.height * 0.5f }); }   // 1 the plus, 2 the star
        Library& owner;
        int over = -1, held = -1, part = 0; bool carrying = false;
    };
    void refill();
    void choose (int row);
    void mark (const juce::String& id);
    void keep() const;
    bool searching() const                                      { return search_.getText().trim().isNotEmpty(); }
    const mr::EffectDef* chosen() const;                        // the effect in the rig that a click replaces
    std::string pointed() const                                 { const int i = list_.over >= 0 ? (list_.part == 0 ? list_.over : -1) : chosen_; return i >= 0 && i < (int) rows_.size() && rows_[(size_t) i].entry != nullptr ? rows_[(size_t) i].entry->def->info.id : std::string(); }
    using juce::Component::keyPressed;
    bool keyPressed (const juce::KeyPress&, juce::Component*) override;

    RigEditor& owner_;
    std::vector<EffectEntry> entries_;
    std::vector<Row> rows_;
    juce::StringArray favourites_, recent_;
    juce::String kind_;                                         // the kind that is open inside the category, or the maker
    juce::TextEditor search_; ClearKey clear_ { search_ };
    juce::Viewport view_;
    List list_ { *this };
    int page_ = home, from_ = home, hover_ = -1, chosen_ = -1, homeAt_ = 0;
    float slide_ = 0.0f;
    juce::VBlankAttachment frames_ { this, [this] { if (slide_ == 0.0f) return; slide_ *= 0.74f; if (std::abs (slide_) < 0.5f) slide_ = 0.0f; view_.setTransform (juce::AffineTransform::translation (slide_, 0.0f)); view_.setAlpha (1.0f - juce::jmin (1.0f, std::abs (slide_) / 60.0f)); } };
};
