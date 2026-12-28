#pragma once
// Which way a harmony voice has to move for the note that is played.

#include "PitchBlock.h"

namespace mr::pitch
{
struct Scale { int count; int notes[8]; };          // semitones above the tonic, rising

// The major key is the first; the rest is a list of common scales.
constexpr Scale kScales[14] {
    { 7, { 0, 2, 4, 5, 7, 9, 11 } },   // major
    { 7, { 0, 2, 3, 5, 7, 9, 10 } },   // dorian
    { 7, { 0, 1, 3, 5, 7, 8, 10 } },   // phrygian
    { 7, { 0, 2, 4, 6, 7, 9, 11 } },   // lydian
    { 7, { 0, 2, 4, 5, 7, 9, 10 } },   // mixolydian
    { 7, { 0, 2, 3, 5, 7, 8, 10 } },   // minor
    { 7, { 0, 1, 3, 5, 6, 8, 10 } },   // locrian
    { 7, { 0, 2, 3, 5, 7, 8, 11 } },   // harmonic minor
    { 7, { 0, 2, 3, 5, 7, 9, 11 } },   // melodic minor
    { 5, { 0, 2, 4, 7, 9 } },          // major pentatonic
    { 5, { 0, 3, 5, 7, 10 } },         // minor pentatonic
    { 6, { 0, 3, 5, 6, 7, 10 } },      // blues
    { 6, { 0, 2, 4, 6, 8, 10 } },      // whole tone
    { 8, { 0, 2, 3, 5, 6, 8, 9, 11 } } // diminished
};

// Rounds a pitch to a semitone and stays there for another 20 cents past the middle,
// so a vibrato does not make the harmony flip. The rest of the bend is passed on.
class NearestNote
{
public:
    void reset() noexcept { note_ = -1000; }
    int update (double midi) noexcept
    {
        if (note_ < -999 || std::abs (midi - note_) > 0.7) note_ = (int) std::lround (midi);
        return note_;
    }
    int note() const noexcept { return note_; }
private:
    int note_ = -1000;
};

// Steps of a seven-note scale as named intervals: a third is two steps. Scales with
// another number of notes are counted note by note in the same way.
// A note outside the key takes the shift of the scale note below it.
inline int scaleShift (const Scale& scale, int key, int note, int steps) noexcept
{
    const int above = ((note - key) % 12 + 12) % 12;
    int degree = 0;
    while (degree + 1 < scale.count && scale.notes[degree + 1] <= above) ++degree;
    const int to = degree + steps, octave = to >= 0 ? to / scale.count : -((scale.count - 1 - to) / scale.count);
    return scale.notes[to - octave * scale.count] + 12 * octave - scale.notes[degree];
}

inline double midiOf (double hertz) noexcept { return 69.0 + 12.0 * std::log2 (hertz / 440.0); }
} // namespace mr::pitch
