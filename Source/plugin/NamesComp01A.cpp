// What players type for the compressors of dynamics/DeepRiver.cpp, FourRungs.cpp, PartedStrings.cpp, and
// BroadCrossing.cpp. The MXR Studio Compressor is the bass compressor in another colour, as its maker told a reviewer.
#include "SourceNames.h"

#include <unordered_map>

const char* searchNamesComp01A (const std::string& blockId) noexcept
{
    static const std::unordered_map<std::string, const char*> table {
        { "dynamics.deep-river", "Cali76 Bass|Cali 76 Bass|Cali76-CB|Cali76CB|Cali76 Compact Bass Compressor|Origin Bass Compressor|1176 bass pedal|칼리76 베이스|칼리 76 베이스|오리진 베이스 컴프레서" },
        { "dynamics.four-rungs", "M87|M-87|M87B|MXR Bass Comp|MXR Bass Compressor|M76|M-76|MXR M76 Studio Compressor|MXR Studio Comp|Bass Innovations compressor|엠엑스알 베이스 컴프레서|베이스 컴프레서" },
        { "dynamics.parted-strings", "MultiComp|Multi Comp|Multicomp|EBS Multi Comp|EBS MultiComp Blue Label|EBS MultiComp Studio Edition|EBS Compressor|TubeSim|이비에스 멀티컴프|멀티컴프|멀티 컴프" },
        { "dynamics.broad-crossing", "SMX|SMX Compressor|Trace Elliot SMX|Trace Elliot Compressor|SMX Dual Compressor Pedal|Trace Elliot Dual Compressor|트레이스 엘리엇 컴프레서|트레이스 엘리엇" },
    };
    const auto i = table.find (blockId);
    return i == table.end() ? "" : i->second;
}
