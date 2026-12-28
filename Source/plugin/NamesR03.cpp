// What players type for the three pedals that came back: delay/QuickReturn.cpp and drive/registerR03.cpp.
#include "SourceNames.h"

#include <unordered_map>

const char* searchNamesR03 (const std::string& blockId) noexcept
{
    static const std::unordered_map<std::string, const char*> table {
        { "delay.quick-return", "Flashback|Flash Back|Flashback Delay|Flashback 2|Flashback Mini|Flashback X4|TC Flashback|TC Electronic Flashback|TC delay|TC Electronic delay|TonePrint delay|플래시백|플래쉬백|플래시백 딜레이|티씨 딜레이|TC 딜레이" },
        { "drive.slipway", "Echoplex Preamp|EP101|EP-101|EP3 Preamp|EP-3 Preamp|EP-3 Boost|Dunlop Echoplex|Dunlop EP101|Dunlop Echoplex Preamp|에코플렉스 프리앰프|던롭 에코플렉스" },
        { "drive.ratline", "Clarksdale|Clarksdale Overdrive|Clarksdale V2|Clarksdale Delta|Delta Overdrive|Wampler Clarksdale|Wampler Tube Screamer|클락스데일|클락스데일 오버드라이브|왐플러 클락스데일" },
    };
    const auto i = table.find (blockId);
    return i == table.end() ? "" : i->second;
}
