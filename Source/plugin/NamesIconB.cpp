// What players type for the drives of registerWinds.cpp: short forms, other spellings, the device a reissue goes
// back to, and the names in Korean.
#include "SourceNames.h"

#include <unordered_map>

const char* searchNamesB (const std::string& blockId) noexcept
{
    static const std::unordered_map<std::string, const char*> table {
        { "drive.mistral", "SansAmp|Sans Amp|Tech21 SansAmp Classic|샌즈앰프|산스앰프" },
        { "drive.foehn", "EHX Hot Tubes|HotTubes|핫튜브" },
        { "drive.zephyr", "VoodooLab Sparkle Drive|Voodoo Labs Sparkle Drive|스파클드라이브" },
        { "drive.simoom", "DOD FX86|FX86B|DOD Death Metal|데쓰메탈" },
        { "drive.harmattan", "DOD Grunge|FX69|FX69B|그런지" },
        { "drive.buran", "HM3|HyperMetal|하이퍼메탈" },
        { "drive.tramontane", "Plexi Drive|PlexiDrive|플렉시드라이브" },
        { "drive.cierzo", "Plexi Tone|Plexi-Tone|플렉시톤" },
        { "drive.williwaw", "AngryCharlie|앵그리찰리" },
        { "drive.papagayo", "Revv G3 purple|G3 distortion|레브 G3" },
        { "drive.tehuano", "Revv G4 red|G4 distortion|레브 G4" },
        { "drive.kona", "M78|MXR 78 Distortion|Custom Badass 78|배드애스" },
        { "drive.norther", "EQD Palisades|팔리세이드" },
        { "drive.solano", "EQD Westwood|웨스트우드" },
    };
    const auto i = table.find (blockId);
    return i == table.end() ? "" : i->second;
}
