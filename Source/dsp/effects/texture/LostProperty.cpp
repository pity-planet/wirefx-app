// Two channels, six drawers each, two voices to a drawer and a dial that leans from one to the other.
// The channels stand in a row, side by side, or one on either side of the room; each can hold what
// it is playing. At the very end the two are pressed together.
#include "LostVoices.h"

namespace mr::texture
{
namespace
{
class LostProperty : public EchoBlock
{
public:
    enum Param { drawer1, modify1, time1, drawer2, modify2, time2, mix1, mix2, blend, route, freeze1, freeze2, level, note1, note2 };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return delay::kLongestTail; }

private:
    // The last second and a bit, run round and round over a long soft seam.
    struct Hold
    {
        std::array<dsp::DelayLine, 2> line;
        std::array<double, 2> last {};
        Glide amount;
        int stored = 0, at = 0, length = 1, seam = 1;
        double resume = 1.0;
        bool running = false;
        void prepare (double fs) { length = (int) (0.95 * fs); seam = (int) (0.4 * fs); for (auto& l : line) l.prepare (length + seam + 8); amount.prepare (fs, 25.0); }
        void clear() noexcept { for (auto& l : line) l.reset(); last = {}; amount.snap (0.0); stored = at = 0; resume = 1.0; running = false; }
        void process (double& l, double& r, bool want) noexcept
        {
            if (want && ! running && amount.value() <= 0.0 && stored > length + seam) { running = true; at = 0; }
            if (! want) running = false;
            amount.set (running ? 1.0 : 0.0);
            const double g = amount.next();
            if (! running && g <= 0.0)
            {
                resume = std::min (1.0, resume + 1.0 / (0.02 * length));
                last = { l * resume + last[0] * (1.0 - resume), r * resume + last[1] * (1.0 - resume) };
                line[0].push (last[0]); line[1].push (last[1]); stored = std::min (stored + 1, 1 << 28);
                return;
            }
            const int d = length - 1 - at, left = length - at;
            double a = line[0].tap (d), b = line[1].tap (d);
            if (left <= seam)
            {
                const double t = 0.5 * kPi * (1.0 - (double) left / seam), in = std::sin (t), out = std::cos (t);
                a = out * a + in * line[0].tap (d + length); b = out * b + in * line[1].tap (d + length);
            }
            if (++at >= length) at = 0;
            l += g * a; r += g * b; resume = 0.0; stored = 0;
        }
    };
    struct Channel
    {
        std::array<std::unique_ptr<lost::Voice>, lost::kVoices> voice;
        std::array<Glide, lost::kVoices> gain;
        Glide dry, wet;
        Hold hold;
        bool frozen = false;

        void process (double& l, double& r) noexcept
        {
            double a = 0.0, b = 0.0;
            for (size_t i = 0; i < lost::kVoices; ++i)
            {
                auto& g = gain[i];
                if (g.value() <= 0.0) { if (g.target() <= 0.0) continue; voice[i]->clear(); } // it starts from nothing
                const double v = g.next(); double x = l, y = r;
                voice[i]->process (x, y); a += v * x; b += v * y;
            }
            hold.process (a, b, frozen);
            const double d = dry.next(), w = wet.next();
            l = d * l + w * a; r = d * r + w * b;
        }
    };

