// Flying Faders: a house whose passages fork. Behind the door lies one passage; it parts into two, and each of those into two
// more. At the four ends stand walls that move a little and scatter what hits them, and it all comes back the same way, parting
// again at every fork. Two such houses, left and right, share the door.
//
//                                            +-- passage 3 --| wall
//                         +-- passage 1 -----+
//   left   door == 0 =====+                  +-- passage 4 --| wall          every passage: a delay there, a delay back,
//            #            +-- passage 2 -----+-- passage 5 --| wall          and on the way back what its walls take:
//   right  door == 0 ...                     +-- passage 6 --| wall          bass, mids and treble, by Bass, Mids, Cross, Treble
//
// At a fork the three waves are mirrored about one direction, so that all that comes in goes out again; nothing else mixes them. In front of it stands the memory of the pre-delay, always the same number of words, whose clock is chosen by Clock:
//   in > (+) > memory, 32 or 16 bits > four all-passes a side (Diffusion) > house > out
//         ^                                                          |
//         +------------- a fixed share, with Diffusion High ---------+
#include "IconCells.h"

namespace mr::reverb
{
namespace
{
using namespace icon;

constexpr int kPassages = 7, kLanes = 2 * kPassages, kWalls = 8;
constexpr int kWords = 4032;                                       // 168 ms at 24 kHz; with 32 bits half as many; at 2.4 kHz 1.7 s

// A room, a plate and a hall are houses of another build: the passages in ms, how much of a wave a fork lets straight through,
// how the walls scatter, how fast sound dies against the hall, and where one listens.
struct House { double ms[kPassages]; double spread, straight, wall, wallMs, dies, near, far, level; };
constexpr House kHouses[3]
{
    { { 3.7, 9.1, 11.9, 19.3, 27.1, 23.3, 33.7 },     1.061, 0.58, 0.52, 6.3,  0.42, 1.00, 0.55, 1.00 },
    { { 5.3, 8.3, 10.1, 17.9, 21.7, 26.3, 31.1 },     1.043, 0.66, 0.68, 11.9, 0.80, 0.80, 0.80, 0.92 },
    { { 23.9, 37.3, 47.9, 61.1, 79.7, 71.9, 97.3 },   1.083, 0.69, 0.56, 13.7, 1.00, 0.55, 1.00, 1.02 },
};

class FlyingFaders : public ReverbBlock
{
public:
    enum Param { bass, mids, cross, treble, mixed, predelay, type, diffusion, tankmod, clock, sustain, drykill, trails, level };
    using ReverbBlock::ReverbBlock;

protected:
    void build() override
    {
        slow_.prepare (fs_, 24000.0, 10600.0);
        for (auto& p : there_) p.prepare (0.11 * fs_ + 16.0); for (auto& p : back_) p.prepare (0.115 * fs_ + 64.0);
        for (auto& w : wall_) w.prepare (0.02 * fs_ + 8.0);
        for (auto& e : first_) e.prepare (0.42 * fs_ + 8.0);
        for (int c = 0; c < 2; ++c) { smear_[c].prepare (fs_, c == 0 ? std::array<double, 4> { 4.7, 7.9, 12.1, 3.1 } : std::array<double, 4> { 5.3, 7.1, 13.3, 2.9 }, 1.02); memory_[c].assign ((size_t) kWords + 8, 0.0f); wait_[c].prepare (0.17 * fs_ + 16.0); }
        change_.prepare (fs_); hop_.prepare (fs_, 24.0); moves_.prepare (fs_, 0x1978u); for (auto* g : { &feed_, &pace_ }) g->prepare (fs_, 60.0);
    }
    void clear() noexcept override
    {
        slow_.clear(); for (auto& p : there_) p.clear(); for (auto& p : back_) p.clear(); for (auto& w : wall_) w.clear(); for (auto& e : first_) e.clear();
        for (int c = 0; c < 2; ++c) { smear_[c].clear(); wait_[c].clear(); std::fill (memory_[c].begin(), memory_[c].end(), 0.0f); round_[c] = held_[c] = 0.0f; edge_[c] = 0.0; for (auto& f : before_[c]) f.reset(); after_[c].reset(); rumble_[c].reset(); sent_[c] = 0.0f; }
        for (auto& v : low_) v = 0.0f; for (auto& v : dark_) v = 0.0f; for (auto& v : dull_) v = 0.0f; at_ = 0; beat_ = 0.0; moves_.reset(); peak_ = 0.0f; keep_ = 1.0f; turn_ = 0.0;
    }
    // --- the faders ---
    static bool full (double v) noexcept { return v >= 9.99; }
    double seconds (int p) const noexcept { const double v = value (p); return full (v) || isOn (sustain) ? kNever : 0.22 * std::pow (150.0, 0.1 * v); }
    int kind() const noexcept { return change_.program() % 3; }
    int smears() const noexcept { return (change_.program() / 3) % 3; }
    int fidelity() const noexcept { return change_.program() / 9; }
    double rate() const noexcept { return fidelity() == 1 ? slow_.rate() : fs_; }
    void settings (bool now) noexcept override
    {
        // The three buttons that empty the memory are one programme.
        change_.ask (choice (type) + 3 * choice (diffusion) + 9 * choice (clock), now);
        const double gain = dsp::dbToGain (value (level)); if (isOn (drykill)) levels (0.0, std::min (1.0, 0.02 * value (mixed)) * gain); else ReverbBlock::mix (value (mixed), gain);
        aim (now);
        const double most = std::max (seconds (bass), seconds (mids)); ReverbBlock::trails (isOn (trails), most >= kNever ? kNever : 1.1 * most * kHouses[choice (type)].dies + (choice (clock) == 2 ? 6.0 : 0.8));
    }
    void aim (bool now) noexcept
    {
        const House& h = kHouses[kind()]; const double fs = rate(), b = seconds (bass) * (seconds (bass) >= kNever ? 1.0 : h.dies), m = seconds (mids) * (seconds (mids) >= kNever ? 1.0 : h.dies);
        // Below Cross the bass fader, above it the mids. At 0 Hz nothing is left for the bass.
        const double hz = value (cross); splitTo_ = hz < 0.5 ? 0.0f : (float) (1.0 - std::exp (-2.0 * kPi * hz / fs));
        // Treble: at the top the walls take nothing up there; further down they take more, and from lower down.
        const double t = isOn (sustain) ? 1.0 : 0.1 * value (treble), corner = 320.0 * std::pow (9000.0 / 320.0, t); duskTo_ = (float) (1.0 - std::exp (-2.0 * kPi * std::min (corner, 0.42 * fs) / fs));
        const double air = t >= 0.999 ? kNever : 0.05 * std::pow (160.0, t);
        double all = 0.0;
        for (int i = 0; i < kLanes; ++i)
        {
            const int p = i % kPassages; const double ms = h.ms[p] * (i >= kPassages ? h.spread : 1.0); length_[i] = prime (0.001 * ms * fs);
            double samples = 2.0 * length_[i];
            if (p >= 3) { const int w = p - 3 + (i >= kPassages ? 4 : 0); wallLength_[w] = prime (0.001 * h.wallMs * (0.62 + 0.13 * w) * fs / 1.1); samples += wallLength_[w]; }
            midTo_[i] = (float) toGain (samples / fs, m); bassTo_[i] = (float) toGain (samples / fs, b); airTo_[i] = (float) toGain (samples / fs, air); all += samples;
        }
        // The mirror of a fork: `straight` belongs to the passage one comes from, the two others share the rest.
        up_ = (float) std::sqrt (h.straight); side_ = (float) std::sqrt (0.5 * (1.0 - h.straight));
        scatter_ = (float) (sparse() ? 0.0 : h.wall); near_ = (float) h.near; far_ = (float) h.far;
        for (auto& f : rumble_) f.set (fs, 24.0);
        smearing_ = smears() == 0 ? 0.0f : smears() == 1 ? 0.55f : 0.70f; smear_[0].scale (smears() == 2 ? 1.0 : 0.62); smear_[1].scale (smears() == 2 ? 1.0 : 0.62);
        // What the memory makes of the fader. HiFi: words of 32 bits, so half of them. LoFi: all of them, and the clock is turned.
        const double place = 0.1 * value (predelay); feed_.set (isOn (sustain) ? 0.0 : 1.0);
        if (fidelity() == 2) pace_.set (std::log (48000.0 * std::pow (0.05, place) / fs_)); else hop_.set (1 + (int) std::lround (place * (fidelity() == 1 ? kWords / 24000.0 : 0.5 * kWords / 48000.0) * fs), now);
        const double turn = m >= kNever || b >= kNever ? 60.0 : std::max (m, b); trim (0.92 * h.level * evened (0.5 * all / kLanes * 3.4 / fs, turn));
        if (now) { split_ = splitTo_; dusk_ = duskTo_; for (int i = 0; i < kLanes; ++i) { mid_[i] = midTo_[i]; bass_[i] = bassTo_[i]; air_[i] = airTo_[i]; } feed_.snap(); pace_.snap(); paceNow_ = pace_.end(); lay(); sway (true); }
        for (int k = 0; k < kBands; ++k) show (k, decay (kBandHz[k]));
    }
    bool sparse() const noexcept { return kind() == 2 && smears() == 0; }
    // Decay of the longest passage, from the filter that is running in it.
    double decay (double hz) const noexcept
    {
        const auto pole = [&] (double k) { const double w = 2.0 * kPi * hz / rate(), a = 1.0 - (1.0 - k) * std::cos (w), c = (1.0 - k) * std::sin (w), n = k / (a * a + c * c); return std::pair { n * a, -n * c }; };
        const auto [lr, li] = pole (splitTo_); const auto [dr, di] = pole (duskTo_); const double br = midTo_[6] + (bassTo_[6] - midTo_[6]) * lr, bi = (bassTo_[6] - midTo_[6]) * li, tr = airTo_[6] + (1.0 - airTo_[6]) * dr, ti = (1.0 - airTo_[6]) * di;
        const double db = 20.0 * std::log10 (std::hypot (br, bi) * std::hypot (tr, ti)); return db > -1.0e-5 ? kNever : -60.0 * (2.0 * length_[6] + wallLength_[3]) / rate() / db;
    }
    // Twelve quiet taps a side around the first sound: only the hall without smearing has them.
    void lay() noexcept
    {
        dsp::Noise n (0xC10DDu); for (int c = 0; c < 2; ++c) for (int k = 0; k < kCloud; ++k) { const double u = (k + 0.5 + 0.38 * n.next()) / kCloud; cloud_[c][k] = 8 + (int) ((0.018 + 0.36 * u) * rate()); tall_[c][k] = (float) ((k % 3 == 1 ? -1.0 : 1.0) * 0.34 * std::sin (kPi * std::pow (u, 0.6))); }
    }
    // Low: every wall wanders by itself. Med: slow and wide. High: fast and narrow.
    void sway (bool now) noexcept
    {
        const int m = choice (tankmod); const double hz = m == 1 ? 0.62 : 6.1, ms = m == 1 ? 1.25 : 0.17, fs = rate(); turn_ += hz * kGrid / fs_; turn_ -= std::floor (turn_);
        for (int w = 0; w < kWalls; ++w)
        {
            const double v = m == 0 ? 0.16 * moves_.at (w) : ms * std::sin (2.0 * kPi * (turn_ + 0.381966 * w)); const double goal = length_[lane (w)] + 0.0012 * fs + 6.0 + 0.001 * v * fs;
            if (now) { place_[w] = goal; pull_[w] = 0.0; } else pull_[w] = std::clamp (0.25 * (goal - place_[w]), -0.2 * kGrid, 0.2 * kGrid) / kGrid * (fidelity() == 1 ? fs_ / fs : 1.0);
        }
    }
    static constexpr int lane (int wall) noexcept { return wall < 4 ? 3 + wall : kPassages + wall - 1; }
    void tick() noexcept override
    {
        if (change_.tick()) { emptied(); clear(); aim (true); }
        feed_.tick(); pace_.tick(); moves_.tick(); constexpr float k = 0.03f; split_ += k * (splitTo_ - split_); dusk_ += k * (duskTo_ - dusk_);
        for (int i = 0; i < kLanes; ++i) { mid_[i] += k * (midTo_[i] - mid_[i]); bass_[i] += k * (bassTo_[i] - bass_[i]); air_[i] += k * (airTo_[i] - air_[i]); }
        sway (false);
        // Without an end every note would be added to the last for ever: above -3 dBFS inside, what goes round gives way to what comes.
        const float want = peak_ > 0.7f ? 0.7f / peak_ : 1.0f; keep_ += 0.02f * (want - keep_); peak_ *= 0.9995f;
        if (fidelity() == 2) { const double c = std::exp ((double) pace_.end()) * fs_; for (int s = 0; s < 2; ++s) { before_[s][0].set (fs_, 0.44 * c, 0.5412); before_[s][1].set (fs_, 0.44 * c, 1.3066); after_[s].set (fs_, 0.62 * c, 0.7071); } }
    }
    static float sixteen (float x) noexcept { constexpr float k = 32768.0f; return std::nearbyint (x * k) / k; }

