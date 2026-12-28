#include "Search.h"

using namespace juce;

namespace
{
juce_wchar simple (juce_wchar c)
{
    if (c >= 0xff01 && c <= 0xff5e) c -= 0xfee0;                  // full-width letters
    c = CharacterFunctions::toLowerCase (c);
    static const String from = String::fromUTF8 ("àáâãäåçèéêëìíîïñòóôõöøùúûüýÿ"), to ("aaaaaaceeeeiiiinoooooouuuuyy"); const int i = from.indexOfChar (c); return i >= 0 ? to[i] : c;
}
bool isDigit (juce_wchar c)  { return c >= '0' && c <= '9'; }
bool isLetter (juce_wchar c) { return (c >= 'a' && c <= 'z') || (c >= 0x80 && ! (c >= 0x2000 && c <= 0x303f) && c != 0xb7 && c != 0xa0 && c != 0x30fb); }

// What players write in their own script. The longer ones first, so that a name wins over its parts.
const std::vector<std::pair<String, String>>& scripts()
{
    static const auto list = []
    {
        const char* const words[][2] {
            { "슈퍼퍼즈", "super fuzz" }, { "슈퍼 퍼즈", "super fuzz" }, { "톤머신", "tone machine" }, { "퍼콜레이터", "percolator" }, { "울리매머드", "woolly mammoth" }, { "펜더블렌더", "fender blender" }, { "버즈어라운드", "buzzaround" }, { "빅치즈", "big cheese" }, { "스월른피클", "swollen pickle" }, { "옥타비아", "octavia" }, { "옥타비오", "octavio" }, { "퍼즈라이트", "fuzzrite" },
            { "스몰클론", "small clone" }, { "클론시어리", "clone theory" }, { "클론씨어리", "clone theory" }, { "폴리코러스", "polychorus" }, { "페이즈", "phase" }, { "배드스톤", "bad stone" }, { "로터리스피커", "rotary" },
            { "블루스드라이버", "blues driver" }, { "튜브스크리머", "tube screamer" }, { "슈퍼오버드라이브", "super overdrive" }, { "메탈존", "metal zone" }, { "빅머프", "big muff" }, { "빅머프파이", "big muff" }, { "퍼즈페이스", "fuzz face" }, { "톤벤더", "tone bender" },
            { "마이크로바이브", "micro vibe" },
            { "블루스브레이커", "bluesbreaker" }, { "홀리그레일", "holy grail" }, { "배드홀시", "bad horsie" }, { "모닝글로리", "morning glory" }, { "듀크오브톤", "duke of tone" }, { "툼누스", "tumnus" }, { "앵그리드라이버", "angry driver" }, { "애프터쇼크", "aftershock" }, { "켄타우로스", "centaur" }, { "켄타", "centaur" }, { "클론", "klon" }, { "랫", "rat" }, { "래트", "rat" }, { "유니바이브", "uni vibe" }, { "유니바이브", "univibe" }, { "스몰스톤", "small stone" }, { "스페이스에코", "space echo" }, { "메모리맨", "memory man" }, { "에코플렉스", "echoplex" }, { "빈슨", "binson" },
            { "재즈코러스", "jazz chorus" }, { "트윈리버브", "twin reverb" }, { "디럭스리버브", "deluxe reverb" }, { "디럭스", "deluxe" }, { "슈퍼리드", "super lead" }, { "베이스맨", "bassman" }, { "챔프", "champ" }, { "다이나콤프", "dyna comp" }, { "오렌지스퀴저", "orange squeezer" }, { "와미", "whammy" }, { "크라이베이비", "cry baby" },
            { "보스", "boss" }, { "아이바네즈", "ibanez" }, { "마샬", "marshall" }, { "마셜", "marshall" }, { "펜더", "fender" }, { "복스", "vox" }, { "메사부기", "mesa boogie" }, { "메사", "mesa" }, { "오렌지", "orange" }, { "하이와트", "hiwatt" }, { "암펙", "ampeg" }, { "앰펙", "ampeg" }, { "롤랜드", "roland" }, { "피비", "peavey" }, { "프로코", "pro co" }, { "키일리", "keeley" }, { "킬리", "keeley" },
            { "다크글래스", "darkglass" }, { "스트라이몬", "strymon" }, { "발할라", "valhalla" }, { "엠엑스알", "mxr" }, { "일렉트로하모닉스", "electro harmonix" }, { "이븐타이드", "eventide" }, { "렉시콘", "lexicon" }, { "월러스", "walrus" }, { "어스퀘이커", "earthquaker" },
            { "오버드라이브", "overdrive" }, { "디스토션", "distortion" }, { "퍼즈", "fuzz" }, { "부스터", "boost" }, { "부스트", "boost" }, { "컴프레서", "compressor" }, { "컴프", "compressor" }, { "노이즈게이트", "noise gate" }, { "게이트", "gate" }, { "리미터", "limiter" }, { "이퀄라이저", "eq" }, { "와우", "wah" }, { "필터", "filter" },
            { "역재생", "reverse" }, { "역방향", "reverse" }, { "거꾸로", "reverse" },
            { "앰프", "amp" }, { "캐비닛", "cabinet" }, { "캐비넷", "cabinet" }, { "마이크", "microphone" }, { "코러스", "chorus" }, { "플랜저", "flanger" }, { "페이저", "phaser" }, { "트레몰로", "tremolo" }, { "비브라토", "vibrato" }, { "로터리", "rotary" }, { "레슬리", "leslie" }, { "딜레이", "delay" }, { "에코", "echo" }, { "테이프", "tape" },
            { "리버브", "reverb" }, { "스프링", "spring" }, { "플레이트", "plate" }, { "홀", "hall" }, { "룸", "room" }, { "쉬머", "shimmer" }, { "시머", "shimmer" }, { "리버스", "reverse" }, { "역잔향", "reverse reverb" }, { "옥타브", "octave" }, { "피치", "pitch" }, { "하모나이저", "harmonizer" }, { "신스", "synth" }, { "보컬", "vocal" }, { "로파이", "lo fi" }, { "그래뉼러", "granular" }, { "볼륨", "volume" }, { "베이스", "bass" }, { "기타", "guitar" }, { "클린", "clean" }, { "크런치", "crunch" }, { "하이게인", "high gain" }, { "슈게이즈", "shoegaze" }, { "앰비언트", "ambient" },
            { "ブルースドライバー", "blues driver" }, { "チューブスクリーマー", "tube screamer" }, { "ラット", "rat" }, { "オーバードライブ", "overdrive" }, { "ディストーション", "distortion" }, { "ファズ", "fuzz" }, { "コーラス", "chorus" }, { "ディレイ", "delay" }, { "リバーブ", "reverb" }, { "ベース", "bass" }, { "アンプ", "amp" } };
        std::vector<std::pair<String, String>> r; for (const auto& w : words) r.push_back ({ String::fromUTF8 (w[0]), w[1] }); std::stable_sort (r.begin(), r.end(), [] (auto& a, auto& b) { return a.first.length() > b.first.length(); }); return r;
    }();
    return list;
}
} // namespace

