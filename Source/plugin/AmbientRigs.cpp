// Wide spaces: pads, swells, frozen chords, reversed worlds, tape dreams, clouds.
// Two ways to keep a note clear in front of a huge space are used throughout: the
// note runs dry on row 0 with the space on row 1, or the space ducks while one plays.

#include "RigMaker.h"

namespace
{
using namespace rigs;

void ambient (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = "Ambient";
    {
        Make m (reg, g, "Cathedral of Glass", "Clear notes under a ceiling of octaves", 72, { -5, 1.2f, 1.4f });
        m.instrument (-3); m.path (1);
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -24 }, { "ratio", 3 } });
        m.link (1, 0, 1);
        const auto echo = m.add (0, 2, "delay.driftduck", { { "note", k8D }, { "mix", 34 }, { "feedback", 38 }, { "mode", 2 } });
        const auto glass = m.add (1, 1, "reverb.octave-sky", { { "mix", 100 }, { "shift", 12 }, { "feedback", 78 }, { "size", 75 }, { "shape", 2 } });
        m.add (1, 3, "modulation.studio-chorus", { { "rate", 0.25f }, { "depth", 45 } });
        m.song ("Glass", "Fifths", { set (glass, { { "shift", 7 } }) }, "Dome", { set (glass, { { "feedback", 90 }, { "size", 95 } }), set (echo, { { "mix", 46 }, { "feedback", 50 } }) });
        m.macro (1, glass, "highcut", 2500, 14000); m.macro (2, echo, "mix", 0, 65); m.macro (3, glass, "feedback", 30, 92);
        all.push_back (m.done());
    }
    {   // Hold a chord: it stands still, and the guitar plays on above it.
        Make m (reg, g, "Standing Still", "Second scene freezes the chord you hold", 60, { -8.2f, 0.8f, 2 });
        m.instrument (-2); m.path (1);
        m.link (0, 0, 1);
        m.add (0, 0, "dynamics.photo-sustain", { { "sustain", 4 } });
        const auto hold = m.add (1, 0, "utility.freeze", { { "fadeIn", 350 }, { "fadeOut", 3000 }, { "window", 2 }, { "tone", 7000 } });
        m.add (1, 1, "modulation.voices-chorus", { { "rate", 0.3f }, { "depth", 50 }, { "voices", 2 }, { "mix", 50 } });
        const auto sky = m.add (1, 3, "reverb.cumulus", { { "decay", 14 }, { "mix", 75 }, { "mod", 55 } });
        const auto echo = m.add (0, 3, "delay.chorale", { { "note", k4 }, { "mix", 38 }, { "feedback", 40 } });
        m.add (0, 4, "reverb.motion-hall", { { "decay", 5 }, { "mix", 42 } });
        m.song ("Listen", "Hold", { set (hold, { { "freeze", 1 } }) }, "Hold Bright", { set (hold, { { "freeze", 1 }, { "tone", 16000 } }), set (sky, { { "tone", 8 }, { "decay", 24 } }) });
        m.macro (1, hold, "freeze"); m.macro (2, sky, "decay", 2, 40); m.macro (3, echo, "mix", 0, 65);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Night Organ", "Octaves like pipes behind strings; keys too", 64, { 3.7f, -0.5f, 6.9f });
        m.tags ("organ pipes church keys synth guitar ambient slow 오르간 파이프 교회 건반 신스 기타 앰비언트");
        m.instrument();
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -26 }, { "ratio", 4 } });
        const auto pipes = m.add (0, 1, "pitch.choir-stack", { { "dry", 45 }, { "oct1", 70 }, { "up1", 65 }, { "up2", 35 }, { "attack", 350 }, { "detune", 25 }, { "cutoff", 6500 } });
        const auto horn = m.add (0, 3, "modulation.rotary-tall", { { "distance", 40 }, { "speed", 0 }, { "drive", 1 } });
        const auto nave = m.add (0, 5, "reverb.vast-nave", { { "decay", 11 }, { "mix", 56 }, { "vector", 1 }, { "vectormix", 35 } });
        // The pipes themselves: a chiff, then steady ranks, in the nave.
        const auto keys = m.keys (1, "synth.partial-bank", { -21.4f, -0.9f, -4.3f }, { { "sound", 7 }, { "ff-depth", 0 }, { "bright", 9 }, { "balance", 40 }, { "detune", 3 }, { "attack", 45 }, { "sustain", 100 }, { "release", 420 }, { "vel-bright", 0 }, { "vel-loud", 15 }, { "width", 70 } });
        m.link (5, 1, 0);
        m.song ("Soft", "Full", { set (pipes, { { "oct2", 45 }, { "up2", 60 } }), set (horn, { { "speed", 1 } }), set (keys, { { "bright", 40 }, { "group", 2 } }) }, "Endless", { set (pipes, { { "attack", 650 }, { "dry", 15 } }), set (nave, { { "decay", 20 }, { "mix", 72 } }), set (keys, { { "attack", 450 }, { "release", 1800 }, { "bright", 14 } }) });
        m.macro (1, pipes, "attack"); m.macro (2, pipes, "up2"); m.macro (3, nave, "mix", 0, 90);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Polar Lights", "Endless phase rising through fifths", 70, { 0.7f, 1.4f, 3.7f });
        m.instrument();
        m.add (0, 0, "dynamics.vca-sustain", { { "sustain", 6 } });
        const auto rise = m.add (0, 1, "modulation.endless-phaser", { { "speed", 0.12f }, { "direction", 2 }, { "feedback", 50 }, { "width", 90 } });
        const auto echo = m.add (0, 3, "delay.lattice", { { "note_time", k4 }, { "note_timeb", k4D }, { "cross", 30 }, { "mix", 44 }, { "feedback", 42 }, { "feedbackb", 42 }, { "highcut", 6500 } });
        const auto lights = m.add (0, 5, "reverb.star-field", { { "mode", 2 }, { "mix", 58 }, { "delay", 420 }, { "feedback", 78 }, { "warp", 70 } });
        m.song ("Green", "Violet", { set (lights, { { "mode", 3 }, { "mix", 64 } }) }, "Storm", { set (rise, { { "speed", 0.6f }, { "feedback", 70 } }), set (lights, { { "feedback", 88 }, { "mix", 70 } }) });
        m.macro (1, rise, "speed", 0.03f, 1.5f); m.macro (2, lights, "warp"); m.macro (3, lights, "mix", 0, 90);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Slow Tide", "No pick, only waves that roll in and out", 58, { 1.4f, 1.2f, 6.9f });
        m.instrument();
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -28 }, { "ratio", 4 }, { "attack", 0.3f } });
        const auto tide = m.add (0, 1, "delay.swellbucket", { { "note", k4D }, { "swell", 500 }, { "mix", 62 }, { "feedback", 52 }, { "moddepth", 50 }, { "spread", 90 } });
        const auto sea = m.add (0, 3, "reverb.night-drift", { { "decay", 13 }, { "mix", 62 }, { "mode", 1 }, { "depth", 55 }, { "shape", 2 } });
        m.song ("Low Water", "High Water", { set (sea, { { "mix", 74 }, { "decay", 18 } }) }, "Undertow", { set (tide, { { "swell", 750 }, { "feedback", 62 }, { "mix", 75 } }) });
        m.macro (1, tide, "swell", 60, 1800); m.macro (2, tide, "mix", 0, 85); m.macro (3, sea, "mix", 0, 90);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Attic Cassette", "Warped tape loops fading in the sun", 76, { -8.8f, 0.6f, 1.4f });
        m.instrument();
        m.add (0, 0, "dynamics.photo-sustain", { { "sustain", 5 } });
        const auto worn = m.add (0, 1, "texture.rental-tape", { { "machine", 4 }, { "wow", 55 }, { "flutter", 35 }, { "saturate", 45 }, { "failure", 40 }, { "noise", 0 } });
        const auto loop = m.add (0, 3, "delay.ferric", { { "note", k4D }, { "mix", 48 }, { "feedback", 58 }, { "age", 65 }, { "wow", 60 }, { "crinkle", 50 }, { "machine", 1 } });
        const auto attic = m.add (0, 5, "reverb.worn-and-whole", { { "mix", 50 }, { "decay", 65 }, { "dark", 0 }, { "modify", 70 }, { "tone", 45 } });
        m.song ("Side A", "Side B", { set (worn, { { "machine", 11 }, { "wow", 75 }, { "failure", 75 } }) }, "Run-Out", { set (loop, { { "feedback", 68 }, { "mix", 62 } }), set (attic, { { "decay", 85 }, { "mix", 62 } }) });
        m.macro (1, worn, "wow"); m.macro (2, loop, "mix", 0, 75); m.macro (3, attic, "mix", 0, 85);
        all.push_back (m.done());
    }
    {   // A whole chord taken apart into grains, and the note itself untouched on row 0.
        Make m (reg, g, "Cloud Chamber", "Your chord dissolves into drifting grains", 84, { -12, 4.3f, 4 });
        m.instrument (-4); m.path (1);
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -24 }, { "ratio", 3 } });
        m.link (1, 0, 1);
        const auto grains = m.add (1, 1, "grain.swarm", { { "algorithm", 3 }, { "note", k4 }, { "mix", 100 }, { "activity", 70 }, { "repeats", 60 }, { "shape", 45 }, { "space", 30 } });
        const auto pad = m.add (1, 2, "reverb.grain-pad", { { "mix", 60 }, { "dwell", 65 } });
        const auto sky = m.add (1, 4, "reverb.star-field", { { "mode", 5 }, { "mix", 60 }, { "feedback", 74 } });
        m.add (0, 4, "reverb.open-hall", { { "time", 3 }, { "level", 35 } });
        m.song ("Mist", "Hail", { set (grains, { { "algorithm", 8 } }) }, "Weather", { set (pad, { { "condition", 1 }, { "mix", 80 } }), set (sky, { { "feedback", 86 }, { "mix", 75 } }) });
        m.macro (1, grains, "activity"); m.macro (2, grains, "repeats"); m.macro (3, sky, "mix", 0, 90);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Underwater Nave", "Filters open slowly, everything sways", 62, { -8.3f, 4.2f, 1.3f });
        m.instrument();
        m.add (0, 0, "dynamics.vca-sustain", { { "sustain", 6 } });
        const auto bloom = m.add (0, 1, "filter.env-bloom", { { "speed", 900 }, { "frequency", 5 }, { "q", 3 }, { "mix", 85 } });
        const auto sway = m.add (0, 2, "texture.restless-shoal", { { "rate", 1.6f }, { "depth", 60 }, { "damp", 45 }, { "mix", 80 } });
        const auto echo = m.add (0, 4, "delay.phase", { { "note", k4 }, { "mix", 46 }, { "feedback", 50 }, { "phasedepth", 80 } });
        const auto nave = m.add (0, 6, "reverb.event-horizon", { { "mix", 62 }, { "gravity", 45 }, { "size", 80 }, { "feedback", 20 }, { "high", -6 }, { "moddepth", 50 } });
        m.song ("Shallow", "Deep", { set (bloom, { { "speed", 1800 } }), set (nave, { { "mix", 82 }, { "size", 95 } }) }, "Surface", { off (bloom), set (echo, { { "mix", 56 } }), set (nave, { { "high", 3 } }) });
        m.macro (1, bloom, "speed", 100, 3000); m.macro (2, sway, "depth"); m.macro (3, nave, "mix");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Strings Without Players", "An unseen orchestra for every chord; keys too", 66, { -12.7f, 0.8f, 7.4f });
        m.tags ("strings orchestra section keys synth guitar ambient 스트링 오케스트라 현악 건반 신스 기타 앰비언트");
        m.instrument (-5); m.path (1);
        m.link (0, 0, 1);
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -24 } });
        const auto strings = m.add (1, 0, "pitch.ensemble-haze", { { "level", 0 }, { "wave", 6 }, { "filter", 2800 }, { "decay", 300 }, { "release", 2500 } });
        m.add (1, 1, "dynamics.auto-swell", { { "attack", 380 }, { "decay", 900 } });
        const auto hall = m.add (1, 3, "reverb.era-rack", { { "mode", 0 }, { "decay", 9 }, { "mix", 62 }, { "size", 90 }, { "color", 0 }, { "moddepth", 60 } });
        const auto echo = m.add (0, 3, "delay.felt", { { "note", k4 }, { "mix", 36 }, { "feedback", 38 } });
        m.add (0, 4, "reverb.motion-plate", { { "decay", 4 }, { "mix", 42 } });
        // The orchestra for the keys: strings and wires that swell, in its hall.
        const auto keys = m.keys (2, "synth.attack-and-air", { -20.4f, 1.5f, 4.7f }, { { "sound", 7 }, { "lower-coarse", -12 }, { "attack", 35 }, { "release", 30 }, { "tone-balance", -6 }, { "reverb", 1 }, { "velocity", 45 } });
        m.link (3, 2, 1);
        m.song ("Section", "Tutti", { set (strings, { { "wave", 4 }, { "filter", 5200 } }), set (keys, { { "cutoff", 8 }, { "tone-balance", 8 } }) }, "Alone", { off (strings), set (echo, { { "mix", 50 } }), set (hall, { { "decay", 16 } }), set (keys, { { "cutoff", -10 }, { "attack", 60 } }) });
        m.macro (1, strings, "filter", 600, 9000); m.macro (2, echo, "mix", 0, 65); m.macro (3, hall, "mix", 0, 90);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "World in Reverse", "Everything arrives before you play it", 75, { -9.4f, 1.9f, 1.8f });
        m.instrument();
        m.add (0, 0, "dynamics.photo-sustain", { { "sustain", 6 } });
        const auto back = m.add (0, 1, "delay.rewind", { { "note", k2 }, { "mix", 68 }, { "feedback", 42 }, { "spread", 80 }, { "highcut", 7000 } });
        const auto tail = m.add (0, 3, "reverb.twin-reversal", { { "time", 800 }, { "program", 0 }, { "mix", 58 }, { "feedback", 40 }, { "regen", 55 } });
        const auto hall = m.add (0, 5, "reverb.twin-voice", { { "time", 7 }, { "level", 60 }, { "level1", 45 }, { "level2", 0 } });
        m.song ("Backwards", "Only Backwards", { set (back, { { "mix", 100 } }) }, "Twice", { set (back, { { "feedback", 44 } }), set (tail, { { "mix", 75 } }), set (hall, { { "level1", 70 }, { "time", 9 } }) });
        m.macro (1, back, "mix"); m.macro (2, tail, "mix"); m.macro (3, hall, "level");
        all.push_back (m.done());
    }
    {   // Chords chopped to the beat, each slice thrown into the space.
        Make m (reg, g, "Arctic Pulse", "Hold one chord and it starts to breathe", 104, { -7.8f, 1.1f, 3.2f });
        m.instrument();
        m.add (0, 0, "dynamics.vca-sustain", { { "sustain", 8 } });
        const auto pulse = m.add (0, 1, "modulation.pattern-slicer", { { "duty", 50 }, { "pattern", 4 }, { "attack", 60 }, { "direct", 10 }, { "note", k2 } });
        const auto echo = m.add (0, 3, "delay.volley", { { "note", k8D }, { "mix", 50 }, { "feedback", 58 }, { "filter", 35 } });
        const auto sky = m.add (0, 5, "reverb.air-organ", { { "length", 9 }, { "mix", 52 }, { "sequence", 1 }, { "steprate", 1.73f }, { "scale", 2 }, { "shimmer", 40 } });
        m.song ("Pulse", "Double Time", { set (pulse, { { "pattern", 8 } }) }, "Thaw", { off (pulse), set (sky, { { "mix", 70 }, { "length", 18 } }) });
        m.macro (1, pulse, "direct"); m.macro (2, echo, "mix", 0, 70); m.macro (3, sky, "mix", 0, 90);
        all.push_back (m.done());
    }
    {   // The space holds its breath while you play and fills every rest.
        Make m (reg, g, "Note Before the Flood", "Clear while you play, vast when you stop", 68, { 5.7f, -2.2f, 3.6f });
        m.instrument();
        m.add (0, 0, "dynamics.photo-sustain", { { "sustain", 4 } });
        const auto echo = m.add (0, 2, "delay.courtesy", { { "note", k4 }, { "mix", 58 }, { "feedback", 48 }, { "ducking", 22 }, { "release", 500 } });
        const auto flood = m.add (0, 4, "reverb.big-space", { { "decay", 15 }, { "mix", 78 }, { "ducking", 75 }, { "tone", 6 } });
        m.add (0, 6, "utility.width", { { "width", 100 }, { "lowMono", 140 } });
        m.song ("Shore", "Flood", { set (flood, { { "ducking", 45 }, { "decay", 20 } }) }, "Lead", { set (echo, { { "mix", 66 }, { "feedback", 58 } }), set (flood, { { "ducking", 90 } }) });
        m.macro (1, flood, "ducking"); m.macro (2, echo, "mix", 0, 75); m.macro (3, flood, "mix", 0, 95);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Bells at Low Sun", "Echoes ring an octave higher each time", 80, { -9.2f, 1.1f, 0.5f });
        m.instrument();
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -24 }, { "ratio", 3 } });
        const auto bells = m.add (0, 1, "delay.halo", { { "note", k4D }, { "mix", 54 }, { "feedback", 58 }, { "pitch", 12 }, { "pitchfb", 45 }, { "moddepth", 30 } });
        const auto near = m.add (0, 3, "reverb.scatter-cave", { { "length", 4 }, { "mix", 36 }, { "drag", 40 }, { "reflect", 45 } });
        const auto sheet = m.add (0, 5, "reverb.bright-sheet", { { "time", 8 }, { "level", 62 }, { "moddepth", 40 } });
        m.song ("Octave", "Fifth", { set (bells, { { "pitch", 7 } }) }, "Below", { set (bells, { { "pitch", -12 }, { "highcut", 5000 } }), set (near, { { "mix", 48 } }), set (sheet, { { "time", 10 } }) });
        m.macro (1, bells, "mix", 0, 75); m.macro (2, bells, "pitchfb"); m.macro (3, sheet, "level");
        all.push_back (m.done());
    }
    {   // The guitar as a slow polyphonic synthesizer, the strings themselves far behind.
        Make m (reg, g, "Satellite Garden", "Chords open like a synthesizer pad; keys too", 86, { 0.9f, 1.7f, -0.9f });
        m.tags ("synth synthesizer pad keys guitar ambient slow 신스 신디사이저 패드 건반 기타 앰비언트");
        m.instrument();
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -26 }, { "ratio", 4 } });
        const auto synth = m.add (0, 1, "pitch.night-operator", { { "level", 0 }, { "mix", 72 }, { "sustain", 85 }, { "filter", 45 }, { "modulation", 50 }, { "delayLevel", 0 } });
        const auto rain = m.add (0, 3, "delay.cascade", { { "note", k8D }, { "mix", 48 }, { "feedback", 50 }, { "multiply", 75 }, { "dimension", 65 } });
        const auto sky = m.add (0, 5, "reverb.cumulus", { { "decay", 10 }, { "mix", 52 }, { "mod", 55 } });
        // The pad it speaks of: every chord opens its filter slowly, over the same rain and sky.
        const auto keys = m.keys (1, "synth.five-voice", { -11.3f, 6.4f, 0.4f }, { { "cutoff", 320 }, { "resonance", 3 }, { "env-amount", 5 }, { "filter-keys", 1 }, { "shape-a", 0 }, { "shape-b", 0 }, { "fine-b", 11 }, { "mix-a", 8 }, { "mix-b", 8 }, { "voices", 1 }, { "filter-attack", 0.9f }, { "filter-decay", 2.6f }, { "filter-sustain", 5 }, { "filter-release", 1.6f }, { "amp-attack", 0.18f }, { "amp-sustain", 9 }, { "amp-release", 1.3f }, { "velocity", 1 }, { "spread", 60 } });
        m.link (3, 1, 0);
        m.song ("Garden", "Arpeggio", { set (synth, { { "mode", 2 }, { "mix", 85 } }), set (keys, { { "filter-attack", 0.004f }, { "filter-decay", 0.5f }, { "filter-sustain", 1.5f }, { "amp-attack", 0.004f }, { "amp-decay", 0.8f }, { "amp-sustain", 3 } }) }, "Strings Only", { off (synth), set (rain, { { "mix", 56 } }), set (sky, { { "decay", 18 }, { "mix", 64 } }), set (keys, { { "shape-a", 1 }, { "shape-b", 1 }, { "env-amount", 3 }, { "amp-attack", 0.4f } }) });
        m.macro (1, synth, "filter"); m.macro (2, rain, "mix", 0, 75); m.macro (3, sky, "mix", 0, 90);
        all.push_back (m.done());
    }
    {   // The reverb plays a melody of its own over whatever is held.
        Make m (reg, g, "Music of the Air", "The reverb plays its own slow melody", 96, { -5.6f, 1.1f, 2.3f });
        m.instrument (-3); m.path (1);
        m.link (1, 0, 1);
        m.add (0, 0, "dynamics.photo-sustain", { { "sustain", 6 } });
        const auto echo = m.add (0, 2, "delay.preamprack", { { "note", k4 }, { "mix", 34 }, { "feedback", 38 } });
        const auto organ = m.add (1, 1, "reverb.air-organ", { { "mix", 100 }, { "length", 12 }, { "sequence", 1 }, { "steprate", 0.8f }, { "scale", 2 }, { "shimmer", 55 }, { "glimmer", 40 } });
        m.add (1, 3, "delay.volley", { { "note", k8D }, { "mix", 40 }, { "feedback", 45 } });
        m.song ("Melody", "Dorian", { set (organ, { { "scale", 4 }, { "steprate", 1.6f }, { "filter", 5000 } }) }, "Still Air", { set (organ, { { "sequence", 0 }, { "length", 25 }, { "shimmer", 80 } }), set (echo, { { "mix", 46 } }) });
        m.macro (1, organ, "filter", 400, 12000); m.macro (2, organ, "steprate", 0.3f, 6); m.macro (3, organ, "shimmer");
        all.push_back (m.done());
    }
    {   // Every echo steps to another note: a chord becomes an arpeggio.
        Make m (reg, g, "Clockwork Rain", "Echoes turn one note into an arpeggio", 88, { -5.9f, 1.1f, 2.8f });
        m.instrument();
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -24 }, { "ratio", 3 } });
        const auto steps = m.add (0, 1, "delay.arpeggio", { { "note", k4 }, { "int1", 7 }, { "int2", 12 }, { "len1", 1 }, { "len2", 2 }, { "feedback", 55 }, { "mix", 56 } });
        const auto hall = m.add (0, 3, "reverb.era-rack", { { "mode", 5 }, { "decay", 8 }, { "mix", 52 }, { "size", 80 }, { "moddepth", 55 } });
        m.song ("Fifth and Octave", "Falling", { set (steps, { { "int1", -5 }, { "int2", -12 } }) }, "Downpour", { set (steps, { { "int1", 5 }, { "int2", 10 }, { "feedback", 70 } }), set (hall, { { "decay", 16 }, { "mix", 64 } }) });
        m.macro (1, steps, "mix", 0, 75); m.macro (2, steps, "glide"); m.macro (3, hall, "mix", 0, 90);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Frost on the Strings", "Each note shatters into icy octaves", 74, { -7.5f, -0.1f, 3.1f });
        m.instrument();
        m.add (0, 0, "dynamics.photo-sustain", { { "sustain", 5 } });
        const auto frost = m.add (0, 1, "delay.frost", { { "note", k4D }, { "interval", 6 }, { "slice", 1 }, { "blend", 72 }, { "mix", 54 }, { "feedback", 56 } });
        const auto sky = m.add (0, 3, "reverb.cumulus", { { "decay", 11 }, { "mix", 54 }, { "tone", 7 }, { "mod", 50 } });
        m.song ("Octave", "Fifth Above", { set (frost, { { "interval", 7 }, { "slice", 0 } }) }, "Thaw", { set (frost, { { "interval", 0 }, { "slice", 2 } }), set (sky, { { "decay", 20 }, { "mix", 66 } }) });
        m.macro (1, frost, "mix", 0, 75); m.macro (2, frost, "blend"); m.macro (3, sky, "mix", 0, 90);
        all.push_back (m.done());
    }
    {   // What was played long ago comes back slower, thinner, backwards.
        Make m (reg, g, "Long Memory", "Old phrases return, changed each time", 70, { -5.4f, 0, 0.8f });
        m.instrument();
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -24 }, { "ratio", 3 } });
        const auto memory = m.add (0, 1, "grain.longmemory", { { "note", k2 }, { "amount", 72 }, { "repeats", 42 }, { "spread", 60 }, { "modifier", 0 }, { "modify", -40 } });
        const auto drift = m.add (0, 3, "reverb.night-drift", { { "decay", 9 }, { "mix", 50 }, { "mode", 2 }, { "depth", 50 } });
        m.song ("Yesterday", "Childhood", { set (memory, { { "modify", 60 }, { "repeats", 52 } }) }, "Before", { set (memory, { { "modifier", 1 }, { "amount", 90 }, { "repeats", 58 } }), set (drift, { { "decay", 18 }, { "mix", 64 } }) });
        m.macro (1, memory, "amount"); m.macro (2, memory, "modify"); m.macro (3, drift, "mix", 0, 90);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Two Moons", "One echo climbs in thirds, one in fifths", 92, { -2.9f, 1.3f, 5 });
        m.instrument();
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -24 }, { "ratio", 3 } });
        const auto moons = m.add (0, 1, "delay.harmony", { { "note", k4 }, { "mix", 52 }, { "feedback", 34 }, { "voice1", 2 }, { "voice2", 4 }, { "pan1", -90 }, { "pan2", 90 }, { "highcut", 7000 } });
        m.add (0, 3, "modulation.sweet-chorus", { { "rate", 0.35f }, { "depth", 40 } });
        const auto glow = m.add (0, 5, "reverb.four-climates", { { "program", 3 }, { "decay", 10 }, { "mix", 56 }, { "x", 60 }, { "damp", 25 } });
        m.song ("Third and Fifth", "Octaves", { set (moons, { { "voice1", 7 }, { "voice2", -7 } }) }, "Eclipse", { set (moons, { { "feedback", 52 }, { "mix", 64 } }), set (glow, { { "decay", 18 }, { "mix", 72 } }) });
        m.macro (1, moons, "mix", 0, 75); m.macro (2, moons, "key"); m.macro (3, glow, "mix", 0, 90);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Slow Planet", "Low, dark and turning, an octave down", 54, { -2.9f, 1, 1.6f });
        m.instrument();
        const auto low = m.add (0, 0, "pitch.low-chord", { { "level", 0 }, { "octave", 80 }, { "oct2", 25 }, { "direct", 55 } });
        const auto swell = m.add (0, 1, "dynamics.auto-swell", { { "attack", 260 }, { "decay", 1200 } });
        const auto turn = m.add (0, 2, "modulation.warp-vibe", { { "rate", 0.4f }, { "intensity", 75 }, { "spread", 9 } });
        const auto echo = m.add (0, 4, "delay.dusk", { { "time", 900 }, { "intensity", 6 }, { "echo", 7 }, { "mix", 48 }, { "spread", 80 } });
        const auto space = m.add (0, 6, "reverb.umbra", { { "decay", 14 }, { "mix", 58 }, { "pitcha", -12 }, { "pitchb", 7 }, { "crush", 20 }, { "filter", -30 } });
        m.song ("Orbit", "Dark Side", { set (low, { { "oct2", 70 }, { "direct", 25 } }) }, "Approach", { off (swell), set (turn, { { "rate", 1.2f } }), set (echo, { { "mix", 58 } }) });
        m.macro (1, low, "octave"); m.macro (2, turn, "rate", 0.05f, 4); m.macro (3, space, "mix", 0, 90);
        all.push_back (m.done());
    }
    {   // For a bass: the lows stay dry and in the middle, the space gets the rest.
        Make m (reg, g, "Harbor Bass Drone", "Bass: a dark swell over a steady low", 60, { -4, 0.7f, -1.4f });
        m.plays (Plays::bass);
        m.instrument(); m.path (1);
        m.add (0, 0, "dynamics.opto-bass", { { "compress", 5 } });
        m.split (1, 0, 1, 130);
        const auto up = m.add (1, 1, "pitch.choir-stack", { { "dry", 60 }, { "oct1", 0 }, { "up1", 80 }, { "up2", 45 }, { "attack", 500 }, { "cutoff", 4000 } });
        const auto echo = m.add (1, 2, "delay.ripple", { { "note", k4D }, { "mix", 50 }, { "feedback", 50 } });
        const auto fog = m.add (1, 4, "reverb.night-drift", { { "decay", 14 }, { "mix", 66 }, { "mode", 0 }, { "filter", 4 } });
        m.song ("Harbor", "Foghorn", { set (up, { { "up2", 90 }, { "attack", 1200 } }), set (fog, { { "decay", 18 } }) }, "Melody", { set (up, { { "attack", 20 }, { "dry", 100 } }), set (echo, { { "mix", 60 } }) });
        m.macro (1, up, "up1"); m.macro (2, echo, "mix", 0, 75); m.macro (3, fog, "mix", 0, 90);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Submarine Bass Choir", "Bass: chords frozen under a fretless line", 66, { -6.7f, 0.8f, 1.4f });
        m.plays (Plays::bass);
        m.instrument (-1); m.path (1, -2.0f);
        m.link (0, 0, 1);
        m.add (0, 0, "dynamics.opto-bass", { { "compress", 5 } });
        m.add (0, 1, "pitch.fretless", { { "attack", 40 }, { "blur", 0 }, { "resonance", 40 }, { "voicing", 1 }, { "depth", 55 } });
        const auto lines = m.add (0, 3, "modulation.studio-chorus", { { "rate", 0.3f }, { "depth", 45 }, { "lowcut", 200 } });
        const auto echo = m.add (0, 4, "delay.rack83", { { "note", k8D }, { "mix", 34 }, { "feedback", 40 } });
        const auto hold = m.add (1, 0, "utility.freeze", { { "fadeIn", 400 }, { "fadeOut", 3000 }, { "window", 2 } });
        m.add (1, 1, "filter.slope-cut", { { "hpFreq", 160 }, { "lpFreq", 4500 } });
        const auto choir = m.add (1, 3, "reverb.octave-haze", { { "decay", 12 }, { "mix", 90 }, { "intensity", 70 } });
        m.song ("Dive", "Hold", { set (hold, { { "freeze", 1 } }) }, "Ascent", { set (choir, { { "intensity", 95 }, { "decay", 18 } }), set (lines, { { "depth", 65 } }) });
        m.macro (1, hold, "freeze"); m.macro (2, echo, "mix", 0, 60); m.macro (3, choir, "intensity");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Choir in the Fog", "Voice: one singer, a whole nave answers", 66, { -3.3f, -0.7f, 1.1f });
        m.plays (Plays::voice);
        m.voice (0, -1); m.path (1);
        m.add (0, 0, "vocal.strip", { { "gate", 12 }, { "level", 50 }, { "lowCut", 100 } });
        m.link (1, 0, 1);
        const auto choir = m.add (1, 1, "vocal.choir", { { "singers", 10 }, { "sections", 3 }, { "level", 0 }, { "lead", -60 } });
        const auto nave = m.add (1, 3, "reverb.vast-nave", { { "mix", 78 }, { "decay", 10 }, { "vector", 5 }, { "vectormix", 30 }, { "modulate", 45 } });
        const auto echo = m.add (0, 3, "delay.driftduck", { { "note", k4 }, { "mix", 30 }, { "feedback", 35 }, { "mode", 2 }, { "duckpost", 55 } });
        m.add (0, 4, "reverb.motion-plate", { { "decay", 3.4f }, { "mix", 36 }, { "lowcut", 180 } });
        m.song ("Lead", "Nave", { set (choir, { { "singers", 16 } }), lift (nave, 3) }, "Angels", { set (nave, { { "vectormix", 75 }, { "decay", 18 } }), set (echo, { { "mix", 42 } }) });
        m.macro (1, choir, "level", -30, 6); m.macro (2, echo, "mix", 0, 60); m.macro (3, nave, "vectormix");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Paper Ghosts", "Voice: whispers run backwards around you", 72, { -8.2f, -1.5f, -1.5f });
        m.plays (Plays::voice);
        m.voice (0, -1); m.path (1);
        m.add (0, 0, "vocal.strip", { { "gate", 12 }, { "level", 55 }, { "lowCut", 110 }, { "air", 3 } });
        m.link (1, 0, 1);
        const auto ghosts = m.add (1, 1, "vocal.whisper", { { "whisper", 85 }, { "smear", 60 }, { "level", 4 } });
        const auto back = m.add (1, 2, "delay.backhand", { { "note", k4D }, { "mix", 85 }, { "feedback", 45 }, { "spread", 100 } });
        const auto mist = m.add (1, 4, "reverb.swirl-hall", { { "time", 7 }, { "level", 75 }, { "lowcut", 200 } });
        const auto hall = m.add (0, 4, "reverb.mellow-hall", { { "time", 4 }, { "level", 48 }, { "lowcut", 180 } });
        m.song ("Near", "Haunted", { lift (mist, 4), set (ghosts, { { "smear", 140 } }) }, "Vanish", { set (back, { { "feedback", 65 } }), set (hall, { { "time", 9 }, { "level", 80 } }) });
        m.macro (1, ghosts, "whisper"); m.macro (2, back, "feedback", 0, 75); m.macro (3, hall, "level");
        all.push_back (m.done());
    }
}

