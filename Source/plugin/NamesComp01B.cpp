// What players type for the compressors of dynamics/BareLamp.cpp and for the dbx 160X of RackCompressors.cpp. The
// 160XT and the 160A are the 160X with other sockets and a later board: their sheets give the same figures, so they are names and no blocks.
#include "SourceNames.h"

#include <unordered_map>

const char* searchNamesComp01B (const std::string& blockId) noexcept
{
    static const std::unordered_map<std::string, const char*> table {
        { "dynamics.bare-lamp", "Compulator|Demeter Compulator|Demeter Opto Compulator|Opto Compulator|COMP-1|COMP1|Demeter Compressor|Demeter COMP-1|디미터 컴퓨레이터|디미터 컴프레서|컴퓨레이터" },
        { "dynamics.rms-vca", "160X|dbx 160X|dbx160X|160XT|dbx 160XT|dbx160XT|160A|dbx 160A|dbx160A|dbx compressor|디비엑스 160|디비엑스 160A|디비엑스 컴프레서" },
    };
    const auto i = table.find (blockId);
    return i == table.end() ? "" : i->second;
}