SearchText::SearchText (const String& s)
{
    juce_wchar before = ' '; bool apart = true;
    for (auto p = s.getCharPointer(); ! p.isEmpty();)
    {
        const auto c = simple (p.getAndAdvance()); const bool d = isDigit (c), l = isLetter (c); if (! d && ! l)
        {
            // A plus at the end of a name belongs to it: the 6505+ is not the 6505.
            if (c == '+' && ! apart && ! isDigit (simple (*p)) && ! isLetter (simple (*p))) { for (const auto* q = "plus"; *q != 0; ++q) { text_ += (juce_wchar) *q; starts_.push_back (*q == 'p' ? 1 : 0); } before = 's'; }
            if (c != '\'' && c != 0x2019) apart = true; continue;
        }
        text_ += c; starts_.push_back (apart ? 2 : d != isDigit (before) ? 1 : 0); before = c; apart = false;
    }
}
String SearchText::compact (const String& s) { return SearchText (s).text_; }
int SearchText::find (const String& q) const
{
    int best = 0; const int n = q.length(); if (n == 0) return 0;
    for (int at = text_.indexOf (q); at >= 0; at = text_.indexOf (at + 1, q))
    {
        const int from = starts_[(size_t) at]; if (from == 0) continue;
        const int to = at + n >= text_.length() ? 2 : starts_[(size_t) (at + n)];
        best = jmax (best, from == 2 && to == 2 ? 3 : to > 0 ? 2 : 1); if (best == 3) break;
    }
    return best;
}

SearchQuery::SearchQuery (const String& typed)
{
    auto s = typed.trim(); if (s.containsChar ('+')) plain = s.removeCharacters ("+").trim();
    if (std::any_of (s.begin(), s.end(), [] (juce_wchar c) { return c >= 0x3040; }))
    {
        // Written together or apart: the names are looked for without the spaces.
        auto joined = s.removeCharacters (" "); bool any = false; for (const auto& [own, latin] : scripts()) if (joined.contains (own)) { joined = joined.replace (own, " " + latin + " "); any = true; } if (any) s = joined.trim();
    }
    whole = SearchText::compact (s); for (const auto& w : StringArray::fromTokens (s, " ", "")) if (const auto c = SearchText::compact (w); c.isNotEmpty()) words.add (c);
}
int SearchQuery::score (const std::vector<SearchText>& names) const
{
    if (names.empty() || empty()) return 0; const auto& own = names.front();
    if (const int hit = own.find (whole); hit > 0) return (hit == 3 ? 90 : hit == 2 ? 70 : 50) + jmin (9, 10 * whole.length() / jmax (1, own.length()));
    int close = 0; for (size_t i = 1; i < names.size(); ++i) close = jmax (close, names[i].find (whole)); if (close == 3) return 80; if (close > 0) return 40 + close;
    int least = 3; for (const auto& w : words) { int best = 0; for (const auto& n : names) best = jmax (best, n.find (w)); least = jmin (least, best); } if (least == 0) return plain.isEmpty() ? 0 : jmin (39, SearchQuery (plain).score (names));
    int mine = 3; for (const auto& w : words) mine = jmin (mine, own.find (w)); return mine == 3 ? 85 : mine > 0 ? 60 : 20 + least;
}
