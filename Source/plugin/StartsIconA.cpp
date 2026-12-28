#include "Starts.h"

// Settings to begin with for the drives of IconDrivesA.cpp. The levels are written by StartsTest --fit <this file>.
const std::vector<Start>& iconStartsA()
{
    static const std::vector<Start> list {
        { "drive.scoria", "Wall of fuzzy chords", "Gain and bass up, a little less middle: big open chords", "guitar", { { "gain", 6.5f }, { "bass", 6.5f }, { "contour", 4.5f }, { "treble", 7.0f }, { "volume", 7.5f } }, -11.7f, true, 0.0f },
        { "drive.scoria", "Scooped riffs", "Contour far right: tight lows, sharp top, no middle", "guitar", { { "gain", 8.5f }, { "bass", 6.0f }, { "contour", 9.0f }, { "treble", 8.0f }, { "volume", 9.5f } }, -11.0f, false, 0.0f },
        { "drive.scoria", "Mid-heavy lead", "Contour left and full gain: cuts through two guitars", "guitar", { { "gain", 9.0f }, { "bass", 4.0f }, { "contour", 0.8f }, { "treble", 6.5f }, { "volume", 8.0f } }, -11.4f, false, 2.0f },
        { "drive.marram", "Bigger, not dirtier", "Drive low: your own tone, louder into the amp", "guitar", { { "drive", 1.0f }, { "presence", 2.0f }, { "level", 9.0f } }, -2.5f, true, 6.0f },
        { "drive.marram", "Edge of breakup", "Clean when you play softly, rough when you dig in", "guitar", { { "drive", 5.0f }, { "presence", 4.0f }, { "level", 5.5f } }, -7.7f, false, 0.0f },
        { "drive.marram", "Thick and open", "Drive up in the soft mode: dense chords that stay loud", "guitar", { { "drive", 8.5f }, { "presence", 7.0f }, { "mode", 1.0f }, { "level", 5.5f } }, -11.4f, false, 1.0f },
        { "drive.larkspur", "Blues rhythm", "Low drive with the uneven MOSFET pair", "guitar", { { "drive", 1.5f }, { "tone", 5.0f }, { "mode", 0.0f }, { "clip", 1.0f }, { "volume", 5.0f } }, -7.2f, true, 0.0f },
        { "drive.larkspur", "Solo with the second switch", "Boost on: more gain and sustain from the same sound", "guitar", { { "drive", 2.5f }, { "boost", 6.0f }, { "boost-on", 1.0f }, { "tone", 4.5f }, { "clip", 1.0f }, { "volume", 7.0f } }, -9.8f, false, 3.0f },
        { "drive.larkspur", "Open, without diodes", "Comp-Cut: loud and lively, only the hardest strokes bite", "guitar", { { "drive", 1.0f }, { "tone", 5.5f }, { "mode", 2.0f }, { "volume", 2.5f } }, -1.2f, false, 3.0f },
        { "drive.bramble", "Warm crunch", "Smooth drive with a round top, for chords", "guitar", { { "gain", 2.0f }, { "treble", 6.0f }, { "bass", 5.0f }, { "volume", 5.0f } }, -8.8f, true, 0.0f },
        { "drive.bramble", "Violin-like lead", "Long notes: gain up, bass down a little", "guitar", { { "gain", 7.0f }, { "treble", 6.5f }, { "bass", 4.0f }, { "volume", 5.5f } }, -9.1f, false, 2.0f },
        { "drive.sumac", "Chime with grit", "Bright, compressed breakup for arpeggios", "guitar", { { "gain", 1.0f }, { "treble", 7.5f }, { "bass", 5.0f }, { "volume", 5.5f } }, -8.2f, true, 0.0f },
        { "drive.sumac", "Dense crunch", "More gain, thick lows: power chords into a clean amp", "guitar", { { "gain", 5.0f }, { "treble", 6.0f }, { "bass", 7.0f }, { "volume", 5.0f } }, -10.0f, false, 0.0f },
        { "drive.tamarisk", "Louder, nothing else", "A clean push with the tone left alone", "guitar", { { "gain", 0.5f }, { "treble", 5.0f }, { "bass", 5.0f }, { "volume", 10.0f } }, -2.2f, true, 6.0f },
        { "drive.tamarisk", "Fatten single coils", "Bass up, treble down a little, a touch of breakup", "guitar", { { "gain", 5.0f }, { "treble", 4.0f }, { "bass", 7.5f }, { "volume", 4.5f } }, -6.4f, false, 3.0f },
        { "drive.tephra", "Modern stack rhythm", "Tight palm mutes and thick chords into a clean amp", "guitar", { { "gain", 5.0f }, { "tight", 6.0f }, { "bass", 6.0f }, { "treble", 5.0f }, { "presence", 6.0f }, { "volume", 5.5f } }, -11.4f, true, 0.0f },
        { "drive.tephra", "Classic rock crunch", "Little gain, loose lows: chords with air", "guitar", { { "gain", 0.8f }, { "tight", 2.0f }, { "bass", 5.0f }, { "treble", 5.5f }, { "presence", 6.5f }, { "trim", 3.0f }, { "volume", 5.5f } }, -10.4f, false, 0.0f },
        { "drive.tephra", "Singing lead", "Full gain with the top held back", "guitar", { { "gain", 9.0f }, { "tight", 4.0f }, { "bass", 5.0f }, { "treble", 4.0f }, { "presence", 3.0f }, { "volume", 6.0f } }, -12.8f, false, 2.0f },
        { "drive.saffron", "Big clean push", "Eighteen volts of room: hits the amp hard and stays clean", "guitar", { { "drive", 0.5f }, { "treble", 5.5f }, { "bass", 5.0f }, { "level", 5.5f } }, -4.8f, true, 6.0f },
        { "drive.saffron", "Soaring seventies lead", "Drive up: thick, fuzzy sustain with a full low end", "guitar", { { "drive", 8.0f }, { "treble", 5.0f }, { "bass", 5.5f }, { "level", 5.0f } }, -13.3f, false, 2.0f },
        { "drive.gneiss", "British high gain", "Two LEDs: loud, open and direct", "guitar", { { "distortion", 4.0f }, { "tone", 6.0f }, { "voice", 0.0f }, { "level", 5.5f } }, -10.7f, true, 0.0f },
        { "drive.gneiss", "Compressed lead", "Germanium: smooth and long, for fast lines", "guitar", { { "distortion", 8.0f }, { "tone", 5.0f }, { "voice", 2.0f }, { "level", 6.5f } }, -11.5f, false, 2.0f },
        { "drive.verbena", "Country edge", "Low gain, mids forward: clean picking with a rough edge", "guitar", { { "distortion", 1.5f }, { "bass", 5.0f }, { "middle", 7.0f }, { "treble", 6.0f }, { "level", 2.5f } }, -5.0f, true, 0.0f },
        { "drive.verbena", "Session rhythm", "More drive, full tone controls: sits in any mix", "guitar", { { "distortion", 5.5f }, { "bass", 6.0f }, { "middle", 5.0f }, { "treble", 5.0f }, { "level", 3.0f } }, -8.7f, false, 0.0f },
        { "drive.catkin", "Tighten a loud amp", "No gain, lows left in: pushes without going thin", "guitar", { { "gain", 0.0f }, { "low", 5.5f }, { "high", 6.0f }, { "level", 9.0f } }, -1.3f, true, 5.0f },
        { "drive.catkin", "Fat overdrive", "Low up: a mid-humped drive with the bottom it lacks elsewhere", "guitar", { { "gain", 6.0f }, { "low", 7.5f }, { "high", 5.5f }, { "level", 7.5f } }, -7.8f, false, 0.0f },
        { "drive.teasel", "Always on", "Hardly driven: the amp opens up and stays touch sensitive", "guitar", { { "drive", 2.0f }, { "freq", 8.0f }, { "loudness", 5.5f } }, -2.9f, true, 1.0f },
        { "drive.teasel", "Organic crunch", "Drive up: rough and open, never squeezed", "guitar", { { "drive", 7.5f }, { "freq", 6.5f }, { "loudness", 5.5f } }, -9.5f, false, 0.0f },
        { "drive.mimosa", "Blackface glow", "Transparent and warm, for clean chords with a bloom", "guitar", { { "gain", 1.2f }, { "bass", 5.0f }, { "treble", 6.5f }, { "trim", 5.0f }, { "volume", 2.5f } }, -6.6f, true, 0.0f },
        { "drive.mimosa", "Full-range drive", "Trim left and gain up: more of everything", "guitar", { { "gain", 6.0f }, { "bass", 6.0f }, { "treble", 6.0f }, { "trim", 1.0f }, { "volume", 2.5f } }, -9.5f, false, 0.0f },
        { "drive.yucca", "Smoky blues", "Bass in front of the diodes, Glass at noon", "guitar", { { "drive", 1.5f }, { "glass", 5.0f }, { "volume", 7.0f } }, -8.5f, true, 0.0f },
        { "drive.yucca", "Glassy lead", "Burst with the top open and the drive up", "guitar", { { "drive", 5.0f }, { "glass", 7.5f }, { "version", 1.0f }, { "volume", 6.5f } }, -10.5f, false, 2.0f },
        { "drive.clover", "Touch-sensitive clean", "Focus low: stays clean until you mean it", "guitar", { { "drive", 1.0f }, { "focus", 3.0f }, { "volume", 5.0f } }, -8.6f, true, 0.0f },
        { "drive.clover", "Bright bite", "Focus high: breaks up early, with a clear top", "guitar", { { "drive", 5.0f }, { "focus", 8.5f }, { "volume", 4.5f } }, -10.6f, false, 0.0f },
        { "drive.bulrush", "Heavy with lows", "100Hz up: mid drive that keeps the low strings", "guitar", { { "drive", 4.0f }, { "tone", 5.5f }, { "curve", 2.0f }, { "low", 8.0f }, { "volume", 7.0f } }, -7.2f, true, 0.0f },
        { "drive.bulrush", "Smooth solo", "Curve up: long notes without a sharp edge", "guitar", { { "drive", 9.0f }, { "tone", 3.0f }, { "curve", 9.0f }, { "low", 4.0f }, { "volume", 10.0f } }, -8.5f, false, 2.0f },
        { "drive.sprig", "Full boost", "Body left, Drive down: a warm push over the whole range", "guitar", { { "drive", 0.0f }, { "body", 1.0f }, { "volume", 5.5f } }, -6.6f, true, 5.0f },
        { "drive.sprig", "Clear overdrive", "Body right of noon: lean and bright, cuts in a band", "guitar", { { "drive", 5.0f }, { "body", 6.0f }, { "volume", 4.0f } }, -7.1f, false, 0.0f },
    };
    return list;
}
