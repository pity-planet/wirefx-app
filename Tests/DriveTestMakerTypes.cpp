// Three boosts, four overdrives and two distortions of a maker who publishes the controls and
// a sentence about each: against the behaviour the specification asks for, measured from outside.
#include "DriveTestTools.h"

#include "../Source/dsp/effects/drive/Shapes.h"

using namespace drivetest;

namespace
{
Samples tone (std::vector<double> hz, double amplitude, double seconds = 1.0)
{
    Samples x ((size_t) (seconds * kFs));
    for (size_t i = 0; i < x.size(); ++i) { double v = 0.0; for (double f : hz) v += std::sin (2.0 * kPi * f * (double) i / kFs); x[i] = (float) (amplitude * v); }
    return x;
}

double gainDb (Subject& s, double hz, double amplitude = 1.0e-4) // -80 dBFS: far below every bend
{
    s.reset();
    const Samples x = tone ({ hz }, amplitude);
    return db (std::abs (line (s.run (x), hz, 19200) / line (x, hz, 19200)));
}

// Harmonics 2 and up of a tone against its fundamental, dB; [0] is all of them together.
std::vector<double> harmonics (Subject& s, double hz, double amplitude)
{
    s.reset();
    const Samples y = s.run (tone ({ hz }, amplitude));
    const double one = std::abs (line (y, hz, 19200));
    std::vector<double> h { 0.0, 0.0 };
    double sum = 0.0;
    for (int k = 2; k <= 12 && k * hz < 20000.0; ++k) { const double a = std::abs (line (y, k * hz, 19200)) / one; h.push_back (db (a)); sum += a * a; }
    h[0] = 10.0 * std::log10 (sum + 1.0e-30);
    return h;
}

double rangeDb (Subject& s, const char* knob, double hz)
{
    s.set (knob, 0.0); const double least = gainDb (s, hz, 2.0e-5);
    s.set (knob, 120.0); const double most = gainDb (s, hz, 2.0e-5);
    return most - least;
}

// Sum of the lines two notes make that neither of them has, against the notes, dB.
double betweenNotes (const Samples& y, double a, double b)
{
    double notes = 0.0, others = 0.0;
    for (double f : { a, b }) notes += std::norm (line (y, f, 19200));
    for (double f : { b - a, 2 * a - b, 2 * b - a, a + b, 3 * a - 2 * b, 2 * a + b, 2 * b + a })
    {
        const double hz = std::abs (f);
        bool harmonic = hz < 20.0;
        for (int k = 1; k < 6; ++k) harmonic = harmonic || std::abs (hz - k * a) < 1.0 || std::abs (hz - k * b) < 1.0;
        if (! harmonic) others += std::norm (line (y, hz, 19200));
    }
    return 10.0 * std::log10 (others / notes);
}
} // namespace

