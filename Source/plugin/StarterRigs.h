#pragma once
#include "../engine/Engine.h"

// What is plugged in for a preset. Said by the preset itself, never guessed from its name.
enum class Plays { guitar, bass, voice, keys };

// Rigs to begin with. Only blocks that the registry has; a missing one is left out.
// tags: everything a player may type to find it and that is not on the row: artist and album in
// every spelling, the instrument, the way of playing.
// artist, album, year, track, place and ways are filled in by presetFacts(). ways: how a bass is played, any of
// "record finger slap pick drive". place: "Japan" or "Korea", for the bands that are looked for by it.
struct StarterRig
{
    std::string group, name, description; mr::RigState rig; std::string tags;
    Plays plays = Plays::guitar;
    std::string artist, album, ways, place; int year = 0, track = 0;
};
std::vector<StarterRig> starterRigs (const mr::Registry&);

// The records some artists have made, with every song in order. A preset that bears the name of a song
// stands under its album; what has no preset yet is in the table of gaps (StarterRigsTest --gaps).
struct Album { const char* artist; const char* title; int year; const char* songs; };       // songs apart by |
const std::vector<Album>& albums();
void presetFacts (std::vector<StarterRig>&);
