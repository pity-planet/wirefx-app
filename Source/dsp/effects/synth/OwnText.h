#pragma once
// The text in which a player's own work is kept (OwnWork, BlockState::data): one thing per line, a word and numbers behind it.
// The first line says what it is and in which form. Lines that are not known are passed over, so that a later form can be read.
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#if defined (__APPLE__)
 #include <cstdlib>
 #include <xlocale.h>
#endif

namespace mr::synth
{
struct OwnLine
{
    std::string word; std::vector<double> numbers; std::string rest;        // rest: behind a colon, for names
    double at (size_t i, double otherwise = 0.0) const noexcept { return i < numbers.size() ? numbers[i] : otherwise; }
    int whole (size_t i, int lo, int hi, int otherwise = 0) const noexcept { return i < numbers.size() ? (int) std::clamp (std::round (numbers[i]), (double) lo, (double) hi) : otherwise; }
    double within (size_t i, double lo, double hi, double otherwise = 0.0) const noexcept { return i < numbers.size() ? std::clamp (numbers[i], lo, hi) : otherwise; }
};

// Reads the number that begins at "from" and returns where it ends; "from" itself: there is none. A point is a point in every language of the system.
inline size_t ownRead (const std::string& text, size_t from, size_t to, double& v)
{
   #if defined (__APPLE__)
    // The library of Apple has no from_chars for these.
    size_t last = from; while (last < to && ((text[last] >= '0' && text[last] <= '9') || text[last] == '.' || text[last] == '-' || text[last] == '+' || text[last] == 'e' || text[last] == 'E')) ++last;
    if (last == from || text[from] == '+') return from; const std::string word = text.substr (from, last - from); char* end = nullptr; v = strtod_l (word.c_str(), &end, nullptr); return from + (size_t) (end - word.c_str());
   #else
    const auto [end, bad] = std::from_chars (text.data() + from, text.data() + to, v); return bad != std::errc() ? from : (size_t) (end - text.data());
   #endif
}

inline std::vector<OwnLine> readOwn (const std::string& text)
{
    std::vector<OwnLine> all;
    for (size_t from = 0; from < text.size() && all.size() < 20000;)
    {
        size_t to = text.find ('\n', from); if (to == std::string::npos) to = text.size(); OwnLine l; size_t i = from; const auto space = [&] { while (i < to && (text[i] == ' ' || text[i] == '\t' || text[i] == '\r')) ++i; };
        space(); while (i < to && text[i] != ' ' && text[i] != ':' && text[i] != '\r') l.word += text[i++];
        for (space(); i < to; space())
        {
            if (text[i] == ':') { ++i; space(); l.rest = text.substr (i, to - i); while (! l.rest.empty() && (l.rest.back() == '\r' || l.rest.back() == ' ')) l.rest.pop_back(); break; }
            double v = 0.0; const size_t end = ownRead (text, i, to, v); if (end == i || ! std::isfinite (v)) { while (i < to && text[i] != ' ') ++i; l.numbers.push_back (0.0); continue; }
            i = end; l.numbers.push_back (v);
        }
        if (! l.word.empty()) all.push_back (std::move (l)); from = to + 1;
    }
    return all;
}

// Short, and the same number when it is read again: four digits behind the point are more than any of these can be heard with.
inline std::string ownNumber (double v) { char s[40]; std::snprintf (s, sizeof (s), "%.4f", std::isfinite (v) ? v : 0.0); std::string t (s); while (t.back() == '0') t.pop_back(); if (t.back() == '.') t.pop_back(); return t == "-0" ? "0" : t; }
template <typename... T> std::string ownLine (const std::string& word, T... numbers) { std::string s = word; ((s += " " + ownNumber ((double) numbers)), ...); return s + "\n"; }
} // namespace mr::synth