    // One tick of the house: what comes through the door, and what is heard.
    void house (const float (&in)[2], float (&heard)[2]) noexcept
    {
        float down[2][kPassages], up[2][kPassages];
        for (int s = 0; s < 2; ++s) for (int p = 0; p < kPassages; ++p) down[s][p] = there_[s * kPassages + p].at (length_[s * kPassages + p]);
        float back[kLanes];
        for (int i = 0; i < kLanes; ++i) { const int p = i % kPassages, s = i / kPassages; if (p < 3) back[i] = back_[i].at (length_[i]); else { const int w = p - 3 + 4 * s; back[i] = back_[i].read (place_[w]); place_[w] += pull_[w]; } }
        for (int i = 0; i < kLanes; ++i)
        {
            low_[i] = settled (low_[i] + split_ * (back[i] - low_[i])); const float v = mid_[i] * back[i] + (bass_[i] - mid_[i]) * low_[i];
            dark_[i] = settled (dark_[i] + dusk_ * (v - dark_[i])); up[i / kPassages][i % kPassages] = keep_ * (air_[i] * v + (1.0f - air_[i]) * dark_[i]);
        }
        // The door: both houses hand each other a share. 50 degrees, so neither side keeps its own.
        constexpr float c = 0.6428f, d = 0.7660f; const float l = up[0][0], r = up[1][0];
        there_[0].write (c * l + d * r + in[0]); there_[kPassages].write (c * r - d * l + in[1]);
        float node[2][3];
        for (int s = 0; s < 2; ++s)
        {
            const int base = s * kPassages;
            for (int f = 0; f < 3; ++f)
            {
                const int a = 1 + 2 * f, b = a + 1; const float sum = 2.0f * (up_ * down[s][f] + side_ * (up[s][a] + up[s][b])); node[s][f] = sum;
                back_[base + f].write (up_ * sum - down[s][f]); there_[base + a].write (side_ * sum - up[s][a]); there_[base + b].write (side_ * sum - up[s][b]);
            }
            for (int p = 3; p < kPassages; ++p)
            {
                const int w = p - 3 + 4 * s; const float x = down[s][p], e = wall_[w].at (wallLength_[w]), v = x - scatter_ * e; wall_[w].write (v); const float y = e + scatter_ * v; back_[base + p].write (p % 2 ? y : -y);
            }
        }
        for (int s = 0; s < 2; ++s)
        {
            const int o = 1 - s; heard[s] = near_ * (0.62f * node[s][0] + 0.12f * node[o][0]) + far_ * (0.50f * (node[s][1] - node[s][2]) + 0.42f * (down[s][3] - down[s][6]) + 0.30f * (down[o][4] + down[o][5]));
            peak_ = std::max (peak_, std::abs (node[s][0]));
        }
    }
    // One tick of all of it at the rate of the house. `words`: with the memory in front at the same rate.
    void step (float a, float b, float& x, float& y, float send) noexcept
    {
        const bool coarse = fidelity() != 0, again = smears() == 2; const float in[2] { send * a, send * b }; float late[2], out[2];
        hop_.tick();
        for (int c = 0; c < 2; ++c)
        {
            float v = in[c] + (again ? 0.54f * round_[1 - c] : 0.0f); if (coarse) v = sixteen (v);
            if (fidelity() == 2) late[c] = turning (c, v); else { late[c] = hop_.read (wait_[c]); wait_[c].write (v); }
        }
        if (fidelity() == 2) advance();
        for (int c = 0; c < 2; ++c) { late[c] = (float) rumble_[c].high (late[c]); if (smearing_ > 0.0f) late[c] = smear_[c].process (late[c], smearing_); round_[c] = late[c]; }
        if (sparse())
        {
            for (int c = 0; c < 2; ++c) first_[c].write (late[c]);
            for (int c = 0; c < 2; ++c) { float s = 0.0f; for (int k = 0; k < kCloud; ++k) s += tall_[c][k] * first_[k % 2 ? c : 1 - c].at (cloud_[c][k]); dull_[c] = settled (dull_[c] + 0.32f * (s - dull_[c])); sent_[c] = dull_[c]; }
            const float to[2] { 0.62f * late[0] + 0.5f * sent_[0], 0.62f * late[1] + 0.5f * sent_[1] }; house (to, out); out[0] += sent_[0]; out[1] += sent_[1];
        }
        else house (late, out);
        x = out[0]; y = out[1];
    }
    // LoFi. Words are written and read by a clock that the fader turns; between two of its ticks the last word stands still, and
    // the host hears the mean of what stood there.
    float turning (int c, float x) noexcept
    {
        double v = x; for (auto& f : before_[c]) v = f.process (v).low; const double from = edge_[c]; edge_[c] = v;
        const double go = std::exp ((double) paceNow_); double next = (1.0 - beat_) / go, at = 0.0, sum = 0.0; int place = at_;
        while (next <= 1.0) { sum += held_[c] * (next - at); at = next; const float word = sixteen ((float) (from + next * (v - from))); auto& m = memory_[c]; const size_t slot = (size_t) (place % kWords); held_[c] = m[slot]; m[slot] = word; ++place; next += 1.0 / go; }
        sum += held_[c] * (1.0 - at); return (float) after_[c].process (sum).low;
    }
    void advance() noexcept { const double go = std::exp ((double) paceNow_); beat_ += go; const int n = (int) beat_; beat_ -= n; at_ = (at_ + n) % kWords; paceNow_ = pace_.next(); }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        if (fidelity() == 1) slow_.process (l, r, outL, outR, n, [this] (float a, float b, float& x, float& y) { step (a, b, x, y, feed_.end()); });
        else for (int i = 0; i < n; ++i) step (l[i], r[i], outL[i], outR[i], feed_.next());
        change_.process (outL, outR, n);
    }

private:
    static constexpr int kCloud = 12;
    SlowClock slow_; Change change_; Hop hop_; Drift<kWalls> moves_; Glide feed_, pace_;
    Line there_[kLanes], back_[kLanes], wall_[kWalls], first_[2], wait_[2]; Chain<4> smear_[2];
    std::vector<float> memory_[2] { std::vector<float> (kWords + 8, 0.0f), std::vector<float> (kWords + 8, 0.0f) };
    dsp::Svf before_[2][2], after_[2]; dsp::OnePole rumble_[2];
    int length_[kLanes] {}, wallLength_[kWalls] {}, cloud_[2][kCloud] {}, at_ = 0; float tall_[2][kCloud] {};
    float low_[kLanes] {}, dark_[kLanes] {}, mid_[kLanes] {}, bass_[kLanes] {}, air_[kLanes] {}, midTo_[kLanes] {}, bassTo_[kLanes] {}, airTo_[kLanes] {};
    float split_ = 0.1f, dusk_ = 0.5f, splitTo_ = 0.1f, duskTo_ = 0.5f, up_ = 0.8f, side_ = 0.4f, scatter_ = 0.5f, near_ = 1.0f, far_ = 1.0f, smearing_ = 0.5f, peak_ = 0.0f, keep_ = 1.0f, paceNow_ = 0.0f;
    float round_[2] {}, held_[2] {}, dull_[2] {}, sent_[2] {}; double edge_[2] {}, place_[kWalls] {}, pull_[kWalls] {}, beat_ = 0.0, turn_ = 0.0;
};
} // namespace

