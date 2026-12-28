// What players type for the pedals of StartsWanted_f07-chasebliss.cpp.
#include "SourceNames.h"

#include <unordered_map>

const char* searchNamesChaseBliss (const std::string& blockId) noexcept
{
    static const std::unordered_map<std::string, const char*> table {
        { "delay.crescent-bucket", "Tonal Recall|TonalRecall|Tonal Recall RKM|Red Knob Mod|Chase Bliss Delay|CBA Tonal Recall|MN3005 delay|토널 리콜|토널리콜|체이스 블리스 딜레이" },
        { "reverb.flying-faders", "CXM 1978|CXM1978|CXM|Automatone CXM|Automatone Reverb|Chase Bliss Reverb|Meris CXM|Lexicon 224 pedal|오토마톤 리버브|체이스 블리스 리버브" },
        { "drive.hornbeam", "Preamp MkII|Preamp MKII|Preamp Mk2|Automatone|Automatone Preamp|Automatone MkII|Chase Bliss Preamp|Chase Bliss Benson|오토마톤|체이스 블리스 프리앰프" },
        { "drive.twinstem", "Brothers|Chase Bliss Brothers|CBA Brothers|Brothers Analog Gainstage|Chase Bliss Drive|브라더스|체이스 블리스 브라더스" },
        { "modulation.counterweight-tremolo", "Gravitas|Chase Bliss Gravitas|CBA Gravitas|Chase Bliss Tremolo|harmonic tremolo|brownface tremolo|그라비타스|하모닉 트레몰로|체이스 블리스 트레몰로" },
        { "grain.sharedclock", "MOOD|Chase Bliss MOOD|MOOD MkI|MOOD mk1|무드" },
    };
    const auto i = table.find (blockId);
    return i == table.end() ? "" : i->second;
}
