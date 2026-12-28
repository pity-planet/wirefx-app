// What players type for the pedals of drive/registerWamplerB.cpp.
#include "SourceNames.h"

#include <unordered_map>

const char* searchNamesWamplerB (const std::string& blockId) noexcept
{
    static const std::unordered_map<std::string, const char*> table {
        { "drive.hawser", "Velvet Fuzz|VelvetFuzz|Wampler Fuzz|Corduroy Fuzz|Voodoo Fuzz|벨벳 퍼즈|벨벳퍼즈|왐플러 퍼즈" },
        { "drive.mizzen", "Belle|Wampler Belle|Belle OD|Nashville Overdrive|벨 오버드라이브|왐플러 벨|벨" },
        { "drive.sheepshank", "Hot Wired|HotWired|Hotwired|Brent Mason|Brent Mason Hot Wired|핫와이어드|핫 와이어드|브렌트 메이슨" },
        { "drive.foresail", "Black 65|Black65|Black '65 Overdrive|Blackface pedal|Indiana Deluxe|블랙 65|블랙65" },
        { "drive.mainsail", "Tweed 57|Tweed57|Tweed '57 Overdrive|Tweed pedal|Indiana Tweed|트위드 57|트위드57" },
    };
    const auto i = table.find (blockId);
    return i == table.end() ? "" : i->second;
}
