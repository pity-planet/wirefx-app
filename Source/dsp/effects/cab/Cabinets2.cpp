// Cabinets with two 12-inch drivers. One row is one block; see Docs/cab-engine.md.
// The keys of the drivers and the source of every number are in research/specs/cab.json.
#include "CabBlock.h"

namespace mr::cab
{
namespace
{
const Cabinet kCabinets[] {
    {
        .id = "cab.chapel-212", .name = "Chapel 2x12", .reference = "Vox AC30 2x12 with alnico Celestion (blue T530, silver T1088)",
        .box = Box::open, .driver = "blue", .columns = 2,
        .width = 702.0, .height = 556.0, .depth = 265.0, .chassis = 120.0, .litres = 50.5, .openness = 0.55,
        .level = 2.5 },
    {
        .id = "cab.chapel-212g", .name = "Chapel 2x12 Ceramic", .reference = "Vox AC30 2x12 with Celestion Greenback",
        .box = Box::open, .driver = "g12m25", .columns = 2,
        .width = 702.0, .height = 556.0, .depth = 265.0, .chassis = 120.0, .litres = 50.5, .openness = 0.55,
        .level = 1.5 },
    {
        .id = "cab.mixed-212", .name = "Mixed Pair 2x12", .reference = "Matchless DC-30 2x12, one G12H-30 and one G12M-25",
        .note = "The maker modifies both drivers in a way it does not publish; stock data are used.",
        .box = Box::open, .driver = "g12h30", .columns = 2,
        .width = 686.0, .height = 533.0, .depth = 267.0, .chassis = 120.0, .litres = 46.9, .openness = 0.5,
        .otherDriver = "g12m25", .option = { "Heavy magnet", "Medium magnet" }, .optionDefault = 2,
        .level = 2.5 },
    {
        .id = "cab.stage-212n", .name = "Big Stage 2x12 Light", .reference = "Fender Twin 2x12 with Jensen C12N",
        .box = Box::open, .driver = "c12n", .columns = 2, .frame = 307.0,
        .width = 673.0, .height = 505.0, .depth = 264.0, .chassis = 95.0, .litres = 45.0, .openness = 0.6,
        .level = 2.0 },
    {
        .id = "cab.stage-212k", .name = "Big Stage 2x12 Heavy", .reference = "Fender Twin Reverb 2x12 with Jensen C12K",
        .box = Box::open, .driver = "c12k", .columns = 2, .frame = 307.0,
        .width = 673.0, .height = 505.0, .depth = 264.0, .chassis = 95.0, .litres = 45.0, .openness = 0.6,
        .level = 0.5 },
    {
        .id = "cab.tuned-212", .name = "Vented Upright 2x12", .reference = "Dr. Z Z Best 2x12 with Celestion Vintage 30",
        .note = "The original is sold with two different drivers; here both are the first type. The tuning of the port is our estimate.",
        .box = Box::vented, .driver = "v30", .rows = 2,
        .width = 489.0, .height = 718.0, .depth = 349.0, .litres = 82.7, .tuning = 70.0,
        .level = 0.5 },
    {
        .id = "cab.solid-212", .name = "Solid State 2x12", .reference = "Roland JC-120 2x12",
        .box = Box::open, .driver = "roland12", .columns = 2, .frame = 306.0,
        .width = 760.0, .height = 570.0, .depth = 280.0, .chassis = 130.0, .litres = 59.6, .openness = 0.5,
        .level = 3.0 },
    {
        .id = "cab.catalogue-212", .name = "Catalogue 2x12", .reference = "Silvertone 1484 2x12 with Jensen C12Q",
        .note = "The size of the box is our estimate, and whether its back is sealed could not be confirmed.",
        .box = Box::closed, .driver = "c12q", .columns = 2, .frame = 307.0,
        .width = 686.0, .height = 760.0, .depth = 240.0, .litres = 78.3,
        .panel = 12.0, .particleBoard = true,
        .level = 1.0 },
    {
        .id = "cab.birch-212", .name = "Birch 2x12", .reference = "Orange PPC212 2x12 closed back with Celestion Vintage 30",
        .box = Box::closed, .driver = "v30", .columns = 2,
        .width = 780.0, .height = 530.0, .depth = 375.0, .litres = 107.3,
        .level = 0.5 }
};
} // namespace

void addDoubleCabinets (Registry& r) { for (const auto& c : kCabinets) add (r, c); }
} // namespace mr::cab
