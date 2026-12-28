// Bass cabinets, first part.
// One row is one block; see Docs/cab-engine.md. The keys of the drivers and the source
// of every number are in research/specs/cab.json.
#include "CabBlock.h"

namespace mr::cab
{
namespace
{
const Cabinet kCabinets[] {
    {
        .id = "cab.yellow-b410", .name = "Courier 4x10", .reference = "Markbass Standard 104HR 4x10",
        .note = "The published 35 Hz comes without a level; port and driver resonance are set so that the box is 10 dB down there. The crossover of "
                "the horn is our estimate.",
        .box = Box::vented, .driver = "mark10", .resonance = 41.0, .columns = 2, .rows = 2, .frame = 256.0,
        .width = 590.0, .height = 598.0, .depth = 480.0, .litres = 121.3, .tuning = 32.0,
        .rearPort = true, .lined = true, .frontLoaded = true,
        .hornFrom = 3500.0, .hornAt = 0.2, .hornSign = -1.0,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.pacific-b410", .name = "Pacific 4x10", .reference = "Fender Bassman 410 Neo",
        .note = "The maker of the cabinet names the make of the driver but not the model; a documented neodymium ten stands in. That the box is "
                "ported could not be confirmed. The published 40 Hz comes without a level; the port is tuned to be 10 dB down there. The crossover of "
                "the horn is our estimate.",
        .box = Box::vented, .driver = "s2010", .columns = 2, .rows = 2, .frame = 260.0,
        .width = 622.0, .height = 660.0, .depth = 413.0, .litres = 119.7, .tuning = 40.0,
        .lined = true,
        .hornFrom = 3500.0, .hornAt = 0.2, .hornSign = 1.0,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.north-b212", .name = "Northern 2x12", .reference = "Darkglass DG212N 2x12",
        .note = "A retailer calls the box closed; the maker does not say. The resonance of the driver is set to meet the published 36 Hz at -10 dB.",
        .box = Box::closed, .driver = "dark12", .resonance = 38.25, .rows = 2,
        .width = 465.0, .height = 740.0, .depth = 435.0, .litres = 105.0,
        .lined = true, .frontLoaded = true,
        .hornFrom = 2000.0, .hornAt = 0.24, .hornSign = -1.0,
        .microphone = "m421", .distance = 10.0,
        .level = 1.0 },
    {
        .id = "cab.north-b410", .name = "Northern 4x10", .reference = "Darkglass DG410N 4x10",
        .note = "That the box is closed could not be confirmed. The resonance of the driver is set to meet the published 36 Hz at -10 dB.",
        .box = Box::closed, .driver = "dark10", .resonance = 35.75, .columns = 2, .rows = 2, .frame = 256.0,
        .width = 610.0, .height = 634.0, .depth = 430.0, .litres = 117.8,
        .lined = true, .frontLoaded = true,
        .hornFrom = 2000.0, .hornAt = 0.2, .hornSign = -1.0,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.amber-b115", .name = "Amber 1x15", .reference = "Orange OBC115 1x15",
        .note = "The driver is that of the current version; the first one had another make. The tuning of the port is our estimate.",
        .box = Box::vented, .driver = "xl15", .frame = 385.0,
        .width = 630.0, .height = 525.0, .depth = 460.0, .litres = 107.8, .tuning = 42.0,
        .lined = true,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.amber-b410", .name = "Amber 4x10", .reference = "Orange OBC410 4x10",
        .note = "That the box is ported could not be confirmed, and the tuning is our estimate.",
        .box = Box::vented, .driver = "xl10", .columns = 2, .rows = 2, .frame = 256.0,
        .width = 625.0, .height = 640.0, .depth = 465.0, .litres = 133.7, .tuning = 44.0,
        .lined = true,
        .microphone = "m421", .distance = 10.0,
        .level = -1.0 },
    {
        .id = "cab.amber-b810", .name = "Amber 8x10", .reference = "Orange OBC810 8x10",
        .note = "Each pair of drivers has a chamber of its own, as in the original. Sellers call it ported at the rear, one owner calls it closed; "
                "the tuning of the port is our estimate.",
        .box = Box::vented, .driver = "xl10", .columns = 2, .rows = 4, .frame = 256.0,
        .width = 630.0, .height = 1250.0, .depth = 460.0, .litres = 255.7, .sections = 4, .tuning = 40.0,
        .rearPort = true, .lined = true,
        .microphone = "m421", .distance = 10.0,
        .level = -1.0 },
    {
        .id = "cab.orchard-b118", .name = "Orchard 1x18", .reference = "Eden D118 1x18",
        .note = "Size and port are estimates too. The only figure we found, 42 Hz from a forum, is missed by 4 Hz.",
        .box = Box::vented, .driver = "eden18", .frame = 457.0,
        .width = 610.0, .height = 720.0, .depth = 510.0, .litres = 163.9, .tuning = 39.5,
        .lined = true,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.orchard-b410", .name = "Orchard 4x10", .reference = "Eden D410XLT 4x10",
        .note = "Port and driver resonance are set to meet the published 50 Hz at -3 dB. The crossover of the original falls by 18 dB per octave, "
                "this one by 12.",
        .box = Box::vented, .driver = "eden10", .resonance = 39.5, .columns = 2, .rows = 2, .frame = 260.0,
        .width = 584.0, .height = 699.0, .depth = 470.0, .litres = 138.2, .tuning = 42.5,
        .lined = true,
        .hornFrom = 3500.0, .hornAt = 0.2, .hornSign = 1.0,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.power-b115", .name = "Power Station 1x15", .reference = "MESA/Boogie Standard PowerHouse 1x15",
        .note = "Width and depth are those of a sister model; the height, the tuning of the port and the crossover of the horn are our estimate.",
        .box = Box::vented, .driver = "mesa15", .frame = 385.0,
        .width = 622.0, .height = 635.0, .depth = 502.0, .litres = 144.0, .tuning = 42.0,
        .lined = true,
        .hornFrom = 3500.0, .hornAt = 0.26, .hornSign = -1.0,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.power-b210", .name = "Power Station 2x10", .reference = "MESA/Boogie Standard PowerHouse 2x10",
        .note = "Width and depth are those of a sister model; the height, the tuning of the port and the crossover of the horn are our estimate.",
        .box = Box::vented, .driver = "mesa10", .columns = 2, .frame = 256.0,
        .width = 622.0, .height = 425.0, .depth = 502.0, .litres = 93.5, .tuning = 50.0,
        .lined = true,
        .hornFrom = 3500.0, .hornAt = 0.16, .hornSign = -1.0,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.power-b410", .name = "Power Station 4x10", .reference = "MESA/Boogie Standard PowerHouse 4x10",
        .note = "The size is that of the older version. The tuning of the port and the crossover of the horn are our estimate.",
        .box = Box::vented, .driver = "mesa10", .columns = 2, .rows = 2, .frame = 256.0,
        .width = 622.0, .height = 638.0, .depth = 502.0, .litres = 144.7, .tuning = 45.0,
        .lined = true,
        .hornFrom = 3500.0, .hornAt = 0.2, .hornSign = -1.0,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.power-b610", .name = "Power Station 6x10", .reference = "MESA/Boogie PowerHouse 6x10",
        .note = "The tuning of the port and the crossover of the horn are our estimate. Whether the box is divided inside is not published; it counts "
                "as one.",
        .box = Box::vented, .driver = "mesa10", .columns = 2, .rows = 3, .frame = 256.0,
        .width = 622.0, .height = 933.0, .depth = 502.0, .litres = 215.6, .tuning = 42.0,
        .lined = true,
        .hornFrom = 3500.0, .hornAt = 0.2, .hornSign = -1.0,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.power-b810", .name = "Power Station 8x10", .reference = "MESA/Boogie Standard PowerHouse 8x10",
        .note = "The tuning of the port and the crossover of the horn are our estimate. Whether the box is divided inside is not published; it counts "
                "as one.",
        .box = Box::vented, .driver = "mesa10", .columns = 2, .rows = 4, .frame = 256.0,
        .width = 667.0, .height = 1168.0, .depth = 502.0, .litres = 293.0, .tuning = 40.0,
        .lined = true,
        .hornFrom = 3500.0, .hornAt = 0.2, .hornSign = -1.0,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.ridge-b610", .name = "Ridge 6x10", .reference = "Bergantino NV610 6x10",
        .note = "The driver of the original is undocumented; a documented ceramic ten stands in, with its resonance shifted to be 3 dB down at the "
                "published 48 Hz, which comes without a level.",
        .box = Box::closed, .driver = "b810", .resonance = 34.5, .columns = 2, .rows = 3, .frame = 256.0,
        .width = 610.0, .height = 914.0, .depth = 381.0, .litres = 150.0,
        .lined = true, .frontLoaded = true,
        .microphone = "m421", .distance = 10.0,
        .level = -1.5 },
    {
        .id = "cab.flag-b115", .name = "Flagship 1x15", .reference = "Ampeg SVT-15E 1x15",
        .note = "The manual does not say whether the box is sealed, and the comparison chart of the maker calls it ported but lists no port. The "
                "published 12 dB per octave between the -3 and -10 dB points is that of a sealed box, so this one is sealed, with the driver "
                "resonance set to meet both points.",
        .box = Box::closed, .driver = "ampeg15", .resonance = 32.25, .frame = 385.0,
        .width = 559.0, .height = 610.0, .depth = 407.0, .litres = 96.6,
        .lined = true, .panel = 15.0, .frontLoaded = true,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.flag-b410", .name = "Flagship 4x10", .reference = "Ampeg SVT-410HE 4x10",
        .note = "The driver resonance is set for the published 60 Hz at -3 dB and 43 Hz at -10 dB, which come out at 64 and 41 Hz.",
        .box = Box::closed, .driver = "ampeg10p", .resonance = 37.75, .columns = 2, .rows = 2, .frame = 256.0,
        .width = 610.0, .height = 635.0, .depth = 407.0, .litres = 110.6,
        .lined = true, .panel = 15.0, .frontLoaded = true,
        .hornFrom = 4000.0, .hornAt = 0.2, .hornSign = -1.0,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.flag-b810", .name = "Flagship 8x10", .reference = "Ampeg SVT-810E, Heritage SVT-810E and SVT-810AV 8x10",
        .note = "Each pair of drivers has a sealed chamber of its own, as in the original. The driver is the one sold as a replacement for this "
                "cabinet, with its resonance shifted to meet the published 58 Hz.",
        .box = Box::closed, .driver = "b810", .resonance = 42.75, .columns = 2, .rows = 4, .frame = 256.0,
        .width = 660.0, .height = 1219.0, .depth = 406.0, .litres = 226.0, .sections = 4,
        .lined = true, .panel = 15.0, .frontLoaded = true,
        .microphone = "m421", .distance = 10.0,
        .level = -0.5 },
    {
        .id = "cab.flag-b410d", .name = "Flagship 4x10 Deep", .reference = "Ampeg SVT-410HLF 4x10",
        .note = "Port and driver resonance are set to meet the published 48 Hz at -3 dB and 28 Hz at -10 dB.",
        .box = Box::vented, .driver = "ampeg10p", .resonance = 33.5, .columns = 2, .rows = 2, .frame = 256.0,
        .width = 762.0, .height = 610.0, .depth = 483.0, .litres = 163.5, .tuning = 26.0,
        .lined = true, .panel = 15.0, .frontLoaded = true,
        .hornFrom = 4000.0, .hornAt = 0.2, .hornSign = -1.0,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.flag-b410x", .name = "Flagship 4x10 Pro", .reference = "Ampeg PR-410HLF 4x10",
        .note = "The size of the box is our estimate. The published 33 Hz comes without a level; the port is tuned to be 10 dB down there. The "
                "crossover of the horn is our estimate.",
        .box = Box::vented, .driver = "ampeg10p", .upper = 3800.0, .compliance = 70.0, .columns = 2, .rows = 2, .frame = 256.0,
        .width = 660.0, .height = 762.0, .depth = 483.0, .litres = 177.8, .tuning = 42.5,
        .lined = true, .frontLoaded = true,
        .hornFrom = 3500.0, .hornAt = 0.21, .hornSign = -1.0,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.flag-b112", .name = "Flagship 1x12", .reference = "Ampeg SVT-112AV 1x12",
        .note = "A documented twelve of the same make stands in for the custom driver. The port is tuned for the published 70 Hz at -3 dB and 35 Hz "
                "at -10 dB, which come out at 68 and 38 Hz. The crossover of the horn is our estimate. Its switch has three steps in the original.",
        .box = Box::vented, .driver = "delta12b", .frame = 306.0,
        .width = 610.0, .height = 432.0, .depth = 406.0, .litres = 72.9, .tuning = 40.5,
        .lined = true, .panel = 15.0,
        .hornFrom = 3500.0, .hornAt = 0.17, .hornSign = -1.0,
        .microphone = "m421", .distance = 10.0,
        .level = 3.0 },
    {
        .id = "cab.tower-b808", .name = "Tower 8x8", .reference = "Ampeg Venture VB-88 8x8",
        .note = "The driver of the original is undocumented; a documented ceramic eight stands in. It is 10 dB down at 42 Hz; the published figure is "
                "28 Hz, without a level. The crossover of the horn is our estimate. Whether the box is divided inside is not published; it counts as "
                "one.",
        .box = Box::vented, .driver = "beta8", .columns = 2, .rows = 4, .frame = 210.0,
        .width = 510.0, .height = 1160.0, .depth = 400.0, .litres = 168.0, .tuning = 45.0,
        .lined = true,
        .hornFrom = 3500.0, .hornAt = 0.17, .hornSign = -1.0,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.flip-b115", .name = "Flip Top 1x15", .reference = "Ampeg B-15 Portaflex 1x15",
        .note = "The make of the driver changed over the years. The box is that of 1966, a single baffle with a port; the tuning is our estimate.",
        .box = Box::vented, .driver = "b15drv", .frame = 385.0,
        .width = 533.0, .height = 533.0, .depth = 356.0, .litres = 67.8, .tuning = 48.0,
        .lined = true,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.work-b115", .name = "Workhorse 1x15", .reference = "SWR WorkingPro 1x15",
        .note = "Size, front port and crossover are those of the model it replaced. Port and driver resonance are set to meet the published 40 Hz at "
                "-6 dB. The piezo tweeter of the original is treated as a small horn.",
        .box = Box::vented, .driver = "swr15", .resonance = 34.5, .frame = 385.0,
        .width = 591.0, .height = 514.0, .depth = 470.0, .litres = 100.9, .tuning = 31.0,
        .lined = true,
        .hornFrom = 5000.0, .hornAt = 0.26, .hornSign = -1.0,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.hall-b410", .name = "Clear Hall 4x10", .reference = "SWR Goliath 4x10",
        .note = "Port and driver resonance are set to meet the published 40 Hz at -3 dB. The crossover of the horn is our estimate.",
        .box = Box::vented, .driver = "swr10", .resonance = 28.0, .columns = 2, .rows = 2, .frame = 256.0,
        .width = 584.0, .height = 641.0, .depth = 467.0, .litres = 125.2, .tuning = 32.0,
        .lined = true,
        .hornFrom = 5000.0, .hornAt = 0.2, .hornSign = 1.0,
        .microphone = "m421", .distance = 10.0 }
};
} // namespace

void addBassCabinets (Registry& r) { for (const auto& c : kCabinets) add (r, c); }
} // namespace mr::cab
