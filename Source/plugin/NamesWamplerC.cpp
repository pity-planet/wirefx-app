// What players type for the pedals of drive/registerWamplerC.cpp, modulation/TradewindTremolo.cpp, modulation/ElevenShores.cpp and
// delay/SaltReel.cpp.
#include "SourceNames.h"

#include <unordered_map>

const char* searchNamesWamplerC (const std::string& blockId) noexcept
{
    static const std::unordered_map<std::string, const char*> table {
        { "drive.topsail", "Thirty Something|Wampler Thirty Something|Wampler Ace Thirty|Ace 30|Wampler AC30|Wampler Vox|30 Something|에이스 써티|서티 섬싱|왐플러 복스" },
        { "drive.firebox", "Dracarys|Wampler Dracarys|Dracarys High Gain|Ola Englund pedal|드라카리스" },
        { "drive.windlass", "cataPulp|Wampler Catapulp|Cata Pulp|Wampler Orange|카타펄프|캐터펄프|왐플러 오렌지" },
        { "modulation.tradewind-tremolo", "Latitude|Latitude Deluxe|Wampler Latitude|Wampler Tremolo|Latitude Tremolo|래티튜드|왐플러 트레몰로" },
        { "delay.saltreel", "Faux Tape Echo|Faux Tape|FTE|FTE V2|Wampler Tape Echo|Wampler Delay|포 테이프 에코|왐플러 딜레이" },
        { "modulation.eleven-shores", "Terraform|Wampler Terraform|Wampler Modulation|Terraform Modulation|테라폼|왐플러 모듈레이션" },
    };
    const auto i = table.find (blockId);
    return i == table.end() ? "" : i->second;
}
