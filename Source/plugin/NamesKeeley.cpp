// What players type for the pedals of drive/registerKeeley.cpp and fuzz/Penumbra.cpp, and for three of the same maker that are no blocks of their own,
// because their circuit is one that is here already: they lead to that one.
#include "SourceNames.h"

#include <unordered_map>

const char* searchNamesKeeley (const std::string& blockId) noexcept
{
    static const std::unordered_map<std::string, const char*> table {
        { "drive.sickle", "Katana Boost|Keeley Katana|Katana Clean Boost|Katana Mini|K201|Time Machine Boost clean|카타나 부스트|킬리 카타나" },
        { "drive.tandem", "D&M|D&M Drive|DM Drive|D and M Drive|D&M Boost|That Pedal Show|TPS drive|Dan and Mick|디앤엠 드라이브|디엠 드라이브|킬리 D&M" },
        { "fuzz.penumbra", "Dark Side|Darkside|Dark Side Workstation|KDark|Keeley Darkside|Rotten Apple|Rotten Apple Fuzz|다크사이드|다크 사이드|킬리 다크사이드|로튼애플" },
        // the compressor of the Plus is that of the 4-Knob part by part, with Attack at one of its ends for the two pickups
        { "dynamics.trimmed-squash", "Compressor Plus|Keeley Compressor Plus|Keeley Comp Plus|Comp Plus|Keeley C2|킬리 컴프레서 플러스|컴프레서 플러스|킬리 컴프" },
        // a Rangemaster with three capacitors in front: Range
        { "drive.heather", "Java Boost|Keeley Java|Keeley Java Boost|OC44 Ranger|자바 부스트|킬리 자바" },
        // a Tube Screamer with the maker's two modifications in one box and a field-effect transistor in front
        { "drive.tansy", "Red Dirt|RedDirt|Keeley Red Dirt|Red Dirt Overdrive|Red Dirt Mini|Keeley TS9|Keeley Baked Mod|Baked Mod|Mod Plus|레드더트|레드 더트|킬리 레드더트" },
    };
    const auto i = table.find (blockId);
    return i == table.end() ? "" : i->second;
}
