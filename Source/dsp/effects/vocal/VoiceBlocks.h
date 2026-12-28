#pragma once
// The blocks that make a voice sing in tune, sing along with itself or stop being one.

namespace mr
{
class Registry;
void addVocalVoices (Registry&);
} // namespace mr

namespace mr::vocal
{
void addTune (Registry&);               // True Note
void addHarmony (Registry&);            // Chord Voices
void addDoubler (Registry&);            // Shadow Take
void addRegisterShift (Registry&);      // Register Shift
void addVocoder (Registry&);            // Talking Bands
void addChoir (Registry&);              // Side Stage
void addWhisperAndRobot (Registry&);    // Night Whisper, Tin Voice
} // namespace mr::vocal
