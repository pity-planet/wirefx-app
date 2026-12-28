// Three pitch pedals against figures of the real ones. The sources stand at each check; none of
// them is what the block itself was drawn from, except where it says "board".
#include "PitchTestTools.h"
using namespace pitchtest;

namespace
{
constexpr double fs = 48000.0;
constexpr int sec = 48000;

// The middle of what the pitch does over two seconds: a shifter that splices jumps for moments.
double usual (const Signal& y, double guess)
{
    std::vector<double> c;
    for (int i = sec; i < 3 * sec; i += 480) c.push_back (cents (momentary (y, i, 1600, fs, guess), guess));
    std::nth_element (c.begin(), c.begin() + (std::ptrdiff_t) (c.size() / 2), c.end());
    return c[c.size() / 2];
}

// Where the energy of a wet sound lies behind short bursts, in ms.
double lag (Unit& u, double hz)
{
    Signal x = silence (26 * sec);
    std::vector<int> at;
    for (int k = 0; k < 20; ++k) at.push_back ((int) ((0.5 + 1.137 * k) * sec));
    for (int c : at) for (int i = 0; i < 288; ++i) x[(size_t) (c + i)] = (float) (0.05 * std::sin (2.0 * kPi * hz * i / fs) * std::sin (kPi * i / 288.0));
    const Signal y = u.fresh (x);
    double sum = 0.0;
    for (int c : at)
    {
        double e = 0.0, m = 0.0;
        for (int i = 0; i < sec / 2; ++i) { const double p = (double) y[(size_t) (c + i)] * y[(size_t) (c + i)]; e += p; m += p * (i - 144); }
        sum += m / e;
    }
    return 1000.0 * sum / (double) at.size() / fs;
}
} // namespace

