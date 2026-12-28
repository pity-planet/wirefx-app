// What players type for the pedals of drive/registerWamplerA.cpp and dynamics/CapstanPedal.cpp.
#include "SourceNames.h"

#include <unordered_map>

const char* searchNamesWamplerA (const std::string& blockId) noexcept
{
    static const std::unordered_map<std::string, const char*> table {
        { "dynamics.capstan", "Ego Comp|Wampler Ego|Ego Compressor V2|Mini Ego|Wampler compressor|에고 컴프레서|에고 컴프|왐플러 컴프레서" },
        { "drive.bowline", "Paisley|Brad Paisley|Paisley Overdrive|Wampler Paisley|페이즐리|페이즐리 드라이브" },
        { "drive.halyard", "Wampler Ecstasy|Ecstasy Overdrive|Euphoria Overdrive|Wampler Euphoria V2|유포리아" },
        { "drive.marlinspike", "TripleWreck|Triple Wreck Distortion|Wampler Rectifier|트리플렉|트리플 렉" },
        { "drive.bulwark", "Sovereign|Wampler Sovereign|Sovereign Distortion V2|소버린" },
        { "drive.carrick", "DualFusion|Dual Fusion V2|Tom Quayle|Quayle signature|듀얼퓨전|듀얼 퓨전|톰 퀘일" },
    };
    const auto i = table.find (blockId);
    return i == table.end() ? "" : i->second;
}