int main()
{
    section ("drive.mid-push");
    {
        Subject s ("drive.mid-push");
        s.set ("boost", 0.0); s.set ("level", 50.0);
        within ("800 Hz above 100 Hz, Boost 0, dB", gainDb (s, 800.0) - gainDb (s, 100.0), 8.0, 11.0);
        within ("800 Hz above 5 kHz, dB", gainDb (s, 800.0) - gainDb (s, 5000.0), 6.0, 10.0);
        // 0.45 at the input is 1.1 behind the lift. The bend begins at 0.5 and is even.
        const auto h = harmonics (s, 800.0, 0.45);
        within ("third harmonic beyond the bend, dB", h[3], -40.0, -20.0);
        within ("second harmonic, dB", h[2], -300.0, -100.0);
        within ("all harmonics just below the bend, dB", harmonics (s, 800.0, 0.19)[0], -300.0, -100.0);
        close ("from Boost 0 to 120, dB", rangeDb (s, "boost", 800.0), 30.0, 1.0);
    }

    section ("drive.clear-push");
    {
        Subject s ("drive.clear-push");
        s.set ("boost", 0.0); s.set ("level", 50.0);
        double most = -1.0e9, least = 1.0e9;
        for (double hz : { 40.0, 60.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 3500.0, 5000.0 }) { const double g = gainDb (s, hz); most = std::max (most, g); least = std::min (least, g); }
        within ("40 Hz to 5 kHz, highest less lowest, dB", most - least, 0.0, 1.0);
        within ("all harmonics at -18 dBFS, Boost 0, dB (0.1 % is -60)", harmonics (s, 1000.0, 0.125)[0], -300.0, -60.0);
        close ("second harmonic at 0 dBFS, dB", harmonics (s, 440.0, 1.0)[2], -40.0, 1.5);
        within ("all harmonics at -1.2 dBFS, just below the bend, dB", harmonics (s, 440.0, 0.87)[0], -300.0, -100.0);
        close ("from Boost 0 to 120, dB", rangeDb (s, "boost", 1000.0), 24.0, 0.2);
    }

    section ("drive.top-push");
    {
        Subject s ("drive.top-push");
        s.set ("boost", 0.0); s.set ("level", 50.0);
        within ("5 kHz above 100 Hz, Boost 0, dB", gainDb (s, 5000.0) - gainDb (s, 100.0), 13.0, 17.0);
        const auto h = harmonics (s, 1000.0, 0.5 / std::pow (10.0, gainDb (s, 1000.0) / 20.0));
        close ("second harmonic above the third with -6 dBFS at the curve, dB", h[2] - h[3], 6.0, 1.5);
        close ("from Boost 0 to 120, dB", rangeDb (s, "boost", 1000.0), 30.0, 0.2);
    }

    section ("drive.plain");
    {
        Subject s ("drive.plain");
        const auto h = harmonics (s, 400.0, 0.125);
        within ("second harmonic below the third at Drive 50, dB", h[3] - h[2], 15.0, 300.0);
        within ("third harmonic at Drive 50, dB", h[3], -30.0, -12.0);
        s.set ("drive", 0.0);
        double most = -1.0e9, least = 1.0e9;
        for (double hz : { 100.0, 200.0, 500.0, 1000.0, 2000.0, 4000.0 }) { const double g = gainDb (s, hz); most = std::max (most, g); least = std::min (least, g); }
        within ("100 Hz to 4 kHz at Drive 0, highest less lowest, dB", most - least, 0.0, 3.0);
        within ("all harmonics at -18 dBFS, Drive 0, dB", harmonics (s, 400.0, 0.125)[0], -300.0, -40.0);
        // Four fifths of the curve's gain and one fifth of clean signal.
        s.set ("drive", 120.0); const double top = gainDb (s, 1000.0, 2.0e-5); s.set ("drive", 0.0);
        close ("from Drive 0 to 120, dB", top - gainDb (s, 1000.0, 2.0e-5), db (0.8 * std::pow (10.0, 1.8) + 0.2), 0.1);
    }

    section ("drive.round");
    {
        Subject s ("drive.round");
        const auto h = harmonics (s, 220.0, 0.125);
        within ("second harmonic at Drive 50, dB", h[2], -30.0, -6.0);
        // The bias takes its time: the even harmonics of the first moments are weaker.
        s.reset();
        const Samples y = s.run (tone ({ 400.0 }, 0.04, 0.6));
        const auto second = [&] (size_t from) { double a[3] {}; for (int k = 1; k < 3; ++k) { Cx c = 0.0; for (size_t i = from; i < from + 240; ++i) c += (double) y[i] * std::polar (1.0, -2.0 * kPi * 400.0 * k * (double) i / kFs); a[k] = std::abs (c); } return a[2] / a[1]; };
        const double start = second (120), after = second (24000);
        within ("second harmonic half a second in against the first 5 ms, dB", db (after / start), 3.0, 40.0);
        s.set ("drive", 0.0);
        within ("6 kHz against 1 kHz at Drive 0, dB", gainDb (s, 6000.0) - gainDb (s, 1000.0), -8.0, -4.0);
        within ("250 Hz against 1 kHz, dB", gainDb (s, 250.0) - gainDb (s, 1000.0), 2.5, 4.0);
        close ("from Drive 0 to 120, dB", rangeDb (s, "drive", 500.0), 36.0, 0.3);
    }

    section ("drive.grain");
    {
        Subject s ("drive.grain");
        const auto h = harmonics (s, 220.0, 0.125);
        within ("second harmonic at Drive 50, dB", h[2], -40.0, -6.0);
        s.set ("drive", 0.0);
        within ("3 kHz against 500 Hz at Drive 0, dB", gainDb (s, 3000.0) - gainDb (s, 500.0), 3.0, 7.0);
        // Breakup follows the pick: distortion grows steadily with the level.
        double last = -300.0; bool grows = true;
        s.set ("drive", 30.0);
        for (double a : { 0.01, 0.03, 0.08, 0.2 }) { const double all = harmonics (s, 220.0, a)[0]; grows = grows && all > last + 2.0; last = all; }
        yes ("distortion grows with every step of the playing level", grows);
        close ("from Drive 0 to 120, dB", rangeDb (s, "drive", 500.0), 36.0, 0.3);
    }

    section ("drive.register");
    {
        Subject s ("drive.register");
        within ("second harmonic at Drive 50, dB", harmonics (s, 440.0, 0.125)[2], -30.0, -6.0);
        // Two low notes: what comes between them, against the same curve on the whole band
        // with the drive the middle of the range gets.
        const double level = 0.0625;                  // together -18 dBFS
        s.reset();
        const double bands = betweenNotes (s.run (tone ({ 110.0, 165.0 }, level)), 110.0, 165.0);
        Samples full = tone ({ 110.0, 165.0 }, level);
        const double gain = std::pow (10.0, 28.0 / 20.0) / 0.085;
        for (auto& v : full) v = (float) drive::shapes::lopsided (gain * v, 1.0, 0.65, [] (double x) { return drive::shapes::rounded (x, 2.5); });
        const double whole = betweenNotes (full, 110.0, 165.0);
        std::printf ("      between 110 and 165 Hz: %.1f dB in bands, %.1f dB with one curve\n", bands, whole);
        within ("less between two low notes than with one curve, dB", whole - bands, 10.0, 100.0);
        double most = 0.0, least = 1.0e9;
        for (double hz : { 100.0, 400.0, 1200.0, 3000.0 }) { const double r = rangeDb (s, "drive", hz); most = std::max (most, r); least = std::min (least, r); }
        within ("from Drive 0 to 120, least of four bands, dB", least, 37.0, 43.0);
        within ("from Drive 0 to 120, most of four bands, dB", most, 37.0, 43.0);
    }

    section ("drive.workhorse");
    {
        Subject s ("drive.workhorse");
        close ("from Drive 0 to 120, dB", rangeDb (s, "drive", 1000.0), 36.0, 0.2);
        const auto h = harmonics (s, 240.0, 0.125);
        within ("third harmonic at Drive 120, dB", h[3], -11.0, -9.0);
        within ("second harmonic, dB", h[2], -300.0, -50.0);
        s.set ("drive", 50.0);
        close ("4.5 kHz: 3 dB of its own low-pass and what the fixed one takes, against 1 kHz, dB", gainDb (s, 4500.0, 1.0e-5) - gainDb (s, 1000.0, 1.0e-5), -3.01 - 0.57 + 0.09, 0.15);
    }

    section ("drive.even-hand");
    {
        Subject s ("drive.even-hand");
        double most = -300.0, least = 300.0;
        for (double hz : { 82.0, 220.0, 660.0 }) { const double all = harmonics (s, hz, 0.125)[0]; std::printf ("      %.0f Hz: harmonics %.1f dB\n", hz, all); most = std::max (most, all); least = std::min (least, all); }
        within ("82, 220 and 660 Hz at -18 dBFS: spread of the distortion, dB", most - least, 0.0, 6.0);
        // Quiet notes show where the filter stands: 12 dB between 100 Hz and 1 kHz, on top of
        // the high-pass (1.75 dB at 100 Hz) and the two low-passes.
        close ("a note of 1 kHz gets more drive than one of 100 Hz, dB", gainDb (s, 1000.0) - gainDb (s, 100.0), 12.0 + 1.75, 1.5);
        // The filter moves: the same 1 kHz is driven less while a low note sounds.
        s.reset();
        Samples both = tone ({ 1000.0 }, 1.0e-5); const Samples low = tone ({ 100.0 }, 2.0e-4);
        for (size_t i = 0; i < both.size(); ++i) both[i] += low[i];
        const double alone = gainDb (s, 1000.0, 1.0e-4); s.reset();
        const double with = db (std::abs (line (s.run (both), 1000.0, 19200)) / 1.0e-5);
        within ("1 kHz with a low note under it against 1 kHz alone, dB", with - alone, -8.0, -4.0);
        close ("from Drive 0 to 120, dB", rangeDb (s, "drive", 1000.0), 40.0, 0.2);
    }
    return finish();
}
