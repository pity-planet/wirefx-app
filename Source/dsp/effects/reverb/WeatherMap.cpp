// Weather Map: twelve reverb machines behind one panel, after the Strymon BigSky. The panel is the pedal's: Decay,
// Pre-Delay, Mix, Tone and Mod for all of them, then what only one machine or a few have. Every machine is an engine of its own:
//
//   SkyRooms.h    Room (mirror images, 8 lines in one sum), Plate (dispersion on eight ways across the sheet), Spring (stretched
//                 all-passes behind a driver)
//   SkyHall.h     Hall (150 bands that each go twelve ways of their own, joined by a Fourier matrix)
//   SkyClouds.h   Swell (a hand, four lines with nested all-passes), Bloom (16 all-passes with a way back, 4 x 4 lines),
//                 Cloud (long diffusers before and inside late-seventies delays), Chorale (six singers, combs), Shimmer (two voices in 2 x 3 lines)
//   SkyOthers.h   Magneto (heads), Nonlinear (60 shaped places), Reflections (250 mirror images per ear)
//
//   in > pre-delay > machine > boost > cab filter > out       beside it the dry sound, which Swell raises and Reflections moves
#include "SkyClouds.h"
#include "SkyHall.h"
#include "SkyOthers.h"
#include "SkyRooms.h"

