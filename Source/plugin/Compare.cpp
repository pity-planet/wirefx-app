#include "Compare.h"

#include <algorithm>
#include <cmath>

using namespace juce;

namespace compare
{
namespace
{
constexpr float kFloor = 0.0063f;                          // -44 dB: louder than this is playing, not noise
constexpr float kFar = 0.0158f;                            // 36 dB under the loudest: the phrase has died away
constexpr double kAhead = 0.05, kPause = 1.2, kRelease = 0.35, kFade = 0.008, kSeam = 0.012;      // seconds
constexpr float kSilent = -60.0f;                          // LUFS
constexpr float kCeiling = 0.97f;

float gainOf (float db) { return Decibels::decibelsToGain (db, -90.0f); }

// Second order, direct form II transposed.
struct Two
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    double operator() (double x) noexcept { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
};
// The two filters of BS.1770 at any sample rate, from the frequencies and slopes behind its table for 48 kHz.
std::array<Two, 2> weighting (double rate)
{
    std::array<Two, 2> f;
    {
        const double k = std::tan (MathConstants<double>::pi * 1681.974450955533 / rate), q = 0.7071752369554196, high = std::pow (10.0, 3.999843853973347 / 20.0), band = std::pow (high, 0.4996667741545416), a0 = 1.0 + k / q + k * k;
        f[0].b0 = (high + band * k / q + k * k) / a0; f[0].b1 = 2.0 * (k * k - high) / a0; f[0].b2 = (high - band * k / q + k * k) / a0; f[0].a1 = 2.0 * (k * k - 1.0) / a0; f[0].a2 = (1.0 - k / q + k * k) / a0;
    }
    {
        const double k = std::tan (MathConstants<double>::pi * 38.13547087602444 / rate), q = 0.5003270373238773, a0 = 1.0 + k / q + k * k;
        f[1].b0 = 1.0; f[1].b1 = -2.0; f[1].b2 = 1.0; f[1].a1 = 2.0 * (k * k - 1.0) / a0; f[1].a2 = (1.0 - k / q + k * k) / a0;
    }
    return f;
}
} // namespace

int notesOf (const Phrase& p, int at, int n, mr::NoteEvent* to, int most) noexcept
{
    const int length = p.length(); if (length <= 0 || p.notes.empty()) return 0; int count = 0; at %= length;
    for (int done = 0; done < n;)
    {
        if (at == 0 && count < most) { mr::NoteEvent e; e.kind = mr::NoteEvent::Kind::allOff; e.offset = done; to[count++] = e; }
        const int m = jmin (n - done, length - at);
        for (const auto& e : p.notes) if (e.offset >= at && e.offset < at + m && count < most) { to[count] = e; to[count++].offset = done + e.offset - at; }
        done += m; at = (at + m) % length;
    }
    return count;
}

float loudness (const std::array<std::vector<float>, 2>& s, double rate)
{
    const int n = (int) s[0].size(), step = roundToInt (0.1 * rate); if (n < 4 * step || step < 1) return -99.0f;
    // The power of every tenth of a second; four of them make one block of the standard. It goes round, so the filters
    // are first brought up with the end of the sound, and the blocks run over the seam.
    std::vector<double> power ((size_t) (n / step), 0.0);
    for (const auto& x : s)
    {
        auto f = weighting (rate); for (int i = jmax (0, n - 5 * step); i < n; ++i) f[1] (f[0] ((double) x[(size_t) i]));
        for (size_t k = 0; k < power.size(); ++k) { double sum = 0.0; for (int i = 0; i < step; ++i) { const double y = f[1] (f[0] ((double) x[k * (size_t) step + (size_t) i])); sum += y * y; } power[k] += sum / step; }
    }
    std::vector<double> blocks; for (size_t k = 0; k < power.size(); ++k) { double sum = 0.0; for (size_t j = 0; j < 4; ++j) sum += power[(k + j) % power.size()]; blocks.push_back (sum * 0.25); }
    const auto level = [] (double p) { return -0.691 + 10.0 * std::log10 (p + 1.0e-20); };
    const auto over = [&] (double gate) { double sum = 0.0; int count = 0; for (const double p : blocks) if (level (p) > gate) { sum += p; ++count; } return count > 0 ? sum / count : 0.0; };
    const double first = over (-70.0); if (first <= 0.0) return -99.0f; const double second = over (level (first) - 10.0); return second > 0.0 ? (float) level (second) : -99.0f;
}

String missing (const mr::Registry& registry, const mr::RigState& rig)
{
    for (const auto& b : rig.blocks)
    {
        if (registry.find (b.effectId) == nullptr) return "an effect that this version does not have";
        for (const auto& path : StringArray::fromLines (String::fromUTF8 (b.resource.c_str()))) if (File::isAbsolutePath (path) && ! File (path).existsAsFile()) return File (path).getFileName();
    }
    return {};
}

Sound render (const mr::Registry& registry, const mr::RigState& rig, mr::GlobalSettings globals, const Phrase& phrase, const std::function<bool (float)>& goOn)
{
    constexpr int block = 256; const double rate = phrase.rate; const int length = phrase.length(); Sound out; if (length <= 0) return out;
    auto engine = std::make_unique<mr::Engine> (registry); globals.outputGainDb = 0.0f; globals.limiter = false; engine->setGlobals (globals); engine->prepare (rate, block); engine->levelWith ([] (const mr::RigState& s, auto& all, auto& keys) { all = s.levelsDb; keys = s.keysDb; }); engine->load (rig);

    // Rest, in which the supplies of the amps settle; then the phrase comes round to its start, so that what rings on
    // is there; then the phrase, and a little more for the seam.
    double tail = 1.0; for (const auto& b : rig.blocks) if (const auto* e = b.enabled ? engine->effectFor (b.id) : nullptr) tail += e->tailSeconds();
    const int rest = roundToInt (0.2 * rate), round = roundToInt (jlimit (1.5, 8.0, tail) * rate), seam = roundToInt (kSeam * rate), from = rest + round;
    std::array<std::vector<float>, 2> y; for (auto& s : y) s.assign ((size_t) (length + seam), 0.0f);
    std::array<std::vector<float>, kInputs> in; for (auto& s : in) s.assign ((size_t) block, 0.0f); std::vector<float> none ((size_t) block, 0.0f), l ((size_t) block), r ((size_t) block), send ((size_t) block); std::array<mr::NoteEvent, 512> keys;
    const auto placeOf = [&] (int64 t) { const int64 k = (t - from) % length; return (int) (k < 0 ? k + length : k); };
    int late = engine->latencySamples(); int64 end = (int64) from + length + seam + late; bool known = false;
    for (int64 t = 0; t < end; t += block)
    {
        if (goOn && ! goOn ((float) t / (float) end)) return {};
        for (int i = 0; i < block; ++i) { const int64 at = t + i; const int k = at < rest ? -1 : placeOf (at); for (size_t c = 0; c < (size_t) kInputs; ++c) in[c][(size_t) i] = k < 0 ? 0.0f : phrase.in[c][(size_t) k]; }
        const float* ins[] { in[0].data(), in[1].data(), in[2].data(), none.data(), none.data(), none.data() }; float* outs[] { l.data(), r.data(), send.data(), send.data() };
        mr::AudioIO io; io.unhurried = true; io.inputs = ins; io.numInputs = mr::kNumInputs; io.outputs = outs; io.numOutputs = mr::kNumOutputs; io.numSamples = block; io.notes = keys.data(); io.numNotes = t < rest ? 0 : notesOf (phrase, placeOf (t), block, keys.data(), (int) keys.size());
        engine->process (io); if ((t / block) % 32 == 0) engine->collectGarbage();
        if (! known && t >= from - 4 * block) { known = true; late = engine->latencySamples(); end = (int64) from + length + seam + late; }      // an effect may only know its latency once it has run
        for (int i = 0; i < block; ++i) if (const int64 k = t + i - from - late; k >= 0 && k < length + seam) { y[0][(size_t) k] = l[(size_t) i]; y[1][(size_t) k] = r[(size_t) i]; }
    }
    for (size_t c = 0; c < 2; ++c)
    {
        for (int i = 0; i < jmin (seam, length); ++i) { const float w = (float) i / (float) seam; y[c][(size_t) i] = y[c][(size_t) i] * w + y[c][(size_t) (length + i)] * (1.0f - w); }
        y[c].resize ((size_t) length); for (float& v : y[c]) { if (! std::isfinite (v)) v = 0.0f; out.peak = jmax (out.peak, std::abs (v)); }
        out.side[c] = std::move (y[c]);
    }
    out.loudness = loudness (out.side, rate); return out;
}

Match match (const Sound& a, const Sound& b, float masterDb)
{
    Match m; if (a.loudness < kSilent) { m.is = Match::Is::aSilent; return m; } if (b.loudness < kSilent) { m.is = Match::Is::bSilent; return m; }
    m.db = jlimit (-40.0f, 40.0f, a.loudness - b.loudness);
    // It is turned up only as far as nothing clips.
    const float room = Decibels::gainToDecibels (kCeiling / jmax (1.0e-6f, b.peak), -100.0f) - masterDb;
    if (m.db > 0.0f && m.db > room) { const float most = jmax (0.0f, room); m.off = m.db - most; m.db = most; if (m.off > 0.2f) m.is = Match::Is::noRoom; }
    return m;
}

// ===========================================================================================
Booth::Booth (const mr::Registry& r) : Thread ("Comparing two rigs"), registry_ (r) { for (auto& f : fed_) f.assign (8192, 0.0f); }      // Tracks::kMost, the longest piece the processor hands over
Booth::~Booth() { leave(); signalThreadShouldExit(); for (auto& n : latest_) n.store (~0u); notify(); stopThread (10000); }

void Booth::prepare (double rate) noexcept { if (rate_.load() > 0.0 && rate != rate_.load() && running()) broken_.store (true); }

void Booth::leave() noexcept { stage_.store (Stage::off); while (inside_.load()) Thread::yield(); }      // at most the rest of one block

bool Booth::listen (double rate)
{
    leave(); if (rate < 8000.0) return false; ear_.store (Ear::a); forget (0); forget (1); phraseNow_ = nullptr;
    try
    {
        for (auto& r : room_) r.assign ((size_t) (kLongest * rate), 0.0f); for (auto& r : ahead_) r.assign ((size_t) jmax (1, (int) (kAhead * rate)), 0.0f); keys_.assign (4096, {});
    }
    catch (const std::bad_alloc&) { for (auto& r : room_) r = {}; return false; }
    rate_.store (rate); broken_.store (false); finish_.store (false); filled_ = aheadAt_ = lastLoud_ = held_ = waited_ = 0; loudest_ = ringing_ = 0.0f; taken_.store (0); numNotes_.store (0); shown_.store (0); stage_.store (Stage::waiting); return true;
}
void Booth::loopNow() noexcept { finish_.store (true); }

bool Booth::give (Phrase p)
{
    if (p.length() < (int) (kShortest * p.rate)) { tooShort_ = true; return false; }
    const auto rate = p.rate; if (! listen (rate)) return false; leave(); begin (std::move (p)); return true;
}

void Booth::begin (Phrase p)
{
    phraseNow_ = std::make_shared<const Phrase> (std::move (p)); phrase_.put (std::make_unique<Score> (phraseNow_)); ear_.store (Ear::a); stage_.store (Stage::looping);
}

void Booth::set (Side s, const mr::RigState& rig, const mr::GlobalSettings& globals)
{
    if (phraseNow_ == nullptr) return; const auto i = (size_t) s; const auto number = ++number_; want_[i] = number; latest_[i].store (number); progress_[i].store (0.0f); trouble_[i] = Trouble::none; why_[i] = {};
    if (const auto what = missing (registry_, rig); what.isNotEmpty() && s == Side::b) { forget (i); trouble_[i] = Trouble::missing; why_[i] = what; return; }
    { const std::lock_guard<std::mutex> lock (mutex_); jobs_[i] = Job { number, rig, globals, phraseNow_ }; }
    if (! isThreadRunning()) startThread(); notify();      // as other threads: the sound runs far above them, and somebody waits for this
}
// Nothing is wanted on this side any more, and what is on its way comes too late.
void Booth::forget (size_t i)
{
    const auto number = ++number_; want_[i] = have_[i] = number; latest_[i].store (number); ready_[i] = false; sounds_[i] = nullptr; trouble_[i] = Trouble::none; why_[i] = {}; match_ = {};
    { const std::lock_guard<std::mutex> lock (mutex_); jobs_[i].reset(); done_[i].reset(); } sound_[i].put (std::make_unique<Played>());
}
void Booth::drop() { forget (1); if (ear_.load() == Ear::b) ear_.store (Ear::a); }

void Booth::hear (Ear e) noexcept { ear_.store (e); }
Ear Booth::heard() const noexcept { const auto e = ear_.load(); return stage() != Stage::looping ? Ear::live : e == Ear::b && ! ready_[1] ? Ear::a : e; }

void Booth::setMaster (float db) noexcept { if (db == masterDb_) return; masterDb_ = db; master_.store (gainOf (db)); rematch(); }
void Booth::rematch() { if (sounds_[0] == nullptr || sounds_[1] == nullptr) return; match_ = match (*sounds_[0], *sounds_[1], masterDb_); turn_.store (gainOf (match_.db)); }

void Booth::stop()
{
    // The audio thread fades back to the instrument and then hands over what it held; tick() frees it.
    leave(); forget (0); forget (1); phraseNow_ = nullptr; phrase_.put (std::make_unique<Score>()); broken_.store (false); for (auto& r : room_) r = {};
}

double Booth::position() const noexcept { const double rate = jmax (1.0, rate_.load()); return stage() == Stage::looping ? shown_.load() / rate : taken_.load() / rate; }

void Booth::tick()
{
    phrase_.collect(); for (auto& s : sound_) s.collect();
    if (stage() == Stage::taken)
    {
        const int n = taken_.load(); const double rate = rate_.load();
        if (n < (int) (kShortest * rate)) { listen (rate); tooShort_ = true; return; }
        Phrase p; p.rate = rate; const int fade = jmin (n, (int) (0.006 * rate));
        for (size_t c = 0; c < (size_t) kInputs; ++c) { p.in[c].assign (room_[c].begin(), room_[c].begin() + n); for (int i = 0; i < fade; ++i) { const float g = (float) i / (float) fade; p.in[c][(size_t) i] *= g; p.in[c][(size_t) (n - 1 - i)] *= g; } }
        for (int i = 0; i < numNotes_.load(); ++i) if (keys_[(size_t) i].offset < n) p.notes.push_back (keys_[(size_t) i]);
        for (auto& r : room_) r = {}; begin (std::move (p)); return;
    }
    if (stage() != Stage::looping) return;
    for (size_t i = 0; i < 2; ++i)
    {
        std::optional<Done> d; { const std::lock_guard<std::mutex> lock (mutex_); d = std::exchange (done_[i], std::nullopt); }
        if (! d || d->number != want_[i]) continue;        // too late: something else is wanted by now
        have_[i] = d->number; trouble_[i] = d->trouble; why_[i] = d->why; ready_[i] = d->sound != nullptr; sounds_[i] = d->sound; rematch(); sound_[i].put (std::make_unique<Played> (d->sound));
        if (d->sound != nullptr && d->sound->loudness < kSilent) trouble_[i] = Trouble::silent;
    }
}

void Booth::run()
{
    while (! threadShouldExit())
    {
        std::optional<Job> job; size_t i = 0;
        { const std::lock_guard<std::mutex> lock (mutex_); for (i = 0; i < 2; ++i) if (jobs_[i]) { job = std::exchange (jobs_[i], std::nullopt); break; } }
        if (! job) { wait (500); continue; }
        Done d; d.number = job->number;
        try
        {
            auto sound = std::make_shared<Sound> (render (registry_, job->rig, job->globals, *job->phrase, [&] (float p) { progress_[i].store (p); return ! threadShouldExit() && latest_[i].load() == job->number; }));
            if (sound->length() == 0) continue; d.sound = std::move (sound);
        }
        catch (const std::bad_alloc&) { d.trouble = Trouble::memory; }
        const std::lock_guard<std::mutex> lock (mutex_); done_[i] = std::move (d);
    }
}

// ---- audio thread -------------------------------------------------------------------------
void Booth::capture (const float* const* in, const mr::NoteEvent* notes, int numNotes, int n) noexcept
{
    using K = mr::NoteEvent::Kind; const int most = (int) room_[0].size(), lead = (int) ahead_[0].size(); const double rate = rate_.load(); auto stage = stage_.load(); int next = 0; const float fade = (float) std::exp (-1.0 / (0.15 * rate)), follow = (float) (1.0 - std::exp (-1.0 / (0.012 * rate)));
    for (int i = 0; i < n; ++i)
    {
        std::array<float, kInputs> x; float top = 0.0f; for (size_t c = 0; c < x.size(); ++c) { x[c] = in[c] != nullptr ? in[c][i] : 0.0f; top = jmax (top, std::abs (x[c])); }
        bool key = false; const int first = next; for (; next < numNotes && notes[next].offset <= i; ++next) { const auto k = notes[next].kind; if (k == K::on) { ++held_; key = true; } else if (k == K::off) held_ = jmax (0, held_ - 1); else if (k == K::allOff) held_ = 0; }
        if (stage == Stage::waiting)
        {
            // A string that still rings when this begins is not the phrase: the first note has to stand out from it. What
            // rings is followed slower than a string is struck, and faster than it dies away.
            const bool begins = key || (++waited_ > 2 * lead && top > kFloor && (ringing_ < kFloor || top > 2.5f * ringing_)); ringing_ = top > ringing_ ? ringing_ + (top - ringing_) * follow : ringing_ * fade;
            if (! begins) { for (size_t c = 0; c < x.size(); ++c) ahead_[c][(size_t) aheadAt_] = x[c]; if (++aheadAt_ >= lead) aheadAt_ = 0; if (finish_.load()) finish_.store (false); continue; }
            for (size_t c = 0; c < x.size(); ++c) for (int k = 0; k < lead; ++k) room_[c][(size_t) k] = ahead_[c][(size_t) ((aheadAt_ + k) % lead)];
            filled_ = lastLoud_ = lead; auto was = Stage::waiting; if (! stage_.compare_exchange_strong (was, Stage::taking)) return; stage = Stage::taking;
        }
        for (int k = first; k < next; ++k) if (const int count = numNotes_.load(); count < (int) keys_.size()) { keys_[(size_t) count] = notes[k]; keys_[(size_t) count].offset = filled_; numNotes_.store (count + 1); }
        for (size_t c = 0; c < x.size(); ++c) room_[c][(size_t) filled_] = x[c];
        ++filled_; loudest_ = jmax (loudest_, top); if (top > jmax (kFloor * 0.5f, loudest_ * kFar) || held_ > 0) lastLoud_ = filled_;
        const bool pause = filled_ - lastLoud_ > (int) (kPause * rate), now = finish_.exchange (false);
        if (now || pause || filled_ >= most) { taken_.store (now || filled_ >= most ? filled_ : jmin (filled_, lastLoud_ + (int) (kRelease * rate))); auto was = Stage::taking; stage_.compare_exchange_strong (was, Stage::taken); return; }
    }
    if (stage == Stage::taking) taken_.store (filled_);
}

void Booth::before (const float* const*& inputs, const mr::NoteEvent*& notes, int& numNotes, int n) noexcept
{
    inside_.store (true); const auto stage = stage_.load();
    if (broken_.load() || n > (int) fed_[0].size()) { inside_.store (false); return; }
    if (stage == Stage::waiting || stage == Stage::taking) capture (inputs, notes, numNotes, n);
    if (phrase_.waiting() && feed_ <= 0.0f && heardA_ <= 0.0f && heardB_ <= 0.0f) { phrase_.swap(); pos_ = 0; }
    for (size_t i = 0; i < 2; ++i) if (sound_[i].waiting() && (i == 0 ? heardA_ : heardB_) <= 0.0f) sound_[i].swap();

    // Until A is rendered the phrase goes through the rig itself, so that it is heard at once.
    const auto* p = phrase_.now != nullptr ? phrase_.now->get() : nullptr; const auto* a = sound_[0].now != nullptr ? sound_[0].now->get() : nullptr;
    const auto ear = ear_.load(); const bool free = ear == Ear::rig;
    if (free && stage == Stage::looping)
    {
        // Whoever plays comes first: a tenth of a second of playing, or a key, and the phrase makes room. After three seconds of silence it is back.
        float top = 0.0f; for (size_t c = 0; c < (size_t) kInputs; ++c) if (inputs[c] != nullptr) for (int i = 0; i < n; ++i) top = jmax (top, std::abs (inputs[c][i])); const double rate = rate_.load(); bool key = false; for (int i = 0; i < numNotes; ++i) key = key || notes[i].kind == mr::NoteEvent::Kind::on;
        if (top > 0.01f) { loudFor_ += n; softFor_ = 0; } else { softFor_ += n; if (softFor_ > (int) (0.05 * rate)) loudFor_ = 0; } if (key || loudFor_ > (int) (0.1 * rate)) own_.store (true); else if (softFor_ > (int) (3.0 * rate)) own_.store (false);
    }
    else { loudFor_ = softFor_ = 0; own_.store (false); }
    const bool wanted = stage == Stage::looping && p != nullptr && ! phrase_.waiting() && ear != Ear::live && (free ? ! own_.load() : (a == nullptr || a->length() != p->length()) && ! sound_[0].waiting());
    if (p != nullptr && (wanted || feed_ > 0.0f))
    {
        const float step = (float) (1.0 / (kFade * jmax (8000.0, p->rate))); const int length = p->length(); int k = pos_;
        for (int i = 0; i < n; ++i)
        {
            feed_ = wanted ? jmin (1.0f, feed_ + step) : jmax (0.0f, feed_ - step);
            for (size_t c = 0; c < (size_t) kInputs; ++c) { const float own = inputs[c] != nullptr ? inputs[c][i] : 0.0f; fed_[c][(size_t) i] = own + (p->in[c][(size_t) k] - own) * feed_; }
            if (++k >= length) k = 0;
        }
        for (size_t c = 0; c < to_.size(); ++c) to_[c] = c < (size_t) kInputs ? fed_[c].data() : inputs[c]; inputs = to_.data();
        if (wanted && ! p->notes.empty()) { int count = 0; if (! fedBefore_) { sent_[0] = {}; sent_[0].kind = mr::NoteEvent::Kind::allOff; count = 1; } numNotes = count + notesOf (*p, pos_, n, sent_.data() + count, (int) sent_.size() - count); notes = sent_.data(); fedBefore_ = true; }
    }
    if (! wanted && fedBefore_)
    {
        // Whatever key the phrase holds down is let go, and then come those of the player.
        fedBefore_ = false; sent_[0] = {}; sent_[0].kind = mr::NoteEvent::Kind::allOff; int count = 1; for (int i = 0; i < numNotes && count < (int) sent_.size(); ++i) sent_[(size_t) count++] = notes[i]; notes = sent_.data(); numNotes = count;
    }
    inside_.store (false);
}

void Booth::after (float* const* out, int n) noexcept
{
    inside_.store (true); const auto stage = stage_.load(); const auto* p = phrase_.now != nullptr ? phrase_.now->get() : nullptr;
    const bool loop = stage == Stage::looping && p != nullptr && ! phrase_.waiting() && ! broken_.load(); const float rest = 1.0f;
    if (! loop && heardA_ <= 0.0f && heardB_ <= 0.0f && live_ >= rest) { level_.store (0.0f); inside_.store (false); return; }

    const int length = p != nullptr ? p->length() : 0; const auto of = [&] (size_t i) -> const Sound* { const auto* s = sound_[i].now != nullptr ? sound_[i].now->get() : nullptr; return s != nullptr && s->length() == length && length > 0 ? s : nullptr; };
    const auto* a = of (0); const auto* b = of (1); const auto ear = ear_.load(); const bool mine = loop && ear != Ear::live && ear != Ear::rig, aWaits = sound_[0].waiting(), bWaits = sound_[1].waiting();
    const bool wantB = mine && ear == Ear::b && b != nullptr && ! bWaits, wantA = mine && a != nullptr && ! aWaits && ! wantB && ! (ear == Ear::b && b != nullptr && bWaits);
    const bool wantLive = ! mine || (a == nullptr && ! aWaits && ! wantB);
    const double rate = p != nullptr ? jmax (8000.0, p->rate) : 48000.0; const float step = (float) (1.0 / (kFade * rate)), glide = (float) (1.0 - std::exp (-1.0 / (0.01 * rate))), ease = (float) (1.0 - std::exp (-1.0 / (0.12 * rate)));
    const auto go = [step] (float& v, bool up) { v = up ? jmin (1.0f, v + step) : jmax (0.0f, v - step); }; const float master = master_.load(), turn = turn_.load(); float top = 0.0f; int k = pos_;
    if (heardB_ <= 0.0f) turned_ = turn; if (heardA_ <= 0.0f && heardB_ <= 0.0f) gain_ = master;
    for (int i = 0; i < n; ++i)
    {
        go (heardA_, wantA); go (heardB_, wantB); go (live_, wantLive); gain_ += (master - gain_) * glide; turned_ += (turn - turned_) * glide;
        float l = 0.0f, r = 0.0f; if (a != nullptr && heardA_ > 0.0f) { const float g = heardA_ * gain_; l += a->side[0][(size_t) k] * g; r += a->side[1][(size_t) k] * g; } if (b != nullptr && heardB_ > 0.0f) { const float g = heardB_ * gain_ * turned_; l += b->side[0][(size_t) k] * g; r += b->side[1][(size_t) k] * g; }
        const float high = jmax (std::abs (l), std::abs (r)); hold_ += (1.0f - hold_) * ease; if (high * hold_ > kCeiling) hold_ = kCeiling / high; l *= hold_; r *= hold_; top = jmax (top, high * hold_);
        out[0][i] = out[0][i] * live_ + l; out[1][i] = out[1][i] * live_ + r; if (length > 0 && ++k >= length) k = 0;
    }
    if (a == nullptr) heardA_ = 0.0f; if (b == nullptr) heardB_ = 0.0f;
    if (length > 0) { pos_ = k; shown_.store (k); } const float fall = (float) std::exp (-n / (0.2 * rate)); level_.store (jmax (top, level_.load() * fall));
    inside_.store (false);
}
} // namespace compare