    void setup() override
    {
        const double fs = sampleRate(); uint32_t seed = 0x6A09E667u;
        for (auto& c : ch_)
        {
            c.voice = lost::makeVoices (seed); seed ^= 0xBB67AE85u;
            for (auto& v : c.voice) v->prepare (fs);
            for (auto& g : c.gain) g.prepare (fs, 14.0);
            c.dry.prepare (fs, 25.0); c.wet.prepare (fs, 25.0); c.hold.prepare (fs);
        }
        blend_.prepare (fs, 25.0); out_.prepare (fs, 25.0); swap_.prepare (fs, 8.0); ear_.prepare (fs); ear_.set (9.0, 170.0);
    }
    void clear() noexcept override { for (auto& c : ch_) { for (auto& v : c.voice) v->clear(); c.hold.clear(); } ear_.reset(); }
    void update (bool now) noexcept override
    {
        for (size_t i = 0; i < 2; ++i)
        {
            auto& c = ch_[i]; const int first = i == 0 ? (int) drawer1 : (int) drawer2;
            const double lean = share (first + 1), time = share (first + 2), mix = share (i == 0 ? mix1 : mix2);
            const int drawer = choice (first), note = choice (i == 0 ? note1 : note2);
            const double ms = note > 0 ? noteMs (note, bpm(), 40.0, 1200.0) : 0.0;
            for (size_t v = 0; v < lost::kVoices; ++v)
            {
                const bool mine = (int) (v / 2) == drawer;
                if (mine) c.voice[v]->set (time, ms);
                c.gain[v].to (! mine ? 0.0 : (v & 1 ? std::sin (0.5 * kPi * lean) : lean >= 1.0 ? 0.0 : std::cos (0.5 * kPi * lean)), now);
            }
            c.dry.to (std::cos (0.5 * kPi * mix), now); c.wet.to (std::sin (0.5 * kPi * mix), now); c.frozen = on (i == 0 ? freeze1 : freeze2);
        }
        blend_.to (share (blend), now); out_.to (dsp::dbToGain (value (level)), now); swap_.to (choice (route), now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            swap_.next();
            const double x = l[i], y = r[i]; double a = x, b = y;
            switch (swap_.is())
            {
                case 0: ch_[0].process (a, b); ch_[1].process (a, b); break;
                case 1: ch_[1].process (a, b); ch_[0].process (a, b); break;
                case 2: { double c = x, d = y; ch_[0].process (a, b); ch_[1].process (c, d); a = 0.7 * (a + c); b = 0.7 * (b + d); break; }
                default: { double c = y, d = y; b = x; ch_[0].process (a, b); ch_[1].process (c, d); a = 0.6 * (a + b); b = 0.6 * (c + d); break; }
            }
            // Pressed together: the louder of the two makes room for the softer, then both meet one curve.
            const double k = blend_.next(), e = ear_.process (std::max (std::abs (a), std::abs (b)));
            const double g = swap_.gain() * out_.next() * std::min (3.0, std::exp (-0.6 * k * std::log (std::max (e, 0.02) / 0.26))), push = 1.0 + 2.5 * k, back = 0.25 / soft (0.25 * push);
            a = g * (a + k * (back * soft (push * a) - a)); b = g * (b + k * (back * soft (push * b) - b));
            l[i] = (float) a; r[i] = (float) b;
        }
    }

    std::array<Channel, 2> ch_;
    Glide blend_, out_;
    Swap swap_;
    dsp::Envelope ear_;
};
} // namespace

void addLostProperty (Registry& r)
{
    EffectInfo i;
    i.id = "texture.lost-property"; i.name = "Lost Property"; i.reference = "Chase Bliss Lost + Found";
    i.note = "Two channels with twelve voices each, in pairs that blend, in series, side by side or split, with a hold for either. Our own design after the published structure; the voices are ours.";
    const std::vector<std::string> drawers { "Slow Fog / Clear Air", "Swelling Octaves / Stepping Repeats", "Ringing Phase / Band Drift", "Tape Echo / Tumbling Grains", "Pulse Voice / Kindred Strings", "Wide Ensemble / Old Copy" };
    i.params = { choiceParam ("drawer1", "Drawer 1", drawers, 3), percentParam ("modify1", "Modify 1", 70.0), percentParam ("time1", "Time 1", 55.0), choiceParam ("drawer2", "Drawer 2", drawers, 0), percentParam ("modify2", "Modify 2", 10.0), percentParam ("time2", "Time 2", 45.0),
        percentParam ("mix1", "Mix 1", 55.0), percentParam ("mix2", "Mix 2", 45.0), percentParam ("blend", "Blend", 35.0), choiceParam ("route", "Route", { "1 into 2", "2 into 1", "Side by Side", "Left 1, Right 2" }, 0),
        switchParam ("freeze1", "Freeze 1", false), switchParam ("freeze2", "Freeze 2", false), decibelParam ("level", "Level", -24.0, 12.0, 0.0), noteParam ("note1", "Note 1"), noteParam ("note2", "Note 2") };
    addBlock<LostProperty> (r, i);
}
} // namespace mr::texture
