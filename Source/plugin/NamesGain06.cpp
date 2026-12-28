// What players type for the four devices of drive/registerGain06.cpp, and for two pedals that are no blocks of their own because their circuit is one that is here:
// the Sun Face (the round fuzz with a trimmer in front and a bias knob) and the Ultimate Octave (the flocked octave fuzz with other values).
#include "SourceNames.h"

#include <unordered_map>

const char* searchNamesGain06 (const std::string& blockId) noexcept
{
    static const std::unordered_map<std::string, const char*> table {
        { "drive.levanter", "SansAmp GT2|SansAmp GT-2|Sans Amp GT2|Tech 21 GT2|Tech21 GT2|GT2|GT-2|SansAmp|샌즈앰프 GT2|산스앰프 GT2|테크21 GT2" },
        { "drive.gorse", "SL Drive|SLDrive|Xotic SL|Super Lead pedal|Plexi in a box|조틱 SL 드라이브|SL 드라이브|엑조틱 SL" },
        { "drive.ironstone", "Neve 1073|1073|Neve|Neve Preamp|Neve EQ|1073 EQ|1073 Preamp|Neve Channel|1073LB|1073SPX|BAE 1073|Console Preamp|Mic Preamp|니브 1073|니브|니브 프리앰프|콘솔 프리앰프" },
        { "fuzz.clay", "Sun Face|Sunface|Analog Man Sun Face|Analogman Sunface|Sun Face NKT275|NKT275|Sun Face germanium|선페이스|썬페이스|아날로그맨 선페이스" },
        { "fuzz.shale", "Sun Face BC108|Sunface BC108|Sun Face silicon|Analog Man BC108|선페이스 실리콘" },
        { "fuzz.flock", "Ultimate Octave|Fulltone Ultimate Octave|Fulltone Octave|Ultimate Octave Fuzz|얼티밋 옥타브|풀톤 옥타브" },
    };
    const auto i = table.find (blockId);
    return i == table.end() ? "" : i->second;
}