namespace mr::reverb
{
namespace
{
using namespace sky;

enum Name { room, hall, plate, spring, swell, bloom, cloud, chorale, shimmer, magneto, nonlinear, reflections, machines };

// The shortest and the longest time of each machine, in seconds, as the manual of the pedal has them (page 4). Between the two
// ends the dial goes by equal ratios.
constexpr double kTimes[machines][2] { { 0.2, 20.0 }, { 0.5, 20.0 }, { 0.5, 20.0 }, { 0.8, 10.0 }, { 0.5, 20.0 }, { 0.5, 20.0 }, { 1.0, 50.0 }, { 0.5, 20.0 }, { 0.5, 20.0 }, { 0.2, 1.5 }, { 0.05, 2.0 }, { 0.133, 0.4 } };

// The switch at the back for a pedalboard without an amplifier: a closed 4 x 12 in a few strokes.
class CabFilter
{
public:
    void prepare (double fs) noexcept { for (size_t c = 0; c < 2; ++c) { f_[c][0].highpass (fs, 78.0, 0.9); f_[c][1].peak (fs, 2500.0, 1.1, 4.0); f_[c][2].lowpass (fs, 4700.0, 0.62); f_[c][3].lowpass (fs, 5100.0, 1.05); } on_.prepare (fs, 12.0); clear(); }
    void clear() noexcept { for (auto& s : f_) for (auto& b : s) b.reset(); }
    void set (bool on, bool now) noexcept { on_.set (on ? 1.0 : 0.0); if (now) on_.snap(); }
    void tick() noexcept { on_.tick(); }
    void process (float* l, float* r, int n) noexcept
    {
        if (on_.resting() && on_.end() == 0.0f) return;
        for (int i = 0; i < n; ++i) { const float w = on_.next(); float* const x[2] { l + i, r + i }; for (size_t c = 0; c < 2; ++c) { double y = *x[c]; for (auto& b : f_[c]) y = b.process (y); *x[c] += w * ((float) y - *x[c]); } }
    }
private:
    std::array<std::array<dsp::Biquad, 4>, 2> f_; Glide on_;
};

class WeatherMap : public ReverbBlock
{
public:
    enum Param { machine, decay, predelay, mix, tone, mod, lowend, size, mid, diffusion, dwell, coils, rise, swelling, length, around, vowel, resonance, shift1, shift2, amount, source, heads, spacing, shape, latedecay, latelevel, modspeed, locationx, locationy, walls, boost, holdkind, hold, cabfilter, persist };
    using ReverbBlock::ReverbBlock;
    int   numReadouts() const noexcept override             { return kBands + 1; }
    const char* readoutName (int i) const noexcept override { return i == kBands ? "Decay, s" : ReverbBlock::readoutName (i); }
    float readout (int i) const noexcept override           { return i == kBands ? time_.load (std::memory_order_relaxed) : ReverbBlock::readout (i); }

protected:
    void build() override
    {
        for (auto* m : all_) m->prepare (fs_); delay_.prepare (fs_, 1500.0); change_.prepare (fs_); beside_filter_.prepare (fs_); wet_filter_.prepare (fs_); for (auto* g : { &dry_, &in_ }) g->prepare (fs_, 12.0); besides_ = true; ease_ = (float) (1.0 - std::exp (-1.0 / (0.004 * fs_)));
    }
    void clear() noexcept override { for (auto* m : all_) m->clear(); delay_.clear(); beside_filter_.clear(); wet_filter_.clear(); fresh_ = true; }
    static double steps (int choice) noexcept { return choice <= 11 ? choice - 12.0 : choice == 12 ? -0.10 : choice == 13 ? 0.10 : choice <= 25 ? choice - 13.0 : choice == 26 ? 19.0 : 24.0; }
    Dials dials (int m) const noexcept
    {
        Dials d; d.travel = 0.1 * value (decay); d.seconds = kTimes[m][0] * std::pow (kTimes[m][1] / kTimes[m][0], d.travel); d.pre = std::sqrt (value (predelay) / 1500.0); d.tone = 0.2 * value (tone) - 1.0; d.mod = 0.1 * value (mod); d.low = 0.2 * value (lowend) - 1.0; d.mid = 0.2 * value (mid) - 1.0; d.soft = 0.1 * value (diffusion);
        d.size = choice (size); d.dwell = choice (dwell); d.coils = choice (coils) + 1; d.rise = value (rise); d.dries = choice (swelling); d.length = 0.1 * value (length); d.around = 0.1 * value (around); d.vowel = choice (vowel); d.sharp = choice (resonance);
        d.up[0] = steps (choice (shift1)); const int two = choice (shift2); d.second = two > 0; d.up[1] = two > 0 ? steps (two - 1) : 0.0; d.amount = 0.1 * value (amount); d.source = choice (source); d.heads = choice (heads); d.spread = choice (spacing); d.shape = choice (shape); d.lateSeconds = value (latedecay); d.late = 0.1 * value (latelevel); d.pace = 0.1 * value (modspeed);
        d.x = 0.02 * value (locationx); d.y = 0.02 * value (locationy); d.walls = choice (walls); d.hold = isOn (hold); return d;
    }
    // What is built differently counts as another machine: the size of a place, the stages of the driver, the side the hand works on.
    int wanted() const noexcept { const int m = choice (machine); return m + machines * (m <= plate ? choice (size) : m == spring ? choice (dwell) : m == swell ? choice (swelling) : 0); }
    int playing() const noexcept { return change_.program() % machines; }
    void settings (bool now) noexcept override { change_.ask (wanted(), now); aim (now); }
    void aim (bool now) noexcept
    {
        const int m = playing(), built = change_.program() / machines; Dials d = dials (m); auto& it = *all_[(size_t) m]; // What is built is what was built: what is asked for comes with the change.
        (m <= plate ? d.size : m == spring ? d.dwell : d.dries) = built; it.aim (d, now);
        const double share = 0.01 * value (mix), up = dsp::dbToGain (value (boost)); levels (0.0, std::min (1.0, 2.0 * share) * up); dry_.set (std::min (1.0, 2.0 * (1.0 - share)) * up); in_.set (d.hold && choice (holdkind) == 1 ? 0.0 : 1.0); if (now) { dry_.snap(); in_.snap(); }
        const bool feeds = m == magneto || m == nonlinear; delay_.set (feeds ? 0.0 : value (predelay), now);
        // The cloth in front of the speaker is one filter; the dry and the wet sound meet behind it.
        beside_filter_.set (isOn (cabfilter), now); wet_filter_.set (isOn (cabfilter), now);
        // Set side by side with a plucked phrase at the default dials, so that the machine switch does not jump in level.
        static constexpr double even[machines] { -4.2, -9.2, -5.4, -9.0, 5.0, -1.4, 1.7, -13.7, -0.6, -1.6, -1.9, -0.2 };
        if (! d.hold || now) trim (dsp::dbToGain (even[m]) * it.gain());
        time_.store ((float) (d.hold && ! feeds && m != reflections ? 9999.0 : d.seconds), std::memory_order_relaxed);
        for (int b = 0; b < kBands; ++b) show (b, it.shown (kBandHz[b]));
        trails (isOn (persist), d.hold && m != reflections ? kNever : std::max (0.3, it.lasts() + (feeds ? 0.0 : 0.001 * value (predelay))));
    }
    void tick() noexcept override
    {
        if (change_.tick()) { all_[(size_t) playing()]->clear(); delay_.clear(); wet_filter_.clear(); aim (true); }
        all_[(size_t) playing()]->tick(); dry_.tick(); in_.tick(); beside_filter_.tick(); wet_filter_.tick();
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        auto& it = *all_[(size_t) playing()]; float x[2][kGrid]; for (int i = 0; i < n; ++i) { const float g = change_.enter(); x[0][i] = g * l[i]; x[1][i] = g * r[i]; }
        delay_.process (x[0], x[1], n); for (int i = 0; i < n; ++i) { const float g = in_.next(); x[0][i] *= g; x[1][i] *= g; }
        it.run (x[0], x[1], outL, outR, n); wet_filter_.process (outL, outR, n); change_.process (outL, outR, n);
        for (int i = 0; i < n; ++i) { const float g = dry_.next(); beside_[0][i] = g * l[i]; beside_[1][i] = g * r[i]; }
        // The hand of Swell and the place of Reflections reach the dry sound within a few milliseconds, also when the machine changes.
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i)
        {
            const float to = it.dries ? it.dry[c][i] : 1.0f, d = to - side_[c]; side_[c] = fresh_ || std::abs (d) < 1.0e-6f ? to : side_[c] + ease_ * d; beside_[c][i] *= side_[c];
        }
        fresh_ = false;
        beside_filter_.process (beside_[0], beside_[1], n);
    }

private:
    Room room_; Hall hall_; Plate plate_; Spring spring_; sky::Swell swell_; Bloom bloom_; Cloud cloud_; Chorale chorale_; Shimmer shimmer_; Magneto magneto_; Nonlinear nonlinear_; Reflections reflections_;
    std::array<Machine*, machines> all_ { &room_, &hall_, &plate_, &spring_, &swell_, &bloom_, &cloud_, &chorale_, &shimmer_, &magneto_, &nonlinear_, &reflections_ };
    PreDelay delay_; icon::Change change_; CabFilter beside_filter_, wet_filter_; Glide dry_, in_; float side_[2] { 1.0f, 1.0f }, ease_ = 0.005f; bool fresh_ = true; std::atomic<float> time_ { 0.0f };
};

ParamSpec dial (const char* id, const char* name, float def) { return linear (id, name, Unit::none, 0.0f, 10.0f, def); }
} // namespace

