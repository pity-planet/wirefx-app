#pragma once
#include <juce_core/juce_core.h>

// Finds a thing by its name, however it is written. "BD-2", "bd2" and "bd 2" are the same code;
// SD-1 is not DS-1, and TS9 is found before TS9B. What stands in the middle of a word is no hit:
// "rat" does not give a vibrato. Korean and Japanese names stand for the Latin ones.
class SearchText
{
public:
    SearchText() = default;
    explicit SearchText (const juce::String&);
    // 0 no; 1 begins like it; 2 the code with something behind it (TS9 in TS9B); 3 exactly, from one end of a word to another
    int find (const juce::String& compact) const;
    int length() const noexcept { return text_.length(); }
    static juce::String compact (const juce::String&);       // small letters and digits only
private:
    juce::String text_; std::vector<juce::uint8> starts_;     // per character: 2 begins a word, 1 a number or letters after a number
};

struct SearchQuery
{
    explicit SearchQuery (const juce::String& typed);
    bool empty() const { return whole.isEmpty(); }
    // names: the thing's own name first, then what others call it, then everything else about it.
    // 0: it does not fit. The higher, the closer: 90 and more is the thing itself.
    int score (const std::vector<SearchText>& names) const;
    juce::String whole; juce::StringArray words;
    juce::String plain;       // without the plus, when one was typed: a name that is written without it is found all the same
};