void shoegaze (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = "Shoegaze";
    {
        Make m (reg, g, "Sugar Static", "Sweet fuzz blurred by a backward room", 112, { -6.5f, -2.3f, 0.7f });
        m.instrument();
        const auto fuzz = m.add (0, 0, "fuzz.loam", { { "sustain", 7 }, { "tone", 5 } });
        m.add (0, 1, "cab.weave-412m");
        const auto blur = m.add (0, 3, "reverb.twin-reversal", { { "time", 402 }, { "program", 0 }, { "mix", 56 }, { "feedback", 35 }, { "regen", 50 }, { "mod", 45 } });
        const auto chorus = m.add (0, 4, "modulation.sweet-chorus", { { "rate", 0.4f }, { "depth", 60 } });
        const auto hall = m.add (0, 6, "reverb.swirl-hall", { { "time", 5 }, { "level", 55 } });
        m.song ({ set (fuzz, { { "sustain", 8.5f } }), set (hall, { { "level", 70 } }) }, { set (fuzz, { { "sustain", 9 }, { "tone", 7 } }), set (blur, { { "mix", 40 } }), set (chorus, { { "depth", 80 } }) });
        m.macro (1, fuzz, "sustain"); m.macro (2, blur, "mix"); m.macro (3, hall, "level");
        all.push_back (m.done());
    }
    {   // The hall stands in front of the fuzz: the tail breaks up with the note.
        Make m (reg, g, "Melted Amplifier", "The reverb itself is what gets fuzzed", 94, { -7, -1.9f, 2 });
        m.instrument();
        const auto hall = m.add (0, 0, "reverb.swirl-hall", { { "time", 4 }, { "level", 60 }, { "moddepth", 70 } });
        const auto fuzz = m.add (0, 1, "fuzz.peat", { { "sustain", 6 }, { "tone", 4.5f } });
        m.add (0, 2, "cab.plain-412");
        const auto echo = m.add (0, 4, "delay.driftduck", { { "note", k4 }, { "mix", 34 }, { "feedback", 42 }, { "mode", 2 }, { "moddepth", 45 } });
        const auto plate = m.add (0, 6, "reverb.motion-plate", { { "decay", 5 }, { "mix", 40 } });
        m.song ({ set (hall, { { "level", 80 } }), set (fuzz, { { "sustain", 7.5f } }) }, { set (echo, { { "mix", 48 } }), set (plate, { { "decay", 9 }, { "mix", 52 } }), set (fuzz, { { "tone", 6.5f } }) });
        m.macro (1, fuzz, "sustain"); m.macro (2, hall, "level"); m.macro (3, plate, "mix", 0, 80);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Soft Focus", "Clean chords, slightly out of tune, glowing", 88, { -9.4f, -1.1f, 2 });
        m.instrument();
        m.add (0, 0, "dynamics.vca-sustain", { { "sustain", 6 } });
        const auto arm = m.add (0, 1, "modulation.studio-vibrato", { { "colour", 0 }, { "note", k1 }, { "depth", 38 }, { "wave", 1 } });
        m.add (0, 2, "texture.twin-decks", { { "saturation", 35 }, { "blend", 50 }, { "lag", 18 }, { "wobble", 72 }, { "spread", 90 } });
        const auto glow = m.add (0, 4, "reverb.night-drift", { { "decay", 8 }, { "mix", 58 }, { "mode", 2 }, { "depth", 65 }, { "shape", 1 } });
        const auto echo = m.add (0, 5, "delay.ripple", { { "note", k8D }, { "mix", 36 }, { "feedback", 42 } });
        const auto haze = m.add (0, 6, "reverb.octave-haze", { { "decay", 6 }, { "mix", 36 }, { "intensity", 45 } });
        m.song ({ set (haze, { { "mix", 50 }, { "intensity", 65 } }) }, { set (arm, { { "depth", 65 } }), set (glow, { { "mix", 75 }, { "decay", 12 } }) });
        m.macro (1, arm, "depth"); m.macro (2, echo, "mix", 0, 60); m.macro (3, glow, "mix", 0, 90);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Burning Choir", "A wall of fuzz with voices on top", 76, { -9.5f, -0.8f, -0.1f });
        m.instrument (-1); m.path (1, -1.0f);
        const auto fuzz = m.add (0, 0, "fuzz.marl", { { "sustain", 7.5f }, { "tone", 5 } });
        m.add (0, 1, "cab.weave-412h");
        m.link (2, 0, 1);
        m.add (0, 3, "modulation.take-doubler", { { "voices", 1 }, { "slop", 45 } });
        const auto echo = m.add (0, 4, "delay.volley", { { "note", k4 }, { "mix", 30 }, { "feedback", 38 } });
        const auto choir = m.add (1, 3, "reverb.halo", { { "mix", 100 }, { "decay", 10 }, { "intensity", 70 }, { "lowcut", 250 } });
        m.song ({ lift (choir, 3) }, { set (fuzz, { { "sustain", 9 }, { "tone", 6.5f } }), set (echo, { { "mix", 44 } }), set (choir, { { "decay", 18 }, { "intensity", 85 } }) });
        m.macro (1, fuzz, "sustain"); m.macro (2, choir, "intensity"); m.macro (3, choir, "decay", 2, 30);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Late Summer Drift", "Flanged clean lines in an endless hall", 82, { -7.7f, -1.4f, 3.7f });
        m.instrument();
        m.add (0, 0, "dynamics.ota-squash", { { "sustain", 6 } });
        const auto flange = m.add (0, 1, "modulation.studio-flanger", { { "rate", 0.12f }, { "depth", 65 }, { "resonance", 45 }, { "separation", 120 } });
        m.add (0, 2, "cab.solid-212");
        const auto echo = m.add (0, 4, "delay.lattice", { { "note_time", k8D }, { "note_timeb", k4 }, { "cross", 25 }, { "mix", 46 }, { "feedback", 42 }, { "feedbackb", 42 } });
        const auto hall = m.add (0, 6, "reverb.era-rack", { { "mode", 5 }, { "decay", 11 }, { "mix", 58 }, { "size", 90 }, { "moddepth", 65 } });
        const auto drive = m.spare (0, 3, "drive.plain", { { "drive", 55 } });
        m.song ({ on (drive), set (hall, { { "mix", 64 } }) }, { on (drive, { { "drive", 85 } }), set (echo, { { "mix", 54 }, { "feedback", 52 }, { "feedbackb", 52 } }) });
        m.macro (1, flange, "resonance"); m.macro (2, echo, "mix", 0, 70); m.macro (3, hall, "mix", 0, 90);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Broken Carousel", "Trembling drive and echoes in reverse", 108, { -11.2f, 1.2f, -0.8f });
        m.instrument();
        const auto drive = m.add (0, 0, "drive.flint", { { "distortion", 5 }, { "filter", 4 } });
        m.add (0, 1, "cab.chapel-212g");
        const auto shake = m.add (0, 2, "modulation.crossover-tremolo", { { "bass", 700 }, { "treble", 700 }, { "level", 0 }, { "note", k8T }, { "depth", 80 }, { "phase", 120 } });
        const auto back = m.add (0, 4, "delay.backroom", { { "note", k4 }, { "reverse", 1 }, { "room", 60 }, { "volume", 65 }, { "feedback", 48 }, { "modulation", 70 } });
        const auto hall = m.add (0, 6, "reverb.orbit-hall", { { "decay", 6 }, { "mix", 48 }, { "orbit", 90 } });
        m.song ({ set (shake, { { "note", k16 } }), set (drive, { { "distortion", 7 } }) }, { off (shake), set (back, { { "room", 85 }, { "feedback", 62 }, { "dry", 60 } }), set (hall, { { "mix", 62 }, { "decay", 10 } }) });
        m.macro (1, shake, "depth"); m.macro (2, back, "volume"); m.macro (3, hall, "mix", 0, 85);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Grey Sky Wall", "Heavy amp drowned in slow, bright weather", 140, { -2.2f, 0.9f, 0.2f });
        m.instrument();
        m.add (0, 0, "dynamics.hard-gate", { { "open", -54 }, { "close", -62 }, { "decay", 200 } });
        const auto amp = m.add (0, 1, "amp.twin-rectifier-100", { { "gain", 5 }, { "mode", 2 }, { "middle", 5.5f }, { "bass", 4 }, { "treble", 5.5f } });
        m.add (0, 2, "cab.deep-412");
        m.add (0, 3, "modulation.take-doubler", { { "voices", 1 }, { "slop", 50 } });
        const auto echo = m.add (0, 5, "delay.amber", { { "note", k8D }, { "mix", 30 }, { "feedback", 40 }, { "output", 2 } });
        const auto sky = m.add (0, 7, "reverb.star-field", { { "mode", 9 }, { "mix", 46 }, { "feedback", 76 }, { "lowcut", 180 } });
        m.song ({ set (sky, { { "mix", 56 } }) }, { set (amp, { { "middle", 7.5f }, { "gain", 6 } }), set (echo, { { "mix", 44 } }), set (sky, { { "feedback", 86 } }) });
        m.macro (1, amp, "gain", 2, 8); m.macro (2, echo, "mix", 0, 60); m.macro (3, sky, "mix", 0, 85);
        all.push_back (m.done());
    }
    {   // An outboard spring driven far too hard, a splintering fuzz behind it.
        Make m (reg, g, "Candy Wreckage", "Pop chords inside a collapsing spring", 124, { -10.2f, -0.1f, -1.6f });
        m.instrument();
        const auto spring = m.add (0, 0, "reverb.cracked-spring", { { "attack", 60 }, { "size", 45 }, { "regen", 60 } });
        const auto fuzz = m.add (0, 1, "fuzz.marl", { { "sustain", 7.5f }, { "tone", 8 }, { "low", -3 } });
        m.add (0, 2, "cab.chapel-212");
        const auto grit = m.spare (0, 3, "delay.converter", { { "note", k8 }, { "mix", 44 }, { "feedback", 48 }, { "bits", 6 }, { "rate", 9000 } });
        const auto room = m.add (0, 5, "reverb.tiled-bath", { { "decay", 1.6f }, { "mix", 44 } });
        const auto hall = m.add (0, 6, "reverb.open-hall", { { "time", 5 }, { "level", 38 } });
        m.song ({ set (spring, { { "attack", 78 } }), set (hall, { { "level", 50 } }) }, { on (grit), set (fuzz, { { "sustain", 9.5f } }), set (room, { { "mix", 55 } }) });
        m.macro (1, fuzz, "sustain"); m.macro (2, spring, "attack"); m.macro (3, room, "mix", 0, 75);
        all.push_back (m.done());
    }
}
} // namespace

void ambientRigs (const mr::Registry& registry, std::vector<StarterRig>& all)
{
    ambient (registry, all);
    shoegaze (registry, all);
}
