// What players type for the bass preamplifiers and direct boxes of amp/LaneTwoBoosts.cpp, LaneStill.cpp, LaneHarvest.cpp, LaneSixCurves.cpp and
// The makers of the Sadowsky box say that its floor version SBP-2 has the same electronics without the balanced output.
#include "SourceNames.h"

#include <unordered_map>

const char* searchNamesPreamps02A (const std::string& blockId) noexcept
{
    static const std::unordered_map<std::string, const char*> table {
        { "amp.two-boosts", "Sadowsky|Sadowsky preamp|Sadowsky DI|Sadowsky Outboard|Sadowsky Outboard Preamp|SBP-1|SBP1|SBP-2|SBP2|Sadowsky onboard preamp|NYC preamp|사도스키|사도스키 프리앰프|사도스키 베이스 프리앰프|새도스키" },
        { "amp.still-house", "F-2B|F2B|F2-B|F 2B|Alembic|Alembic F2B|Alembic F2-B|Alembic preamp|Alembic tube preamp|알렘빅|알렘빅 F2B|알렘빅 프리앰프" },
        { "amp.harvest-bass", "VTBP-201|VTBP201|VTBP-201S|VTBP201S|VTBP 201S|Demeter|Demeter bass preamp|Demeter tube preamp|Demeter 201|디미터|데메테르|디미터 베이스 프리앰프" },
        { "amp.red-brick", "REDDI|Reddi DI|A-Designs|A Designs|ADesigns REDDI|A-Designs Reddi|A-Designs REDDI|red tube DI|6N1P DI|레디|레디 DI|에이디자인|에이디자인스 레디" },
        { "amp.six-curves", "U5|U-5|Avalon|Avalon U5|Avalon DI|Avalon direct box|Ultra-Five|Ultra Five|Class A DI|아발론|아발론 U5|아발론 유파이브|아발론 디아이" },
    };
    const auto i = table.find (blockId);
    return i == table.end() ? "" : i->second;
}
