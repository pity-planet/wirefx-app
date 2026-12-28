// Cabinets with four drivers. One row is one block; see Docs/cab-engine.md.
// The keys of the drivers and the source of every number are in research/specs/cab.json.
#include "CabBlock.h"

namespace mr::cab
{
namespace
{
const Cabinet kCabinets[] {
    {
        .id = "cab.tweed-410", .name = "Wheat 4x10", .reference = "Fender Bassman 4x10 with Jensen P10R",
        .box = Box::open, .driver = "p10r", .columns = 2, .rows = 2, .frame = 256.0,
        .width = 597.0, .height = 568.0, .depth = 267.0, .chassis = 95.0, .litres = 47.0, .openness = 0.6,
        .level = 1.0 },
    {
        .id = "cab.broad-410", .name = "Broad Stage 4x10", .reference = "Fender Super Reverb 4x10",
        .note = "The source does not name the speaker and the originals had several makes; a documented ceramic ten stands in.",
        .box = Box::open, .driver = "copperhead", .columns = 2, .rows = 2, .frame = 256.0,
        .width = 638.0, .height = 632.0, .depth = 267.0, .chassis = 95.0, .litres = 57.8, .openness = 0.6 },
    {
        .id = "cab.weave-412m", .name = "Weave 4x12 Medium", .reference = "Marshall 4x12 with Celestion G12M-25",
        .box = Box::closed, .driver = "g12m25", .columns = 2, .rows = 2,
        .width = 770.0, .height = 755.0, .depth = 365.0, .litres = 149.2,
        .panel = 15.0, .brace = true },
    {
        .id = "cab.weave-412e", .name = "Weave 4x12 Early", .reference = "Marshall 4x12 with Celestion G12M-20",
        .note = "The reissue of the driver stands in for the early one.",
        .box = Box::closed, .driver = "hm20", .columns = 2, .rows = 2,
        .width = 770.0, .height = 755.0, .depth = 365.0, .litres = 149.2,
        .panel = 15.0, .brace = true },
    {
        .id = "cab.weave-412h", .name = "Weave 4x12 Heavy", .reference = "Marshall 4x12 with Celestion G12H-30",
        .box = Box::closed, .driver = "g12h30", .columns = 2, .rows = 2,
        .width = 770.0, .height = 755.0, .depth = 365.0, .litres = 149.2,
        .panel = 15.0, .brace = true,
        .level = 1.5 },
    {
        .id = "cab.modern-412t", .name = "Arena 4x12 Scooped", .reference = "Marshall 1960A / 1960B 4x12 with Celestion G12T-75",
        .note = "Angled moves the top edge closer and turns the microphones by 9 degrees, both our estimate.",
        .box = Box::closed, .driver = "g12t75", .columns = 2, .rows = 2,
        .width = 770.0, .height = 755.0, .depth = 365.0, .litres = 149.2,
        .panel = 15.0, .particleBoard = true, .brace = true,
        .option = { "Angled", "Straight" }, .angledFront = true },
    {
        .id = "cab.modern-412v", .name = "Arena 4x12 Vocal", .reference = "Marshall 1960AV 4x12 with Celestion G12 Vintage",
        .note = "This version of the driver has no published curve; it is that of the common version with 1.4 dB less presence, our estimate.",
        .box = Box::closed, .driver = "mv70", .columns = 2, .rows = 2,
        .width = 770.0, .height = 755.0, .depth = 365.0, .litres = 149.2,
        .panel = 15.0, .particleBoard = true, .brace = true },
    {
        .id = "cab.budget-412", .name = "Practice Stack 4x12", .reference = "Marshall MG412 4x12 with Celestion G12-412MG",
        .note = "The source is not sure of the model, and that the back is sealed could not be confirmed.",
        .box = Box::closed, .driver = "mg30", .columns = 2, .rows = 2,
        .width = 671.0, .height = 671.0, .depth = 356.0, .litres = 110.6,
        .panel = 15.0, .particleBoard = true },
    {
        .id = "cab.plate-412", .name = "Black Plate 4x12", .reference = "Park 75 4x12 with Celestion G12H-30",
        .note = "Which cone the original has is not stated; the 55 Hz version is our choice because the source describes thick lows.",
        .box = Box::closed, .driver = "h55", .columns = 2, .rows = 2,
        .width = 770.0, .height = 755.0, .depth = 365.0, .litres = 149.2,
        .panel = 15.0, .brace = true,
        .level = 1.5 },
    {
        .id = "cab.head-412", .name = "Headroom 4x12", .reference = "Hiwatt 4x12 with Fane drivers",
        .note = "A current driver of the same maker stands in for the original one.",
        .box = Box::closed, .driver = "fane", .columns = 2, .rows = 2,
        .width = 737.0, .height = 762.0, .depth = 356.0, .litres = 139.6,
        .panel = 25.0,
        .level = 1.0 },
    {
        .id = "cab.deep-412", .name = "Deep Closed 4x12", .reference = "MESA/Boogie Rectifier Standard 4x12 with Celestion Vintage 30",
        .box = Box::closed, .driver = "v30", .columns = 2, .rows = 2,
        .width = 765.0, .height = 835.0, .depth = 362.0, .litres = 163.1,
        .panel = 19.0 },
    {
        .id = "cab.tight-412", .name = "Tight Closed 4x12", .reference = "Diezel 4x12 with Celestion Vintage 30",
        .box = Box::closed, .driver = "v30", .columns = 2, .rows = 2,
        .width = 745.0, .height = 745.0, .depth = 365.0, .litres = 142.1,
        .brace = true, .frontLoaded = true, .grille = 0.012 },
    {
        .id = "cab.slab-412", .name = "Slab 4x12", .reference = "Orange PPC412 4x12 with Celestion Vintage 30",
        .box = Box::closed, .driver = "v30", .columns = 2, .rows = 2,
        .width = 740.0, .height = 770.0, .depth = 365.0, .litres = 146.1 },
    {
        .id = "cab.slab-412e", .name = "Slab 4x12 Mild", .reference = "Orange 4x12 with Eminence drivers",
        .note = "The driver is not named exactly; a documented one of the same maker stands in.",
        .box = Box::closed, .driver = "gb128", .columns = 2, .rows = 2,
        .width = 740.0, .height = 770.0, .depth = 365.0, .litres = 146.1,
        .level = 1.5 },
    {
        .id = "cab.cross-412", .name = "Crosswise 4x12", .reference = "Bogner Uberkab 4x12, two Vintage 30 and two G12T-75",
        .box = Box::closed, .driver = "v30", .columns = 2, .rows = 2,
        .width = 756.0, .height = 781.0, .depth = 356.0, .litres = 147.2,
        .panel = 15.0,
        .otherDriver = "g12t75", .option = { "Vocal", "Scooped" } },
    {
        .id = "cab.cross-412g", .name = "Crosswise 4x12 Green", .reference = "Bogner Ubercab 4x12 with Celestion Greenback",
        .box = Box::closed, .driver = "g12m25", .columns = 2, .rows = 2,
        .width = 756.0, .height = 781.0, .depth = 356.0, .litres = 147.2,
        .panel = 15.0 },
    {
        .id = "cab.tall-412", .name = "Tall 4x12", .reference = "ENGL E412XXL 4x12 with Celestion Vintage 30",
        .box = Box::closed, .driver = "v30", .columns = 2, .rows = 2,
        .width = 740.0, .height = 840.0, .depth = 380.0, .litres = 167.9,
        .panel = 15.0, .brace = true }
};
} // namespace

void addQuadCabinets (Registry& r) { for (const auto& c : kCabinets) add (r, c); }
} // namespace mr::cab
