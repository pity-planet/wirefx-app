// The shared parts of the family beyond the blocks that are registered: every cabinet
// of the specification built straight from its numbers, among them the bass cabinets
// with a horn and the folded horn; microphones on their own; stored voices; geometry;
// the Fourier transform.
#include "CabTestTheory.h"

#include "../Source/dsp/effects/cab/CabBlock.h"

using namespace cabtest;
namespace cab = mr::cab;

namespace
{
cab::Cabinet cabinetOf (const SpecCabinet& s)
{
    const std::string type = s.type;
    cab::Cabinet c;
    c.id = s.id; c.name = s.name; c.reference = s.reference;
    c.box = type == "open" ? cab::Box::open : (type == "vented" ? cab::Box::vented : (type == "horn" ? cab::Box::folded : cab::Box::closed));
    c.driver = s.driver; c.resonance = s.resonance; c.upper = s.upper; c.compliance = s.vas;
    c.columns = s.columns; c.rows = s.rows; c.frame = s.frame; c.width = s.width; c.height = s.height; c.depth = s.depth;
    c.chassis = s.chassis; c.litres = s.litres; c.sections = s.sections; c.tuning = s.tuning; c.openness = s.openness; c.rearPort = s.rearPort; c.lined = s.lined;
    c.panel = s.panel; c.particleBoard = s.particle; c.brace = s.brace; c.frontLoaded = s.front; c.grille = s.grille;
    c.hornFrom = s.hornFrom; c.hornAt = s.hornAt; c.hornSign = s.hornSign;
    c.pathLength = s.path; c.pathFrom = s.pathFrom; c.pathTo = s.pathTo;
    c.microphone = s.mic; c.distance = s.distance;
    return c;
}

Signal impulse (mr::Effect& fx, int n = 4096)
{
    fx.reset();
    Signal l ((size_t) n), r;
    l[0] = 1; r = l;
    mr::Block b; b.left = l.data(); b.right = r.data(); b.numSamples = n;
    fx.process (b);
    return l;
}
double at (const Signal& h, double f) { return db (std::abs (gain (h, 48000, f))); }

struct Off { double high = 0, low = 0; };
Off compare (const Signal& h, const double (&table)[23])
{
    Off o;
    for (int i = 0; i < 23; ++i) { double& worst = table[i] > -15 ? o.high : o.low; worst = std::max (worst, std::abs (at (h, kHz[i]) - table[i])); }
    return o;
}

// The specification calculated the folded horn without the walls of the room. The control
// of a block has to do something, so here they reflect what comes out of the box, which
// changes its table by two tenths of a dB at the default setting.
void everyCabinet()
{
    std::printf ("All cabinets of the specification, built from its numbers\n");
    Off all; double corner3 = 0, corner10 = 0, fc = 0, qtc = 0, fold = 0, bare = 0; int count = 0, horns = 0;
    double driver = 0, back = 0, floor = 0, mouth = 0;
    for (const auto& s : kSpecCabinets)
    {
        const cab::Cabinet c = cabinetOf (s);
        const cab::Source source (c, false);
        const Theory theory (s);
        const auto low = source.lowEnd (50);
        const auto far = [&] (double f) { const auto x = low.at (f); return db (std::hypot (x.coneRe + x.portRe, x.coneIm + x.portIm)); };
        const auto corner = [&] (double drop) { double f = 400; while (f > 12 && far (f) - far (1000) > -drop) f /= 1.002; return f; };
        corner3 = std::max (corner3, 100 * std::abs (corner (3) / s.f3 - 1)); corner10 = std::max (corner10, 100 * std::abs (corner (10) / s.f10 - 1));
        for (double f : { 25.0, 40.0, 63.0, 100.0, 160.0, 400.0 }) corner3 = std::max (corner3, 100 * std::abs (fromDb (far (f) - theory.farDb (f, 50)) - 1));
        if (s.fc > 0) { fc = std::max (fc, 100 * std::abs (low.resonance / s.fc - 1)); qtc = std::max (qtc, std::abs (low.q - s.qtc)); }

        // Arrivals at 30 cm and 3 cm to the cone, ms.
        const auto& g = source.geometry;
        const auto ms = [] (double path) { return (path - 0.33) / 0.343; };
        if (s.toDriver > 0) driver = std::max (driver, std::abs (ms (std::hypot (g.others[0], 0.33)) - s.toDriver));
        if (s.toBack > 0)   back = std::max (back, std::abs (ms (2 * s.depth / 1000 + std::hypot (*std::min_element (g.edges, g.edges + 4), 0.33)) - s.toBack));
        if (s.toMouth > 0)  mouth = std::max (mouth, std::abs (c.pathLength / 0.343 - s.toMouth));
        floor = std::max (floor, std::abs (ms (std::hypot (2 * (g.driverHeight + 0.05), 0.33)) - s.toFloor));

        cab::CabinetBlock fx (c, cab::CabinetBlock::controls (c));
        const auto params = cab::CabinetBlock::controls (c);
        const auto set = [&] (const char* id, double v) { for (size_t i = 0; i < params.size(); ++i) if (params[i].id == id) { fx.setParameter ((int) i, (float) v); return; } std::printf ("FAIL  no %s\n", id); std::exit (1); };
        fx.prepare (48000, 4096);
        const bool folded = s.path > 0;
        const Off o = compare (impulse (fx), s.table);
        if (folded) fold = o.high; else all.high = std::max (all.high, o.high);
        all.low = std::max (all.low, o.low); ++count;
        if (s.hornFrom > 0)
        {
            ++horns;
            // Without its horn a cabinet is what the second calculation says.
            set ("horn", -30);
            const Signal h = impulse (fx);
            Stand st { &byKey (kSpecMics, s.mic) }; st.distance = s.distance / 100;
            const double level = theory.level (st);
            for (double f = 100; f < 8000; f *= 1.13) { const double want = db (theory.response (st, f) / level); if (want > -15) bare = std::max (bare, std::abs (at (h, f) - want)); }
        }
    }
    std::printf ("      %d cabinets, %d with a horn\n", count, horns);
    between ("largest error of the tables above -15 dB, dB", all.high, 0, 0.1);
    between ("largest error of the tables below -15 dB, dB", all.low, 0, 0.2);
    between ("the folded horn above -15 dB, dB", fold, 0, 0.7);
    between ("cabinets whose horn is off, against the second calculation, dB", bare, 0, 0.7);
    between ("-3 dB corners and low end of the formula, largest error %", corner3, 0, 2.0);
    between ("-10 dB corners, largest error %", corner10, 0, 2.0);
    between ("resonance in closed boxes, largest error %", fc, 0, 0.3);
    between ("Q in closed boxes, largest error", qtc, 0, 0.011);
    between ("arrival of the nearest other driver, largest error ms", driver, 0, 0.0056);
    between ("arrival round the back, ms", back, 0, 0.0056);
    between ("arrival from the floor, ms", floor, 0, 0.0056);
    between ("arrival from the mouth of the folded horn, ms", mouth, 0, 0.0056);
}

void horn()
{
    std::printf ("\nHorn of a bass cabinet\n");
    const SpecCabinet& s = specOf ("cab.yellow-b410");
    const cab::Cabinet c = cabinetOf (s);
    const auto params = cab::CabinetBlock::controls (c);
    yes ("Horn comes after Blend, -30 to +6 dB", params[6].id == "horn" && params[6].min == -30.0f && params[6].max == 6.0f);
    cab::CabinetBlock fx (c, params);
    fx.prepare (48000, 4096);
    // Below the crossover there is no horn. With 300 Hz as the measure, what the horn adds
    // is the difference to the cabinet without it, and that has to follow the control.
    const auto heard = [&] (double dB, double f) { fx.setParameter (6, (float) dB); const Signal h = impulse (fx); return gain (h, 48000, f) / gain (h, 48000, 300); };
    for (double f : { 5000.0, 9000.0, 14000.0 })
        near ("12 dB more on the control: what the horn adds at " + std::to_string ((int) f) + " Hz, dB", db (std::abs ((heard (0, f) - heard (-30, f)) / (heard (-12, f) - heard (-30, f)))), 12, 0.2);
}

// --- microphones without a cabinet -----------------------------------------------------
class OnlyMicrophone : public cab::CabBlock
{
public:
    static std::vector<mr::ParamSpec> controls() { return { { "distance", "", mr::Unit::none, 1, 300, 10 }, { "angle", "", mr::Unit::degrees, 0, 90, 0 }, { "room", "", mr::Unit::percent, 0, 100, 0 }, { "pressure", "", mr::Unit::none, -1, 1, -1 } }; }
    OnlyMicrophone (int microphone, double height) : CabBlock ({ cab::Source::point (height) }, controls()), microphone_ (microphone) {}
protected:
    void describe (cab::Scene& s) const noexcept override
    {
        s.part[0].microphone = microphone_;
        s.part[0].distance = value (0) / 100; s.part[0].angle = value (1) * kPi / 180; s.part[0].reflections = value (2) / 100; s.part[0].pressure = value (3);
    }
private:
    int microphone_;
};

void microphones()
{
    std::printf ("\nMicrophones on their own, a small source in free air\n");
    double table = 0, close = 0, side = 0; std::string where;
    for (const auto& s : kSpecMicAnswers)
    {
        OnlyMicrophone fx (cab::microphone (s.key), 0.6);
        fx.prepare (48000, 4096);
        const Signal h = impulse (fx);
        for (int i = 0; i < 23; ++i) { const double e = std::abs (at (h, kHz[i]) - s.table[i]); if (e > table) { table = e; where = s.key; } }
        const auto tilt = [&] (double cm, double degrees, double f1, double f2) { fx.setParameter (0, (float) cm); fx.setParameter (1, (float) degrees); const Signal x = impulse (fx, 8192); return at (x, f1) - at (x, f2); };
        close = std::max (close, std::abs (tilt (2, 0, 100, 8000) - tilt (100, 0, 100, 8000) - s.proximity100));
        const SpecMic& m = byKey (kSpecMics, s.key);
        // The loss at the side is counted from 1 kHz here, where a large capsule already loses a little.
        side = std::max (side, std::abs (tilt (100, 45, 8000, 1000) - tilt (100, 0, 8000, 1000) - (s.side45at8k - db (offAxis (m, 1000, kPi / 4)))));
    }
    between (std::to_string (kSpecMicAnswers.size()) + " microphones at 10 cm, largest error (" + where + "), dB", table, 0, 0.5);
    between ("proximity effect at 100 Hz, 2 cm against 1 m, largest error dB", close, 0, 0.3);
    between ("45 degrees to the side at 8 kHz, largest error dB", side, 0, 0.3);
    double curve = 0;
    for (const auto& m : kSpecMics) for (double f = 12; f < 23000; f *= 1.07) curve = std::max (curve, std::abs (cab::curveDb (cab::microphones()[(size_t) cab::microphone (m.key)], f) - curveDb (m, f)));
    between ("published curves of all 30, largest error dB", curve, 0, 1.0e-4);

    // A microphone with a switch for its pattern: the published curve belongs to the cardioid.
    OnlyMicrophone multi (cab::microphone ("c414s"), 0.6);
    multi.prepare (48000, 4096);
    const SpecMic& m = byKey (kSpecMics, "c414s");
    double pattern = 0;
    for (double share : { 1.0, 0.7, 0.5, 0.25, 0.0 })
        for (double degrees : { 0.0, 40.0 })
        {
            multi.setParameter (0, 5); multi.setParameter (1, (float) degrees); multi.setParameter (3, (float) share);
            const Signal x = impulse (multi, 8192);
            SpecMic set = m; set.pressure = share;
            const double angle = degrees * kPi / 180;
            const auto want = [&] (double f) { return curveDb (m, f) + db (proximity (set, f, std::hypot (0.05 + m.depth, 0.05), angle) / proximity (m, f, m.curveAt + m.depth, 0) * offAxis (m, f, angle)); };
            for (double f = 80; f < 10000; f *= 1.3) pattern = std::max (pattern, std::abs (at (x, f) - at (x, 1000) - want (f) + want (1000)));
        }
    between ("pattern switched from omni to figure of eight, largest error dB", pattern, 0, 0.3);

    // The ideal microphone changes nothing.
    OnlyMicrophone flat (cab::microphone ("flat"), 0.6);
    flat.prepare (48000, 4096);
    flat.setParameter (0, 30);
    const Signal h = impulse (flat);
    double rest = std::abs (h[0] - 1.0f); for (size_t i = 1; i < h.size(); ++i) rest = std::max (rest, (double) std::abs (h[i]));
    between ("ideal microphone: input unchanged, dB", db (rest), -400, -120);
    flat.setParameter (2, 100);
    const Signal room = impulse (flat);
    int first = 20; while (std::abs (room[(size_t) first]) < 0.3 * std::abs (*std::max_element (room.begin() + 20, room.begin() + 600, [] (float a, float b) { return std::abs (a) < std::abs (b); }))) ++first;
    near ("ideal microphone with Room: floor after, ms", first / 48.0, 2.73, 1.1 / 48);
}

// --- stored voices -------------------------------------------------------------------------
// Tone correction of a voice: peaking sections and a second-order high cut.
double voiceColour (double hz, int voice) noexcept
{
    const auto& v = kSpecVoices[(size_t) voice];
    double sum = 0;
    for (const auto& t : v.tone) sum += peakDb (hz, t.hz, t.q, t.db);
    if (v.highCut > 0) sum -= 10 * std::log10 (1 + std::pow (hz / v.highCut, 4));
    return sum;
}

class StoredVoice : public cab::CabBlock
{
public:
    StoredVoice (const cab::Cabinet& c, int voice) : CabBlock ({ cab::Source (c, false) }, {}), voice_ (voice) {}
protected:
    void describe (cab::Scene& s) const noexcept override
    {
        const auto& v = kSpecVoices[(size_t) voice_];
        cab::Setup one;
        one.microphone = cab::microphone (v.mic); one.position = v.position / 10; one.distance = v.distance / 100; one.reflections = v.reflections / 100;
        one.colour = voiceColour; one.setting = voice_; one.horn = 0;
        s.part[0] = one;
        if (v.mic2[0] == 0) return;
        cab::Setup two = one;
        two.microphone = cab::microphone (v.mic2); two.position = v.position2 / 10; two.distance = v.distance2 / 100;
        s.part[2] = two; s.second = true; s.blend = v.blend / 100;
    }
private:
    int voice_;
};

void voices()
{
    std::printf ("\nStored voices of the specification: settings, second microphone, tone correction\n");
    Off all; std::string where;
    for (size_t i = 0; i < kSpecVoices.size(); ++i)
    {
        const auto& v = kSpecVoices[i];
        const bool other = std::string (v.cabinet) == kSpecOtherBoxes[0].id;
        StoredVoice fx (cabinetOf (other ? kSpecOtherBoxes[0] : specOf (v.cabinet)), (int) i);
        fx.prepare (48000, 4096);
        const Off o = compare (impulse (fx), v.table);
        if (o.high > all.high) { all.high = o.high; where = v.voice; }
        all.low = std::max (all.low, o.low);
    }
    between (std::to_string (kSpecVoices.size()) + " voices, largest error above -15 dB (" + where + "), dB", all.high, 0, 0.1);
    between ("largest error below -15 dB, dB", all.low, 0, 0.2);
}

// --- transform --------------------------------------------------------------------------------
template <typename T> void transform (int n, double tolerance)
{
    cab::RealFft<T> fft; fft.prepare (n);
    const size_t half = (size_t) n / 2;
    std::vector<T> x ((size_t) n), back ((size_t) n), re (half + 1), im (half + 1), work[4];
    for (auto& w : work) w.resize (half);
    T* a[2] { work[0].data(), work[1].data() }; T* b[2] { work[2].data(), work[3].data() };
    Random r; for (auto& v : x) v = (T) r.in (-1, 1);
    fft.forward (x.data(), re.data(), im.data(), a, b);
    double worst = 0;
    for (size_t k = 0; k <= half; k += std::max<size_t> (1, half / 37))
    {
        Complex sum = 0;
        for (size_t i = 0; i < x.size(); ++i) sum += (double) x[i] * std::polar (1.0, -2 * kPi * (double) (k * i % x.size()) / n);
        worst = std::max (worst, std::abs (sum - Complex (re[k], im[k])) / std::sqrt ((double) n));
    }
    fft.inverse (re.data(), im.data(), back.data(), a, b);
    for (size_t i = 0; i < x.size(); ++i) worst = std::max (worst, (double) std::abs (x[i] - back[i]));
    between ("real transform of " + std::to_string (n) + (sizeof (T) == 4 ? ", float" : ", double") + ", against the sum and back", worst, 0, tolerance);
}
} // namespace

int main()
{
    std::printf ("Fourier transform\n");
    for (int n : { 8, 16, 128, 256, 512 }) transform<float> (n, 1.0e-6);
    for (int n : { 8192, 16384, 32768 }) transform<double> (n, 1.0e-12);
    std::printf ("\n");
    everyCabinet();
    horn();
    microphones();
    voices();
    return finish();
}