void addFlyingFaders (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.flying-faders"; i.name = "Flying Faders";
    i.reference = "Chase Bliss Automatone CXM 1978";
    i.note = "Made together with Meris. All six faders and the four buttons of the manual. Bass and Mids set how long the tail lasts below and above Cross, which runs from 0 to 1700 Hz with 362 Hz in the middle; Treble is what the walls take. "
             "Clock is the fidelity and the length of the pre-delay: HiFi 48 kHz and 42 ms, Standard 24 kHz, 16 bits and 168 ms, LoFi 16 bits and a clock from 48 down to 2.4 kHz that the Pre-Dly fader turns, up to 1.7 s. All three are the same memory of some 4000 words, which is our reading: so LoFi begins at 84 ms. "
             "Diffusion High sends a fixed share of the smeared sound round the pre-delay, Low with Hall lays a cloud of quiet taps around the attack, and Type, Diffusion and Clock empty the memory, all as printed. "
             "How its tank is built is not published. This one is our own: passages that fork twice, with moving walls at the ends, one build each for Room, Plate and Hall. Its lengths, the seconds behind Bass and Mids (0.2 to 33 s in the hall, without end at the top) and the speeds of Tank Mod are ours. "
             "Sustain is the lock of the foot switch box, Dry Kill the hidden setting. Trails and Level are additions.";
    i.params = {
        icon::knob ("bass", "Bass", 5.0f), icon::knob ("mids", "Mids", 4.6f), linear ("cross", "Cross", Unit::hertz, 0.0f, 1700.0f, 362.0f), icon::knob ("treble", "Treble", 6.6f), icon::percent ("mix", "Mix", 27.0f), icon::knob ("predelay", "Pre-Dly", 1.6f),
        choices ("type", "Type", { "Room", "Plate", "Hall" }, 2), choices ("diffusion", "Diffusion", { "Low", "Med", "High" }, 1), choices ("tankmod", "Tank Mod", { "Low", "Med", "High" }, 0), choices ("clock", "Clock", { "HiFi", "Standard", "LoFi" }, 1),
        icon::toggle ("sustain", "Sustain", false), icon::toggle ("drykill", "Dry Kill", false), icon::tailSwitch(), icon::outLevel(),
    };
    i.params[2].skew = 0.448f;                                     // 362 Hz in the middle
    addBlock<FlyingFaders> (r, i);
}
} // namespace mr::reverb
