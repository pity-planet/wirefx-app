// Four more closed 4x12 cabinets, and a neutral one of every usual size for guitar and bass.
// One row is one block; see Docs/cab-engine.md. The keys of the drivers and the source
// of every number are in research/specs/cab.json.
#include "CabBlock.h"

namespace mr::cab
{
namespace
{
const Cabinet kCabinets[] {
    {
        .id = "cab.even-412", .name = "Even 4x12", .reference = "Soldano 4x12 with Eminence Legend V12",
        .note = "The data sheet is that of the 8 ohm version of the driver; the original has the 16 ohm one.",
        .box = Box::closed, .driver = "v128", .columns = 2, .rows = 2,
        .width = 711.0, .height = 711.0, .depth = 356.0, .litres = 125.0,
        .panel = 16.0,
        .level = 0.5 },
    {
        .id = "cab.doom-412", .name = "Slow 4x12", .reference = "Sunn 4x12 with Celestion G12T-75",
        .note = "No published size was found, so the box is our estimate.",
        .box = Box::closed, .driver = "g12t75", .columns = 2, .rows = 2,
        .width = 762.0, .height = 800.0, .depth = 380.0, .litres = 164.6,
        .panel = 19.0, .brace = true },
    {
        .id = "cab.map-412g", .name = "Survey 4x12 Mild", .reference = "Modified Lee Jackson 4x12 with Eminence Governor",
        .note = "The original is a modified cabinet of unknown size, so the box is our estimate.",
        .box = Box::closed, .driver = "governor", .columns = 2, .rows = 2,
        .width = 760.0, .height = 760.0, .depth = 360.0, .litres = 145.8,
        .level = 2.0 },
    {
        .id = "cab.map-412c", .name = "Survey 4x12 Power", .reference = "Modified Lee Jackson 4x12 with MESA/Boogie C90",
        .note = "The original is a modified cabinet of unknown size, so the box is our estimate. The driver is a close relative with a little more "
                "low mids.",
        .box = Box::closed, .driver = "c90", .columns = 2, .rows = 2,
        .width = 760.0, .height = 760.0, .depth = 360.0, .litres = 145.8 },
    {
        .id = "cab.plain-108", .name = "Plain 1x8", .reference = "",
        .note = "Stands for a size and a type of back, not for a product; the box is our own design.",
        .box = Box::open, .driver = "gen8", .frame = 207.0,
        .width = 350.0, .height = 340.0, .depth = 200.0, .chassis = 80.0, .litres = 9.1, .openness = 0.7 },
    {
        .id = "cab.plain-110", .name = "Plain 1x10", .reference = "",
        .note = "Stands for a size and a type of back, not for a product; the box is our own design.",
        .box = Box::open, .driver = "gen10", .frame = 256.0,
        .width = 470.0, .height = 410.0, .depth = 230.0, .chassis = 90.0, .litres = 19.4, .openness = 0.7,
        .level = 0.5 },
    {
        .id = "cab.plain-112", .name = "Plain 1x12", .reference = "",
        .note = "Stands for a size and a type of back, not for a product; the box is our own design.",
        .box = Box::open, .driver = "gen12",
        .width = 560.0, .height = 480.0, .depth = 260.0, .chassis = 95.0, .litres = 33.8, .openness = 0.7,
        .level = 1.5 },
    {
        .id = "cab.plain-212", .name = "Plain 2x12", .reference = "",
        .note = "Stands for a size and a type of back, not for a product; the box is our own design.",
        .box = Box::open, .driver = "gen12", .columns = 2,
        .width = 700.0, .height = 530.0, .depth = 270.0, .chassis = 95.0, .litres = 51.5, .openness = 0.6,
        .level = 1.0 },
    {
        .id = "cab.plain-410", .name = "Plain 4x10", .reference = "",
        .note = "Stands for a size and a type of back, not for a product; the box is our own design.",
        .box = Box::closed, .driver = "gen10", .columns = 2, .rows = 2, .frame = 256.0,
        .width = 640.0, .height = 640.0, .depth = 300.0, .litres = 81.1 },
    {
        .id = "cab.plain-412", .name = "Plain 4x12", .reference = "",
        .note = "Stands for a size and a type of back, not for a product; the box is our own design.",
        .box = Box::closed, .driver = "gen12", .columns = 2, .rows = 2,
        .width = 760.0, .height = 760.0, .depth = 360.0, .litres = 145.8 },
    {
        .id = "cab.plain-812", .name = "Plain Full Stack 8x12", .reference = "",
        .note = "Stands for a size and a type of back, not for a product; the box is our own design. Two closed cabinets on top of each other, with "
                "the microphone in front of the upper one.",
        .box = Box::closed, .driver = "gen12", .columns = 2, .rows = 4,
        .width = 760.0, .height = 1520.0, .depth = 360.0, .litres = 295.1, .sections = 2 },
    {
        .id = "cab.plain-b115", .name = "Plain Bass 1x15", .reference = "",
        .note = "Stands for a size and a type of back, not for a product; the box is our own design.",
        .box = Box::open, .driver = "gen15b", .frame = 385.0,
        .width = 600.0, .height = 620.0, .depth = 400.0, .litres = 103.8, .openness = 0.5,
        .lined = true,
        .microphone = "m421", .distance = 10.0,
        .level = 1.0 },
    {
        .id = "cab.plain-b118", .name = "Plain Bass 1x18", .reference = "",
        .note = "Stands for a size and a type of back, not for a product; the box is our own design.",
        .box = Box::open, .driver = "gen18b", .frame = 457.0,
        .width = 680.0, .height = 720.0, .depth = 450.0, .litres = 159.4, .openness = 0.5,
        .lined = true,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.plain-b215", .name = "Plain Bass 2x15", .reference = "",
        .note = "Stands for a size and a type of back, not for a product; the box is our own design.",
        .box = Box::open, .driver = "gen15b", .rows = 2, .frame = 385.0,
        .width = 620.0, .height = 1000.0, .depth = 420.0, .litres = 188.0, .openness = 0.5,
        .lined = true,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.plain-b410", .name = "Plain Bass 4x10", .reference = "",
        .note = "Stands for a size and a type of back, not for a product; the box is our own design.",
        .box = Box::closed, .driver = "gen10b", .columns = 2, .rows = 2, .frame = 256.0,
        .width = 620.0, .height = 620.0, .depth = 430.0, .litres = 117.0,
        .lined = true,
        .microphone = "m421", .distance = 10.0 },
    {
        .id = "cab.plain-b810", .name = "Plain Bass 8x10", .reference = "",
        .note = "Stands for a size and a type of back, not for a product; the box is our own design. Two closed cabinets on top of each other, with "
                "the microphone in front of the upper one.",
        .box = Box::closed, .driver = "gen10b", .columns = 2, .rows = 4, .frame = 256.0,
        .width = 620.0, .height = 1240.0, .depth = 430.0, .litres = 237.7, .sections = 2,
        .lined = true,
        .microphone = "m421", .distance = 10.0 }
};
} // namespace

void addNeutralCabinets (Registry& r) { for (const auto& c : kCabinets) add (r, c); }
} // namespace mr::cab