void addWeatherMap (Registry& r)
{
    const std::vector<std::string> shifts { "Octave down", "Major 7th down", "Minor 7th down", "Major 6th down", "Minor 6th down", "5th down", "Tritone down", "4th down", "Major 3rd down", "Minor 3rd down", "Major 2nd down", "Minor 2nd down", "-10 cents", "+10 cents",
        "Minor 2nd", "Major 2nd", "Minor 3rd", "Major 3rd", "4th", "Tritone", "5th", "Minor 6th", "Major 6th", "Minor 7th", "Major 7th", "Octave", "Octave + 5th", "2 Octaves" };
    auto second = shifts; second.insert (second.begin(), "Off");
    EffectInfo i;
    i.id = "reverb.weather-map"; i.name = "Weather Map"; i.reference = "Strymon BigSky";
    i.note = "All twelve machines in one block, each with an engine of its own; a control with a machine's name behind it belongs to that machine, Size to Room (Studio, Club), Hall (Concert, Arena) and Plate (Small, Large), Diffusion to Room, Cloud, Magneto and Nonlinear. Names, order, choices, rise times, pre-delay and boost ranges, the 250 reflections, the oscillators of Bloom and the places of the modulation are published. "
             "So are the times of Decay (manual, page 4), and the dial goes from end to end of what its machine has: Room 0.2 to 20 s, Hall, Plate, Swell, Bloom, Chorale and Shimmer 0.5 to 20 s, Spring 0.8 to 10 s, Cloud 1 to 50 s, Magneto 0.2 to 1.5 s (the last head), Nonlinear 0.05 to 2 s (the burst), Reflections 133 to 400 ms (a floor of 100 to 1000 sq ft). The time stands beside the dial. The manual prints 1.50 ms for Magneto, which we read as 1.5 s, and a plus before 20 and 50 s, which may mean that the last step goes further. "
             "How the dial runs between its ends, the times of taps and lines and all sound are our own. Pre-Delay is feedback on Magneto and Nonlinear. Reflections has no tail that Hold could keep.";
    i.params = {
        choices ("machine", "Type", { "Room", "Hall", "Plate", "Spring", "Swell", "Bloom", "Cloud", "Chorale", "Shimmer", "Magneto", "Nonlinear", "Reflections" }, cloud),
        dial ("decay", "Decay", 4.1f), { "predelay", "Pre-Delay", Unit::milliseconds, 0.0f, 1500.0f, 20.0f, 0.4f, {}, true }, linear ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 28.0f), dial ("tone", "Tone", 5.0f), dial ("mod", "Mod", 4.0f), dial ("lowend", "Low End", 5.0f),
        choices ("size", "Size", { "Small", "Large" }, 0), dial ("mid", "Mid (Hall)", 5.0f), dial ("diffusion", "Diffusion", 7.0f),
        choices ("dwell", "Dwell (Spring)", { "Clean", "Combo", "Tube", "Overdrive" }, 1), choices ("springs", "Springs (Spring)", { "1", "2", "3" }, 1),
        logParam ("rise", "Rise Time (Swell)", Unit::seconds, 0.08f, 4.0f, 0.8f), choices ("swellmode", "Mode (Swell)", { "Swell wet", "Swell dry" }, 0), dial ("length", "Length (Bloom)", 5.0f), dial ("feedback", "Feedback (Bloom)", 4.0f),
        choices ("vowel", "Vowel (Chorale)", { "Aahh-Ooo", "Aahh", "Aahh-Ohh", "Ohh", "Ooo-Ohh", "Ooo", "Random" }, 0), choices ("resonance", "Resonance (Chorale)", { "Mild", "Medium", "High" }, 1),
        choices ("shift1", "Shift 1 (Shimmer)", shifts, 25), choices ("shift2", "Shift 2 (Shimmer)", second, 0), dial ("amount", "Amount (Shimmer)", 5.0f), choices ("shimmermode", "Mode (Shimmer)", { "Input", "Regen", "Input + Regen" }, 2),
        choices ("heads", "Heads (Magneto)", { "3", "4", "6" }, 1), choices ("spacing", "Spacing (Magneto)", { "Even", "Uneven" }, 0),
        choices ("shape", "Shape (Nonlinear)", { "Swoosh", "Reverse", "Ramp", "Gate", "Gauss", "Bounce" }, 1), logParam ("latedecay", "Late Decay (Nonlinear)", Unit::seconds, 0.2f, 20.0f, 1.5f), dial ("latelevel", "Late Level (Nonlinear)", 0.0f), dial ("modspeed", "Mod Speed (Nonlinear)", 4.0f),
        linear ("locationx", "Location X (Reflections)", Unit::none, -50.0f, 50.0f, 0.0f), linear ("locationy", "Location Y (Reflections)", Unit::none, -50.0f, 50.0f, 10.0f), choices ("roomshape", "Shape (Reflections)", { "Square", "Rectangle", "Oblong" }, 1),
        linear ("boost", "Boost", Unit::decibel, -3.0f, 3.0f, 0.0f), choices ("holdmode", "Hold Mode", { "Infinite", "Freeze" }, 0), choices ("hold", "Hold", { "Off", "On" }, 0), choices ("cabfilter", "Cab Filter", { "Off", "On" }, 0), choices ("trails", "Persist", { "Off", "On" }, 1),
    };
    addBlock<WeatherMap> (r, i);
}
} // namespace mr::reverb
