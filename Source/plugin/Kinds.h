#pragma once
#include <string>
#include <vector>

// Where an effect is looked for: the categories follow the signal, and inside them it goes
// by what is heard (tape, analog, digital...). Independent of the block's id.
// The list opens with eleven shelves; `group` says on which of them a category stands.
// like: the category whose sign, colour and motion it has, for those of the bass.
struct Category { const char* id; const char* name; int group; const char* like = nullptr; };
namespace onShelf { enum { forGuitar, forTheBass, guitarAmps, bassAmps, instruments, modulations, spatial, pitches, studio, experimental, utilities }; }
struct ShelfInfo { const char* name; const char* holds; const char* sign; };      // holds: said in small letters below it; sign: of which category it has the picture
const std::vector<ShelfInfo>& shelves();
const std::vector<Category>& categories();

struct Kind { int category = 0; int order = 0; std::string name; };
Kind kindOf (const std::string& effectId);
std::string signOfKind (const std::string& effectId);   // the category, or the one that a category of the bass is like
bool forBass (const std::string& effectId);
std::string replacedBy (const std::string& effectId);   // the whole device that stands in the lists instead of this part of it; empty: it stands there itself
int hueOfCategory (const std::string& category);
int hueOf (const std::string& effectId);                 // light::Hue: one colour per kind of effect
std::string cabinetFor (const std::string& ampId);   // empty: it needs none
int popularity (const std::string& effectId);     // 1 is the first to show, 0: not among them

// What stands large on the card of an effect: the scale of its leading value, or a picture that is played (device/Stage.h).
enum class CardPicture { scale, faders, points, microphones };
CardPicture pictureOf (const std::string& effectId);
