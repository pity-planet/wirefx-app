// Bass cabinets, second part. One row is one block; see Docs/cab-engine.md.
// The keys of the drivers and the source of every number are in research/specs/cab.json.
#include "CabBlock.h"

namespace mr::cab
{
namespace
{
const Cabinet kCabinets[] {
    {
        .id = "cab.hall-b810", .name = "Clear Hall 8x10", .reference = "SWR Megoliath 8x10",
        .note = "Resonance of the driver and tuning of the ports are set so that the box meets the published 37 Hz at -3 dB. The crossover of the horn is our estimate.",
        .box = Box::vented, .driver = "swr10", .resonance = 28.5, .columns = 2, .rows = 4, .frame = 256.0,
        .width = 673.0, .height = 1232.0, .depth = 514.0, .litres = 321.0, .tuning = 30.5,
        .lined = true,
        .hornFrom = 5000.0, .hornAt = 0.2, .hornSign = -1.0,
        .microphone = "m421", .distance = 10.0,
        .level = -1.0 },
    {
        .id = "cab.nord-b410", .name = "Fjord 4x10", .reference = "EBS ProLine 410 4x10",
        .note = "That the box is ported could not be confirmed; the port is tuned to meet the published 70 Hz. The crossover of the horn is our estimate.",
        .box = Box::vented, .driver = "ebs10", .columns = 2, .rows = 2, .frame = 256.0,
        .width = 580.0, .height = 690.0, .depth = 440.0, .litres = 116.0, .tuning = 49.0,
        .lined = true, .frontLoaded = true,
        .hornFrom = 3500.0, .hornAt = 0.2, .hornSign = 1.0,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.light-b112", .name = "Featherweight 1x12", .reference = "Epifani UL 1x12",
        .note = "A documented driver of the same kind stands in for the original one, with its resonance and the port set to meet the published 45 Hz. That the box is ported could not be confirmed, and its size is that of another model of the series. The crossover of the horn is our estimate.",
        .box = Box::vented, .driver = "bn12", .resonance = 48.0,
        .width = 489.0, .height = 425.0, .depth = 429.0, .litres = 60.3, .tuning = 46.0,
        .lined = true,
        .hornFrom = 3500.0, .hornAt = 0.16, .hornSign = -1.0,
        .microphone = "m421", .distance = 10.0,
        .level = 3.5 },
    {
        .id = "cab.brute-b215", .name = "Heavyweight 2x15", .reference = "MESA/Boogie 2x15 with Electro-Voice drivers",
        .note = "The height of the box and the tuning of the port are our estimate; that it is ported could not be confirmed.",
        .box = Box::vented, .driver = "ev15", .rows = 2, .frame = 385.0,
        .width = 622.0, .height = 1016.0, .depth = 502.0, .litres = 235.5, .tuning = 40.0,
        .lined = true,
        .microphone = "m421", .distance = 10.0,
        .level = 2.0 },
    {
        .id = "cab.dome-b215", .name = "Metal Dome 2x15", .reference = "Fender Bassman 2x15 with JBL D130F",
        .box = Box::closed, .driver = "d130", .rows = 2, .frame = 385.0,
        .width = 756.0, .height = 1003.0, .depth = 292.0, .litres = 149.6,
        .lined = true,
        .microphone = "m421", .distance = 10.0,
        .level = 4.0 },
    {
        .id = "cab.sol-b112", .name = "Solstice 1x12", .reference = "Sunn Coliseum 1x12",
        .note = "Nothing is published about this cabinet; every value, the closed box included, is our estimate.",
        .box = Box::closed, .driver = "sunn12", .frame = 306.0,
        .width = 560.0, .height = 560.0, .depth = 400.0, .litres = 86.6,
        .lined = true,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.sol-b118", .name = "Solstice 1x18", .reference = "Sunn Coliseum 1x18",
        .note = "Nothing is published about this cabinet; every value, the closed box included, is our estimate.",
        .box = Box::closed, .driver = "sunn18", .frame = 457.0,
        .width = 710.0, .height = 760.0, .depth = 450.0, .litres = 176.5,
        .lined = true,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.fold-b118", .name = "Folded Horn 1x18", .reference = "Acoustic 360/361 1x18 folded horn",
        .note = "Its size is that of a sister model with the same kind of folded horn. Length, cut-off and upper limit of the path and the volume behind the cone are our estimate.",
        .box = Box::folded, .driver = "cv18", .frame = 457.0,
        .width = 610.0, .height = 1219.0, .depth = 457.0, .litres = 120.0,
        .lined = true,
        .pathLength = 2.0, .pathFrom = 45.0, .pathTo = 700.0,
        .microphone = "m421", .distance = 10.0 }
};
} // namespace

void addMoreBassCabinets (Registry& r) { for (const auto& c : kCabinets) add (r, c); }
} // namespace mr::cab
