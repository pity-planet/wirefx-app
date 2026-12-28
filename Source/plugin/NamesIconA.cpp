// What players type for the drives of IconDrivesA.cpp and for the four pedals whose circuit was
// there already under another name. Short forms, both ways of writing, and the names in Korean.
#include "SourceNames.h"

#include <unordered_map>

const char* searchNamesA (const std::string& blockId) noexcept
{
    static const std::unordered_map<std::string, const char*> table {
    { "drive.scoria", "Shred Master|Shredmaster|Marshall Shred Master|슈레드마스터|슈레드 마스터|쉬레드마스터" },
    { "drive.marram", "Hotcake|Hot Cake|Crowther Hotcake|Crowther Hot Cake|핫케이크|핫 케이크|핫케익" },
    { "drive.larkspur", "Full Drive 2|Fulldrive 2|Fulldrive2|FD2|FD-2|Fulltone FD2|Full-Drive 2 MOSFET|Full Drive|풀드라이브|풀 드라이브" },
    { "drive.bramble", "BB Preamp|Xotic BB|BB Preamp AT|비비프리앰프" },
    { "drive.sumac", "AC Booster|Xotic AC|AC부스터" },
    { "drive.tamarisk", "RC Booster|Xotic RC|RC부스터" },
    { "drive.tephra", "BE-OD|BEOD|BE OD|Friedman BEOD|Brown Eye Overdrive|프리드먼|프리드만" },
    { "drive.saffron", "Powerboost|Power Booster|Colorsound Power Booster|Sola Sound Power Boost|파워부스트|파워 부스트" },
    { "drive.gneiss", "Riot|Riot Reloaded|써 라이엇|라이엇" },
    { "drive.verbena", "Mostortion|MT-10|Ibanez MT10|Ibanez Mostortion|모스토션" },
    { "drive.catkin", "Badmonkey|Bad Monkey|Digitech Bad Monkey|XBM|배드몽키|배드 몽키" },
    { "drive.teasel", "Light Speed|Lightspeed Organic Overdrive|Greer Lightspeed|라이트스피드" },
    { "drive.mimosa", "Janray|Jan Ray|Vemuram Janray|잔레이|잰레이" },
    { "drive.yucca", "Eternity|Eternity Burst|Love Pedal Eternity|이터니티" },
    { "drive.clover", "SHOD|Sweet Honey|Sweet Honey OD|Sweet Honey Overdrive|스윗허니|스위트허니" },
    { "drive.bulrush", "Greenrhino|Green Rhino|Green Rhino MkIV|WHE202|WHE207|그린라이노" },
    { "drive.sprig", "LGW|Little Green Wonder|Green Wonder|리틀그린원더" },
    // The circuit of these stands under the name of its sister.
    { "drive.brick", "Drivemaster|Drive Master|DriveMaster|Marshall Drivemaster|Marshall Drive Master|Guvnor|Guv nor|드라이브마스터|드라이브 마스터|거브너" },
    { "drive.ridge", "Super Hard On|Super Hard-On|SHO|Zvex SHO|Z.Vex SHO|Zvex Super Hard On|Z.Vex Super Hard On|슈퍼하드온|슈퍼 하드온" },
    { "drive.moss", "OD808|OD-808|Maxon OD808|Maxon OD-808|맥슨" },
    { "drive.tansy", "OD9|OD-9|Maxon OD9|Maxon OD-9|맥슨" },
    };
    const auto i = table.find (blockId);
    return i == table.end() ? "" : i->second;
}
