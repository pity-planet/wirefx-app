// Cabinets with one driver: open combos, and two boxes with a port. One row is one block; see Docs/cab-engine.md.
// The keys of the drivers and the source of every number are in research/specs/cab.json.
#include "CabBlock.h"

namespace mr::cab
{
namespace
{
const Cabinet kCabinets[] {
    {
        .id = "cab.oval-609", .name = "Pocket Oval 6x9", .reference = "Supro S6616 combo, one 6x9-inch oval speaker",
        .note = "The oval cone is treated as a round piston of the same area. That the back is open could not be confirmed.",
        .box = Box::open, .driver = "rola69", .frame = 190.0,
        .width = 394.0, .height = 508.0, .depth = 178.0, .chassis = 110.0, .litres = 14.1, .openness = 0.6 },
    {
        .id = "cab.tweed-108", .name = "Parlour Tweed 1x8", .reference = "Fender Champ, one 8-inch speaker",
        .note = "The original's speaker has no published data; a documented 8-inch alnico driver stands in for it.",
        .box = Box::open, .driver = "p8r", .frame = 207.0,
        .width = 343.0, .height = 318.0, .depth = 193.0, .chassis = 90.0, .litres = 7.2, .openness = 0.7,
        .level = 2.0 },
    {
        .id = "cab.studio-110", .name = "Small Studio 1x10", .reference = "Fender Princeton Reverb 1x10 with Eminence Copperhead",
        .box = Box::open, .driver = "copperhead", .frame = 257.0,
        .width = 505.0, .height = 406.0, .depth = 241.0, .chassis = 95.0, .litres = 21.6, .openness = 0.6 },
    {
        .id = "cab.studio-112", .name = "Small Studio 1x12", .reference = "Fender Princeton Reverb 1x12",
        .note = "The source does not name the speaker.",
        .box = Box::open, .driver = "gen12",
        .width = 502.0, .height = 406.0, .depth = 241.0, .chassis = 95.0, .litres = 21.5, .openness = 0.6,
        .level = 1.0 },
    {
        .id = "cab.tweed-112", .name = "Wheat 1x12", .reference = "Fender 5C3 Tweed Deluxe, one 12-inch speaker",
        .box = Box::open, .driver = "p12r", .frame = 306.0,
        .width = 508.0, .height = 425.0, .depth = 241.0, .chassis = 95.0, .litres = 23.2, .openness = 0.7,
        .level = 4.5 },
    {
        .id = "cab.ranch-112", .name = "Ranch 1x12", .reference = "Grammatico LaGrange, one 12-inch Jensen P12Q",
        .box = Box::open, .driver = "p12q", .frame = 306.0,
        .width = 508.0, .height = 406.0, .depth = 241.0, .chassis = 95.0, .litres = 21.7, .openness = 0.7,
        .level = 3.0 },
    {
        .id = "cab.delta-112s", .name = "Delta 1x12 Soft", .reference = "Fender Deluxe, one 12-inch Oxford",
        .box = Box::open, .driver = "oxford12", .frame = 306.0,
        .width = 622.0, .height = 445.0, .depth = 241.0, .chassis = 95.0, .litres = 30.8, .openness = 0.6,
        .level = 1.0 },
    {
        .id = "cab.delta-112k", .name = "Delta 1x12 Firm", .reference = "Fender Deluxe Reverb, one 12-inch Jensen C12K",
        .box = Box::open, .driver = "c12k", .frame = 307.0,
        .width = 622.0, .height = 445.0, .depth = 241.0, .chassis = 95.0, .litres = 30.8, .openness = 0.6,
        .level = 1.0 },
    {
        .id = "cab.swing-112", .name = "Swing Era 1x12", .reference = "Gibson EH-185, one 12-inch field-coil speaker",
        .box = Box::open, .driver = "field12", .frame = 306.0,
        .width = 419.0, .height = 483.0, .depth = 254.0, .chassis = 100.0, .litres = 23.9, .openness = 0.6 },
    {
        .id = "cab.cast-112", .name = "Cast Frame 1x12", .reference = "Custom open-back 1x12 with Electro-Voice EVM12L",
        .note = "The original is a custom build, so the size of the box is our choice.",
        .box = Box::open, .driver = "evm12l", .frame = 310.0,
        .width = 510.0, .height = 470.0, .depth = 280.0, .litres = 41.9, .openness = 0.8,
        .level = 2.5 },
    {
        .id = "cab.cream-112", .name = "Cream Open 1x12", .reference = "Custom open-back 1x12 with Celestion G12M-65",
        .note = "The original is a custom build, so the size of the box is our choice.",
        .box = Box::open, .driver = "g12m65",
        .width = 510.0, .height = 470.0, .depth = 280.0, .litres = 41.9, .openness = 0.8,
        .level = 0.5 },
    {
        .id = "cab.compact-112", .name = "Compact Vented 1x12", .reference = "MESA/Boogie 1x12 extension cabinet with Electro-Voice EVM12L",
        .note = "The tuning of the port is not published; this one reproduces the low end the driver's maker shows for a vented box.",
        .box = Box::vented, .driver = "evm12l", .frame = 310.0,
        .width = 578.0, .height = 419.0, .depth = 324.0, .litres = 50.8, .tuning = 74.0,
        .level = 2.0 },
    {
        .id = "cab.coast-112", .name = "Coastal Combo 1x12", .reference = "MESA/Boogie Mark IV combo, one 12-inch speaker",
        .note = "The driver is a close relative with a little more low mids. That the back is open could not be confirmed.",
        .box = Box::open, .driver = "c90",
        .width = 578.0, .height = 476.0, .depth = 292.0, .chassis = 100.0, .litres = 39.6, .openness = 0.4,
        .level = 1.0 },
    {
        .id = "cab.chapel-112", .name = "Chapel 1x12", .reference = "Vox AC15, one 12-inch blue alnico Celestion",
        .box = Box::open, .driver = "blue",
        .width = 610.0, .height = 556.0, .depth = 265.0, .chassis = 120.0, .litres = 43.6, .openness = 0.55,
        .level = 2.5 },
    {
        .id = "cab.junior-112", .name = "Hall 1x12", .reference = "Divided by 13 JRT 9/15 combo, one Celestion G12H-30",
        .box = Box::open, .driver = "g12h30",
        .width = 559.0, .height = 540.0, .depth = 267.0, .chassis = 110.0, .litres = 39.5, .openness = 0.5,
        .level = 3.0 },
    {
        .id = "cab.lead-112", .name = "Vented Lead 1x12", .reference = "Bogner Shiva 1x12 combo, Celestion Classic Lead 80",
        .note = "The tuning of the port is our estimate.",
        .box = Box::vented, .driver = "cl80",
        .width = 622.0, .height = 584.0, .depth = 267.0, .chassis = 120.0, .litres = 48.0, .tuning = 75.0 }
};
} // namespace

void addSingleCabinets (Registry& r) { for (const auto& c : kCabinets) add (r, c); }
} // namespace mr::cab
