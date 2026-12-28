// The sustain pedal of a piano for a string instrument: what sounds when the pedal goes
// down stays, in up to five layers, while the hands play on.
#include "Boutique.h"
#include "BlockTools.h"
#include "ChordFinder.h"

namespace mr::pitch
{
namespace dampers
{
enum Param : int
{
    pBlend, pRise, pTail, pSustain, pHold, pCapture, pGroup, pLayers, pTone, pWetOnly, pSplit, pLevel, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.lifted-dampers";
    i.name = "Lifted Dampers";
    i.category = "Pitch";
    i.reference = "Gamechanger Audio Plus Pedal";
    i.method = Method::behavioural;
    i.note = "While Hold is down, notes and chords ring on without end, one layer over the other, and fade when it is let go. "
             "Our own spectral design after the published behaviour; catching every new pick by itself is an addition.";
    i.params = {
        knob ("blend", "Blend", Unit::percent, 0.0f, 200.0f, 110.0f),
        knob ("rise", "Rise", Unit::milliseconds, 20.0f, 4000.0f, 60.0f, 0.3f),
        knob ("tail", "Tail", Unit::seconds, 0.05f, 20.0f, 2.5f, 0.3f),
        knob ("sustain", "Sustain", Unit::percent, 0.0f, 100.0f, 100.0f),
        toggle ("hold", "Hold", true),
        pick ("capture", "Capture", { "On press", "Every pick" }, 1),
        pick ("group", "Layering", { "Single", "Group" }, 1),
        knob ("layers", "Layers", Unit::none, 1.0f, 5.0f, 5.0f),
        knob ("tone", "Tone", Unit::hertz, 300.0f, 16000.0f, 16000.0f, 0.3f),
        toggle ("wetOnly", "Wet Only", false),
        pick ("split", "Output", { "Mix", "Split" }, 0),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, -5.5f),
    };
    return i;
}

// Holds spectra. Around every peak the bins go on turning together at the speed that was
// measured for it; all layers are added up as spectra, so one transform back serves all.
class LayerBank
{
public:
    static constexpr int kLayers = 8;
    enum class State { empty, held, leaving };

    void prepare (double sampleRate)
    {
        size_ = 4096 * (sampleRate > 120000.0 ? 4 : (sampleRate > 60000.0 ? 2 : 1));
        fft_.prepare (size_);
        window_.resize ((size_t) size_);
        for (int i = 0; i < size_; ++i) window_[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * (i + 0.5) / size_));
        const size_t bins = (size_t) size_ / 2 + 1;
        for (auto* v : { &time_, &sum_ }) v->assign ((size_t) size_, 0.0f);
        for (auto* v : { &yr_, &yi_, &thenRe_, &thenIm_, &power_ }) v->assign (bins, 0.0f);
        for (auto& l : layers_) { l.re.assign (bins, 0.0f); l.im.assign (bins, 0.0f); l.regions.assign (bins, {}); }
    }
    void reset() noexcept
    {
        for (auto& l : layers_) { l.state = State::empty; l.gain = 0.0; l.count = 0; }
        std::fill (sum_.begin(), sum_.end(), 0.0f);
        at_ = count_ = births_ = 0;
    }
    int size() const noexcept { return size_; }
    int hop() const noexcept  { return size_ / 4; }
    int span() const noexcept { return size_ + size_ / 8; }
    // Per hop: how far a new layer comes up, what is left of a held and of a leaving one.
    void set (double up, double held, double leaving) noexcept { up_ = up; keep_ = held; leave_ = leaving; }

    void letGo() noexcept    { for (auto& l : layers_) if (l.state == State::held) l.state = State::leaving; }
    void takeBack() noexcept { for (auto& l : layers_) if (l.state == State::leaving && l.gain > 0.03) l.state = State::held; }
    // At most `most` layers stay held; the oldest go first.
    void limit (int most) noexcept
    {
        for (;;)
        {
            Layer* oldest = nullptr;
            int held = 0;
            for (auto& l : layers_) if (l.state == State::held) { ++held; if (oldest == nullptr || l.born < oldest->born) oldest = &l; }
            if (held <= most || oldest == nullptr) return;
            oldest->state = State::leaving;
        }
    }