int main()
{
    // --- EarthQuaker Devices Rainbow Machine -------------------------------------------------------
    {
        Unit u ("pitch.candy-spiral");
        const auto alone = [&] (const char* voice, double pitch)
        {
            u.set ("dry", 0).set ("magicOn", 0).set ("primary", 0).set ("secondary", 0).set (voice, 100).set ("pitch", pitch).set ("spread", 0).set ("level", 0).set ("tone", 14000).set ("tracking", 60);
            return u.fresh (sine (4 * sec, fs, 440.0, 0.03));
        };
        // The manual: from a fourth below to a third above. The chip's own program: a quarter of the speed either way, so
        // the pure intervals 4:3 and 5:4.
        near ("rainbow, Pitch at the top, cents", usual (alone ("primary", 4), 440.0), 386.0, 8.0);
        near ("rainbow, Pitch at the bottom, cents", usual (alone ("primary", -5), 440.0), -498.0, 8.0);
        // Board: the first voice runs through the shifter once more. The manual: on the same side as Pitch.
        near ("rainbow, Secondary with Pitch at the top, cents", usual (alone ("secondary", 4), 440.0 * 1.5625), 0.0, 12.0);
        near ("rainbow, Secondary with Pitch at the bottom, cents", usual (alone ("secondary", -5), 440.0 * 0.5625), 0.0, 12.0);

        // Board: a clock of 80 to 20 kHz (1 nF with 4.7 to 29.7 kOhm) and the middle of a window of 4096 samples.
        alone ("primary", 2);
        near ("rainbow, Tracking at its tight end: mean lag, ms", lag (u.set ("tracking", 26), 1000.0), 26.0, 5.0);
        near ("rainbow, Tracking at its loose end: mean lag, ms", lag (u.set ("tracking", 103), 1000.0), 103.0, 15.0);

        // The maker's manual of 2020: the harmony is as loud as the guitar at about two o'clock, which is 100 % here.
        {
            const Signal x = sine (6 * sec, fs, 440.0, 0.03);
            const auto loud = [&] (double primary, double dry) { return rms (u.set ("tracking", 60).set ("primary", primary).set ("dry", dry).fresh (x), sec, 4 * sec); };
            near ("rainbow, Primary 100 against the guitar, dB", db (loud (100, 0) / loud (0, 100)), 0.0, 1.5);
        }

        // Board: 3.13 in, 15 of 62 kOhm, 1.5 out for the guitar; twice as much instead of 1.5 where Tone shorts the treble.
        u.set ("primary", 0).set ("dry", 100);
        const auto gain = [&] (double hz) { return db (level (u.fresh (sine (sec, fs, hz, 0.05)), sec / 2, sec / 4, fs, hz) / 0.05); };
        near ("rainbow, the guitar itself, Tone bright, dB", gain (5000.0), 1.1, 0.4);
        u.set ("tone", 680);
        near ("rainbow, the guitar itself at 5 kHz, Tone dark, dB", gain (5000.0), 3.6, 1.0);

        // The manual: set low, Magic gives a few more repeats; turned up, it swings by itself. Above the middle of Pitch the
        // trails climb, below it they fall.
        const auto trail = [&] (double pitch, double magic)
        {
            u.set ("dry", 0).set ("primary", 100).set ("secondary", 0).set ("magicOn", 1).set ("magic", magic).set ("pitch", pitch).set ("tone", 14000).set ("tracking", 60);
            Signal x = silence (8 * sec); addTone (x, fs, 330.0, 0.05, 0, sec / 4, 4); return u.fresh (x);
        };
        const Signal few = trail (0, 0), wild = trail (0, 100);
        between ("rainbow, Magic at 0: level 1 s after the note against 0.1 s, dB", db (rms (few, 5 * sec / 4, sec / 10) / rms (few, 7 * sec / 20, sec / 10)), -400, -30);
        between ("rainbow, Magic full, Pitch in the middle: level after 7 s against 1 s, dB", db (rms (wild, 7 * sec, sec / 2) / rms (wild, sec, sec / 2)), -3, 40);
        between ("rainbow, Magic full: it stays in bounds, peak dBFS", db (peak (wild, 6 * sec)), -40, -3);
        const auto highest = [&] (const Signal& s, int from) { double hz = 0.0; strongest (s, from, sec / 10, fs, 60.0, 9000.0, &hz); return hz; };
        const Signal up = trail (4, 50), down = trail (-5, 50);
        between ("rainbow, Pitch up: strongest tone 0.8 s after the note, Hz", highest (up, sec), 900, 9000);
        between ("rainbow, Pitch down: strongest tone 0.5 s after the note, Hz", highest (down, 3 * sec / 4), 30, 230);
    }

    // --- DigiTech Whammy -----------------------------------------------------------------------------
    {
        Unit u ("pitch.treadle");
        u.set ("position", 100).set ("level", 0);
        // The data sheet of the fourth generation: "Detune -4 to -30 cents". The manual: the pedal adds it to the dry sound.
        const Signal x = sine (12 * sec, fs, 440.0, 0.1);
        const auto side = [&] (const char* mode, double c) { return level (u.pick ("mode", mode).fresh (x), sec, 10 * sec, fs, 440.0 * std::pow (2.0, c / 1200.0)); };
        near ("whammy, Detune shallow: 4 cents flat against the dry tone, dB", db (side ("Detune shallow", -4) / side ("Detune shallow", 0)), 0.0, 2.0);
        near ("whammy, Detune deep: 30 cents flat against the dry tone, dB", db (side ("Detune deep", -30) / side ("Detune deep", 0)), 0.0, 1.0);
        between ("whammy, Detune deep: 30 cents sharp, dB", db (side ("Detune deep", 30) / side ("Detune deep", 0)), -400, -40);
        // Players feel no lag on single notes; other shifters of the maker are measured at 12 to 17 ms.
        between ("whammy, an octave up: lag of a short tone, ms", lag (u.pick ("mode", "Bend +1 oct"), 330.0), 0, 12);
        between ("whammy, an octave down: lag of a short tone, ms", lag (u.pick ("mode", "Bend -1 oct"), 330.0), 0, 17);
    }

    // --- Electro-Harmonix POG2 -------------------------------------------------------------------------
    {
        Unit u ("pitch.choir-stack");
        u.set ("dry", 0).set ("oct1", 0).set ("up1", 100).set ("up2", 0).set ("oct2", 0);
        // A thesis on octaves for guitar (Aalto, 2016) measured the family with a pulse and a sweep: 14 ms (POG) and 20 ms
        // (Micro POG) in the treble, more towards the lows; other tones 25 dB below the octave.
        const double treble = lag (u, 3000.0), low = lag (u, 165.0);
        between ("pog, an octave above 3 kHz: lag, ms", treble, 2, 14);
        between ("pog, the lows lag more than the treble, ms", low - treble, 5, 40);
        const Signal y = u.fresh (sine (3 * sec, fs, 440.0, 0.1));
        double other = 0.0;
        for (double hz : { 440.0, 1320.0, 1760.0, 2200.0, 2640.0 }) other = std::max (other, level (y, sec, sec, fs, hz));
        between ("pog, a pure tone an octave up: strongest harmonic, dB", db (other / level (y, sec, sec, fs, 880.0)), -400, -25);
        // The maker: a low-pass of two poles.
        u.set ("cutoff", 500).pick ("q", "1");
        const auto through = [&] (double hz) { return level (u.fresh (sine (2 * sec, fs, 0.5 * hz, 0.1)), sec, sec / 2, fs, hz); };
        near ("pog, Low-pass 500 Hz: from 2 to 4 kHz, dB", db (through (4000.0) / through (2000.0)), -12.3, 1.5);
        // The manual: Detune makes both deeper and faster.
        u.set ("cutoff", 12000);
        const auto sway = [&] (double detune)
        {
            const Signal w = u.set ("detune", detune).fresh (sine (12 * sec, fs, 440.0, 0.1));
            double most = 0.0, turns = 0.0, last = 0.0;
            for (int i = sec; i < 11 * sec; i += 480) { const double c = cents (momentary (w, i, 1600, fs, 880.0), 880.0); most = std::max (most, c); if (last < 0.0 && c >= 0.0) ++turns; last = c; }
            return std::pair { most, turns };
        };
        const auto small = sway (30), large = sway (100);
        yes ("pog, Detune up: deeper and faster", large.first > 1.5 * small.first && large.second > 1.5 * small.second);
    }
    return finish();
}
