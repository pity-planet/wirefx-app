#include "Starts.h"

// Sounds to begin with for the modulation pedals that were asked for by name.
// One line for each start, as in Starts.cpp: StartsTest --fit writes the levels.
const std::vector<Start>& iconStartsD()
{
    static const std::vector<Start> list {
        { "modulation.tide-chorus", "Slow and deep", "The dark, heavy sway under clean verses", "guitar", { { "rate", 2.0f }, { "depth", 1.0f } }, -0.1f, true, 0.0f },
        { "modulation.tide-chorus", "Quick and shallow", "Low depth, higher rate: shimmer for picked chords", "guitar", { { "rate", 6.5f }, { "depth", 0.0f } }, -0.4f, false, 0.0f },
        { "modulation.apricot-phaser", "Gentle turn", "One notch, slow: hardly there, never in the way", "guitar", { { "speed", 3.0f } }, 0.9f, true, 0.0f },
        { "modulation.apricot-phaser", "Funk rhythm", "Faster, for clean sixteenth notes", "guitar", { { "speed", 6.5f } }, 1.0f, false, 0.0f },
        { "modulation.tangerine-phaser", "Wide and vocal", "Full sweep with feedback, slow", "guitar", { { "speed", 2.5f }, { "intensity", 3.0f } }, -1.9f, true, 0.0f },
        { "modulation.tangerine-phaser", "Narrow shimmer", "Small sweep without feedback, for clean chords", "guitar", { { "speed", 5.5f }, { "intensity", 0.0f } }, 0.2f, false, 0.0f },
        { "modulation.shingle-phaser", "Rubber sweep", "Six stages with some feedback, for leads and chords", "guitar", { { "rate", 8.0f }, { "feedback", 5.0f }, { "sweep", 0.0f } }, -0.3f, true, 0.0f },
        { "modulation.shingle-phaser", "Parked filter", "Manual: the sweep stands still and colors the tone", "guitar", { { "sweep", 1.0f }, { "manual", 1.5f }, { "feedback", 9.0f } }, 0.9f, false, 0.0f },
        { "modulation.single-tower-phaser", "Liquid", "Slow, deep and even, for clean chords", "guitar", { { "rate", 3.5f }, { "depth", 9.0f }, { "feedback", 3.0f } }, -0.5f, true, 0.0f },
        { "modulation.single-tower-phaser", "Sharp throb", "More feedback and speed, for a line that sings", "guitar", { { "rate", 6.0f }, { "depth", 7.0f }, { "feedback", 7.5f } }, -0.7f, false, 0.0f },
        { "modulation.three-speed-phaser", "Medium", "The middle button: about one turn a second", "guitar", { { "speed", 1.0f } }, 0.1f, true, 0.0f },
        { "modulation.three-speed-phaser", "Slow drift", "The slow button: a sweep over several bars", "guitar", { { "speed", 0.0f } }, -0.7f, false, 0.0f },
        { "modulation.clover-phaser", "Clean and smooth", "Little resonance: movement without a voice of its own", "guitar", { { "rate", 4.0f }, { "depth", 7.0f }, { "res", 2.0f } }, 0.3f, true, 0.0f },
        { "modulation.clover-phaser", "Resonant", "Res up, slow: a vocal sweep for drives", "guitar", { { "rate", 3.0f }, { "depth", 9.0f }, { "res", 8.0f } }, -3.0f, false, 0.0f },
        { "modulation.marina-chorus", "Everyday chorus", "Even and clear, for clean parts", "guitar", { { "rate", 5.0f }, { "depth", 6.0f } }, -0.4f, true, 0.0f },
        { "modulation.marina-chorus", "Chorus left, dry right", "Mode II into both sides: wide, with a firm center", "guitar", { { "rate", 6.0f }, { "depth", 8.0f }, { "mode", 1.0f }, { "output", 1.0f } }, 0.9f, false, 0.0f },
        { "modulation.second-self-chorus", "Dark chorus", "Thick and low-lit, a little out of tune", "guitar", { { "blend", 0.0f }, { "rate", 2.0f }, { "depth", 2.5f }, { "edge", 1.0f } }, 0.0f, true, 0.0f },
        { "modulation.second-self-chorus", "Vibrato only", "The dry sound faded out: a wobbling record", "guitar", { { "blend", 10.0f }, { "rate", 5.0f }, { "depth", 3.5f }, { "edge", 1.0f } }, 2.9f, false, 0.0f },
        { "modulation.four-way-chorus", "Thick double", "Chorus mode: a second player close behind you", "guitar", { { "mode", 2.0f }, { "rate", 3.5f }, { "width", 6.5f }, { "feedback", 1.0f } }, -1.9f, true, 0.0f },
        { "modulation.four-way-chorus", "Hollow flange", "Slow flanger with feedback, for held chords", "guitar", { { "mode", 1.0f }, { "rate", 2.0f }, { "width", 7.5f }, { "tune", 6.0f }, { "feedback", 7.0f } }, -1.1f, false, 0.0f },
        { "modulation.four-way-chorus", "Short slap", "Slapback: one quick repeat, no movement", "guitar", { { "mode", 3.0f }, { "tune", 1.0f }, { "feedback", 3.0f } }, -1.7f, false, 0.0f },
        { "modulation.skerry-chorus", "Studio clean", "Bright and wide awake, for arpeggios", "guitar", { { "speed", 3.5f }, { "width", 5.0f }, { "intensity", 8.0f }, { "mode", 0.0f } }, -0.2f, true, 0.0f },
        { "modulation.skerry-chorus", "Slow flanger", "Flanger with some feedback, under a drive", "guitar", { { "speed", 1.5f }, { "width", 7.0f }, { "intensity", 6.0f }, { "mode", 2.0f } }, -1.5f, false, 0.0f },
        { "modulation.cornflower-chorus", "Bright sway", "A medium chorus that stays quiet in the pauses", "guitar", { { "speed", 4.0f }, { "width", 6.0f } }, -1.5f, true, 0.0f },
        { "modulation.cornflower-chorus", "Two amps", "Stereo: the wet sound opposite on each side", "guitar", { { "speed", 3.0f }, { "width", 7.5f }, { "output", 1.0f } }, -1.7f, false, 0.0f },
        { "modulation.mustard-flanger", "Soft flange", "Little regen: between a chorus and a flanger", "guitar", { { "speed", 3.5f }, { "regen", 3.0f }, { "width", 5.0f }, { "delay", 3.5f } }, -1.1f, true, 0.0f },
        { "modulation.mustard-flanger", "Metal tube", "Regen up and a slow, wide sweep", "guitar", { { "speed", 2.0f }, { "regen", 9.0f }, { "width", 8.0f }, { "delay", 6.0f } }, -0.7f, false, 0.0f },
        { "modulation.walnut-phaser", "Twelve stages, slow", "Six deep dips that crawl through a chord", "guitar", { { "stages", 1.0f }, { "rate", 2.5f }, { "amount", 5.5f }, { "resonance", 4.5f } }, -0.3f, true, 0.0f },
        { "modulation.walnut-phaser", "Metallic buzz", "Hi range: the sweep turns into a tone of its own", "guitar", { { "stages", 0.0f }, { "range", 1.0f }, { "rate", 6.0f }, { "amount", 5.0f }, { "resonance", 5.0f } }, -0.5f, false, 0.0f },
        { "modulation.crossed-lamps-phaser", "Never the same twice", "Two slow sweeps that drift against each other", "guitar", { { "second", 1.0f }, { "rate1", 3.0f }, { "rate2", 4.5f }, { "colour", 4.0f } }, 0.0f, true, 0.0f },
        { "modulation.crossed-lamps-phaser", "Vibrato", "Only the moving sound, with a single sweep", "guitar", { { "second", 0.0f }, { "mode", 1.0f }, { "rate1", 7.5f }, { "high", 5.0f }, { "low", 3.0f }, { "colour", 0.0f } }, 3.0f, false, 0.0f },
        { "modulation.porchlight-tremolo", "Amp-like pulse", "Medium speed and depth for ballads", "guitar", { { "speed", 4.0f }, { "depth", 6.5f } }, -1.1f, true, 0.0f },
        { "modulation.porchlight-tremolo", "Deep and quick", "Nearly on and off, for surf and spy lines", "guitar", { { "speed", 7.0f }, { "depth", 10.0f } }, 4.1f, false, 0.0f },
        { "modulation.lighthouse-tremolo", "Slow and round", "The soft wave at half speed", "guitar", { { "speed", 6.0f }, { "amount", 7.5f }, { "wave", 0.0f }, { "range", 1.0f } }, -2.2f, true, 0.0f },
        { "modulation.lighthouse-tremolo", "Hard pulse", "The hard wave: chords in blocks", "guitar", { { "speed", 6.0f }, { "amount", 9.0f }, { "wave", 1.0f }, { "range", 0.0f } }, -3.5f, false, 0.0f },
        { "modulation.undertow-chorus", "Tight and modern", "Short lag, slow sine: a clean second skin", "guitar", { { "rate", 3.5f }, { "depth", 5.0f }, { "lag", 3.0f }, { "blend", 50.0f } }, 0.0f, true, 0.0f },
        { "modulation.undertow-chorus", "Seasick vibrato", "All wet with a long lag: old tape on a boat", "guitar", { { "rate", 5.0f }, { "depth", 6.5f }, { "lag", 6.5f }, { "blend", 100.0f } }, 2.4f, false, 0.0f },
        { "modulation.rotary-stage", "Slow cabinet", "Chords turn slowly, with a little drive", "guitar", { { "speed", 0.0f }, { "drive", 2.5f } }, 0.3f, true, 0.0f },
        { "modulation.rotary-stage", "Full speed", "Fast rotors close to the microphones, for solos", "guitar", { { "speed", 1.0f }, { "drive", 5.0f }, { "low", 5.0f }, { "high", 5.0f }, { "mode", 1.0f } }, -3.3f, false, 0.0f },
        { "modulation.rotary-four", "Distant cabinet", "Mode I, slow: a wide, calm swirl", "guitar", { { "mode", 0.0f }, { "speed", 0.0f } }, -1.4f, true, 0.0f },
        { "modulation.rotary-four", "Close and fast", "Mode II: a deep throb from the horn", "guitar", { { "mode", 1.0f }, { "speed", 1.0f } }, -1.9f, false, 0.0f },
        { "modulation.rotary-four", "Loud stack with a vibe", "Mode IV: distortion and the lamp-driven phase sound", "guitar", { { "mode", 3.0f }, { "speed", 0.0f }, { "slow", 1.2f }, { "balance", 8.0f }, { "overdrive", 5.0f }, { "effect", 6.0f } }, -5.7f, false, 0.0f },
    };
    return list;
}