    // `newest` as from History; needs span() samples of it.
    void capture (const float* newest) noexcept
    {
        Layer* free = nullptr;
        for (auto& l : layers_) if (l.state == State::empty) free = &l;
        if (free == nullptr) for (auto& l : layers_) if (l.state == State::leaving && (free == nullptr || l.gain < free->gain)) free = &l;
        if (free == nullptr) return;
        Layer& l = *free;
        const int half = size_ / 2, back = size_ / 8;
        look (newest - back, thenRe_, thenIm_); look (newest, l.re, l.im);
        for (size_t k = 0; k <= (size_t) half; ++k) power_[k] = l.re[k] * l.re[k] + l.im[k] * l.im[k];

        l.count = 0;
        int first = 0;
        for (int k = 1; k < half; ++k)
        {
            const size_t n = (size_t) k;
            if (power_[n] < power_[n - 1] || power_[n] <= power_[n + 1]) continue;
            // Down to the valley on the right; the next region begins behind it.
            int last = k;
            while (last + 1 < half && power_[(size_t) last + 1] < power_[(size_t) last]) ++last;
            const double a = (double) l.re[n] * thenRe_[n] + (double) l.im[n] * thenIm_[n], b = (double) l.im[n] * thenRe_[n] - (double) l.re[n] * thenIm_[n];
            double off = std::atan2 (b, a) - 2.0 * kPi * (((long long) k * back) % size_) / size_;
            off -= 2.0 * kPi * std::round (off / (2.0 * kPi));
            l.regions[(size_t) l.count++] = { first, last, 2.0 * kPi * k / size_ + off / back, 0.0 };
            first = last + 1;
            k = last;
        }
        l.state = State::held; l.full = false; l.gain = 0.0; l.born = ++births_;
    }
    double next() noexcept
    {
        if (count_ == 0) frame();
        if (++count_ >= hop()) count_ = 0;
        const double y = sum_[(size_t) at_];
        sum_[(size_t) at_] = 0.0f;
        at_ = (at_ + 1) & (size_ - 1);
        return y;
    }

private:
    struct Region { int first = 0, last = -1; double speed = 0.0, turn = 0.0; };
    struct Layer { State state = State::empty; bool full = false; double gain = 0.0; int count = 0, born = 0; std::vector<float> re, im; std::vector<Region> regions; };

    void look (const float* newest, std::vector<float>& re, std::vector<float>& im) noexcept
    {
        const float* x = newest - size_ + 1;
        for (int i = 0; i < size_; ++i) time_[(size_t) i] = x[i] * window_[(size_t) i];
        fft_.forward (time_.data(), re.data(), im.data());
    }
    void frame() noexcept
    {
        double sum = 0.0;
        for (auto& l : layers_)
        {
            if (l.state == State::held)         { if (l.full) l.gain *= keep_; else if ((l.gain += up_) >= 1.0) { l.gain = 1.0; l.full = true; } }
            else if (l.state == State::leaving) { l.gain *= leave_; if (l.gain < 1.0e-4) { l.state = State::empty; l.gain = 0.0; } }
            sum += l.gain * l.gain;
        }
        if (sum <= 0.0) return;
        // Several layers of the same music add up; together they grow by less than they would.
        const double together = 1.0 / std::sqrt (std::max (1.0, 0.45 * sum + 0.55));
        std::fill (yr_.begin(), yr_.end(), 0.0f); std::fill (yi_.begin(), yi_.end(), 0.0f);
        for (auto& l : layers_)
        {
            if (l.gain <= 0.0) continue;
            for (int r = 0; r < l.count; ++r)
            {
                Region& g = l.regions[(size_t) r];
                const float c = (float) (l.gain * together * std::cos (g.turn)), s = (float) (l.gain * together * std::sin (g.turn));
                for (size_t k = (size_t) g.first; k <= (size_t) g.last; ++k)
                {
                    yr_[k] += l.re[k] * c - l.im[k] * s; yi_[k] += l.re[k] * s + l.im[k] * c;
                }
                g.turn = std::fmod (g.turn + g.speed * hop(), 2.0 * kPi);
            }
        }
        yi_[0] = yi_[(size_t) size_ / 2] = 0.0f;
        fft_.inverse (yr_.data(), yi_.data(), time_.data());
        for (int i = 0; i < size_; ++i) sum_[(size_t) ((at_ + i) & (size_ - 1))] += time_[(size_t) i] * window_[(size_t) i] * (float) (2.0 / 3.0);
    }

    int size_ = 4096, at_ = 0, count_ = 0, births_ = 0;
    double up_ = 1.0, keep_ = 1.0, leave_ = 0.9;
    RealFft fft_;
    std::vector<float> window_, time_, sum_, yr_, yi_, thenRe_, thenIm_, power_;
    std::array<Layer, kLayers> layers_;
};

class LiftedDampers : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        past_.reset(); picks_.reset(); bank_.reset(); tone_.reset();
        for (auto* g : { &blend_, &dry_, &split_, &level_ }) g->snap();
        down_ = isOn (pHold); wait_ = -1;
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i);
            past_.push ((float) x);
            const bool picked = picks_.push (x);
            if (isOn (pHold) != down_)
            {
                down_ = ! down_;
                if (! down_) { bank_.letGo(); wait_ = -1; }
                else { if (whole (pGroup) == 1) bank_.takeBack(); if (picks_.level() > 2.0e-3) grab (0); }
            }
            if (down_ && whole (pCapture) == 1)
            {
                // A new note is caught when it fills the window. The next pick may come sooner:
                // then what is there of it has to do, without the new pick itself.
                if (picked)
                {
                    if (wait_ >= 0 && wait_ < bank_.size() / 2) grab ((int) (0.004 * fs()));
                    wait_ = bank_.size() + (int) (0.012 * fs());
                }
                else if (wait_ >= 0 && --wait_ < 0 && picks_.level() > 2.0e-3) grab (0);
            }
            const double y = roundOff (blend_.next() * tone_.process (bank_.next()));
            const double dry = dry_.next(), apart = split_.next(), g = level_.next();
            b.left[i]  = (float) (g * (dry * b.left[i] + (1.0 - apart) * y));
            b.right[i] = (float) (g * (dry * (1.0 - apart) * b.right[i] + y));
        }
    }
    double tailSeconds() const noexcept override { return isOn (pHold) ? 60.0 : value (pTail) + 0.2; }

private:
    void grab (int late) noexcept
    {
        bank_.limit ((whole (pGroup) == 1 ? whole (pLayers) : 1) - 1);
        bank_.capture (past_.newest() - late);
    }
    void setUp (int) override
    {
        bank_.prepare (fs()); past_.prepare (bank_.span() + (int) (0.01 * fs()) + 16); picks_.prepare (fs()); tone_.prepare (fs(), 16000.0);
        for (auto* g : { &blend_, &dry_, &split_, &level_ }) g->prepare (fs(), 12.0);
    }
    void changed (int) noexcept override
    {
        blend_.set (share (pBlend)); dry_.set (isOn (pWetOnly) ? 0.0 : 1.0); split_.set (whole (pSplit)); level_.set (gain (pLevel)); tone_.set (value (pTone));
        const double hop = bank_.hop() / fs();
        // A full Sustain never fades; below it a held layer loses 60 dB in 1 to 60 seconds.
        const double held = value (pSustain) >= 99.9 ? 1.0 : std::pow (10.0, -3.0 * hop / std::pow (60.0, share (pSustain)));
        bank_.set (std::min (1.0, 1000.0 * hop / value (pRise)), held, std::pow (10.0, -3.0 * hop / value (pTail)));
    }

    History past_;
    PickDetector picks_;
    LayerBank bank_;
    ToneCut tone_;
    Glide blend_, dry_, split_, level_;
    int wait_ = -1;
    bool down_ = false;
};
} // namespace dampers

void addLiftedDampers (Registry& r) { addBlock<dampers::LiftedDampers> (r, dampers::info()); }
} // namespace mr::pitch
