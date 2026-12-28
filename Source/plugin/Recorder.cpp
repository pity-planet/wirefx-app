#include "Recorder.h"
#include "TakeWriter.h"

#include <numeric>

using namespace juce;

namespace
{
constexpr int kPeaks = 4096;
constexpr double kLongest = 20.0 * 60.0, kStereo = 10.0 * 60.0;     // seconds of a file that are kept in memory, and of one that keeps both sides
constexpr float kFadeSeconds = 0.006f;

// Changes the sample rate with a windowed sinc, one filter per phase. Runs once,
// when a file is loaded, so it can afford a steep filter. Nothing comes back when stop() says so.
std::vector<float> resample (const std::vector<float>& in, int from, int to, const std::function<bool()>& stop = {})
{
    if (from == to || in.empty()) return in;
    const int64 g = std::gcd ((int64) from, (int64) to), up = to / g, down = from / g;
    const double cut = 0.96 * jmin (1.0, (double) to / (double) from);
    const int half = 8 * jlimit (3, 24, (int) std::ceil (3.0 / cut)), taps = 2 * half;
    std::vector<float> bank ((size_t) (up * taps));
    for (int64 p = 0; p < up; ++p)
    {
        double sum = 0.0; auto* h = bank.data() + p * taps;
        for (int k = 0; k < taps; ++k)
        {
            const double x = (double) (k - half + 1) - (double) p / (double) up, w = x / (double) half;
            const double sinc = std::abs (x) < 1.0e-9 ? cut : std::sin (MathConstants<double>::pi * cut * x) / (MathConstants<double>::pi * x);
            const double window = std::abs (w) >= 1.0 ? 0.0 : 0.42 + 0.5 * std::cos (MathConstants<double>::pi * w) + 0.08 * std::cos (2.0 * MathConstants<double>::pi * w);
            h[k] = (float) (sinc * window); sum += sinc * window;
        }
        for (int k = 0; k < taps; ++k) h[k] = (float) ((double) h[k] / sum);
    }
    std::vector<float> padded (in.size() + (size_t) (2 * taps), 0.0f), out ((size_t) (((int64) in.size() * up + down - 1) / down));
    std::copy (in.begin(), in.end(), padded.begin() + taps);
    int64 at = 0, phase = 0, count = 0;
    for (auto& y : out)
    {
        if ((++count & 0xffff) == 0 && stop && stop()) return {};
        const auto* x = padded.data() + taps + at - half + 1; const auto* h = bank.data() + phase * taps;
        float lane[8] {};
        for (int k = 0; k < taps; k += 8) for (int j = 0; j < 8; ++j) lane[j] += x[k + j] * h[k + j];
        y = lane[0] + lane[1] + lane[2] + lane[3] + lane[4] + lane[5] + lane[6] + lane[7];
        phase += down; at += phase / up; phase %= up;
    }
    return out;
}
} // namespace

std::vector<float> resampled (const std::vector<float>& in, int from, int to, const std::function<bool()>& stop) { return resample (in, from, to, stop); }

struct Recorder::Sound { std::vector<float> source, sourceR, data, dataR; int sourceRate = 0; double rate = 0.0; String name; std::array<float, kPeaks> peaks {}; };

struct Recorder::Impl
{
    using Take = TakeWriter;
    struct Clip { std::vector<float> data, right; };     // right: empty when both sides are the same

    ~Impl() { stop(); delete next.exchange (nullptr); delete trash.exchange (nullptr); delete current; }

    void stop()
    {
        armed.store (false);
        while (inside.load() || insideDry.load()) Thread::yield();           // at most the rest of one block
        take.reset(); for (auto& d : dry) d.reset();     // writes what is left and closes the files
    }
    void collect() noexcept { delete trash.exchange (nullptr); }

    // --- recording
    std::unique_ptr<Take> take; std::array<std::unique_ptr<Take>, 2> dry; std::atomic<bool> dryRuns { false }, insideDry { false };      // dry: the instrument and the microphone in front of the rig
    std::atomic<bool> armed { false }, inside { false };
    std::atomic<int64> frames { 0 };
    double rate = 0.0;

    // --- playing: the message thread's side
    std::vector<float> source, sourceR; int sourceRate = 0; String name; std::array<float, kPeaks> peaks {};
    std::atomic<int64> clipLength { 0 };
    std::atomic<float> gainDb { 0.0f }, gainLinear { 1.0f };
    std::atomic<bool> play { false }, loop { true }, through { false };
    std::atomic<int64> jump { -1 }, shown { 0 };
    std::atomic<Clip*> next { nullptr }, trash { nullptr };

    // --- playing: the audio thread's side
    Clip* current = nullptr;
    int64 pos = 0;
    float mix = 0.0f, cut = 1.0f, level = 1.0f, step = 0.004f, glide = 0.01f, within = 0.0f, hold = 1.0f, ease = 0.0002f;   // within: how much of it goes through the rig
    std::array<std::vector<float>, 2> beside; int besideLength = 0;    // what is added behind the rig
    int64 edge = 256;
    bool over = false;                                    // the end was reached: silence until faded back to the input

    void change() noexcept
    {
        if (next.load() != nullptr && trash.load() == nullptr)
        {
            trash.store (current); current = next.exchange (nullptr); pos = 0; over = false;
        }
        if (const auto j = jump.exchange (-1); j >= 0) { pos = current != nullptr ? jmin (j, (int64) current->data.size()) : 0; over = false; }
    }
};

Recorder::Recorder() : impl_ (std::make_unique<Impl>()) {}
Recorder::~Recorder() = default;

void Recorder::prepare (double sampleRate, int maxBlock)
{
    auto& m = *impl_;
    if (sampleRate <= 0.0) return;
    if (m.rate != sampleRate)
    {
        m.stop();                                         // a file has one sample rate
        const double old = m.rate; m.rate = sampleRate;
        if (! m.source.empty())
        {
            const auto at = old > 0.0 ? (int64) ((double) m.pos * sampleRate / old) : 0;
            delete m.next.exchange (nullptr); m.collect(); delete m.current;
            m.current = new Impl::Clip { resample (m.source, m.sourceRate, roundToInt (sampleRate)), resample (m.sourceR, m.sourceRate, roundToInt (sampleRate)) };
            m.clipLength.store ((int64) m.current->data.size()); m.pos = jmin (at, m.clipLength.load()); m.shown.store (m.pos);
        }
    }
    m.step = (float) (1.0 / (kFadeSeconds * sampleRate)); m.glide = (float) (1.0 - std::exp (-1.0 / (0.01 * sampleRate)));
    m.edge = jmax ((int64) 1, (int64) (kFadeSeconds * sampleRate));
    m.mix = 0.0f; m.cut = 1.0f; m.level = m.gainLinear.load(); m.within = m.through.load() ? 1.0f : 0.0f; m.hold = 1.0f; m.ease = (float) (1.0 - std::exp (-1.0 / (0.12 * sampleRate)));
    for (auto& b : m.beside) b.assign ((size_t) jmax (8192, maxBlock), 0.0f); m.besideLength = 0;
}

void Recorder::processInput (AudioBuffer<float>& buffer, int channels, uint32 which) noexcept
{
    auto& m = *impl_; m.besideLength = 0;
    const int n = buffer.getNumSamples(), room = jmin (n, (int) m.beside[0].size()); const float goal = m.through.load() ? 1.0f : 0.0f; channels = jmin (channels, buffer.getNumChannels()); m.besideLength = room;
    if (m.mix <= 0.0f && ! m.play.load()) { m.change(); m.over = false; m.cut = 1.0f; m.shown.store (m.pos); m.within = goal; m.besideLength = 0; return; }

    const bool looping = m.loop.load(); const float target = m.gainLinear.load();
    bool want = m.play.load();
    bool pending = m.jump.load() >= 0 || (m.next.load() != nullptr && m.trash.load() == nullptr);
    if (want && m.over) m.over = false;                   // started again right after the end
    for (int i = 0; i < n; ++i)
    {
        if (pending)
        {
            m.cut -= m.step;
            if (m.cut <= 0.0f || m.mix <= 0.0f) { m.cut = 0.0f; m.change(); pending = false; }
        }
        else if (m.cut < 1.0f) m.cut = jmin (1.0f, m.cut + m.step);

        const auto length = m.current != nullptr ? (int64) m.current->data.size() : 0;
        if (m.pos >= length)
        {
            m.pos = 0;
            if (! looping || length == 0) { m.over = true; want = false; m.play.store (false); }
        }
        m.mix = want ? jmin (1.0f, m.mix + m.step) : jmax (0.0f, m.mix - m.step);
        m.level += (target - m.level) * m.glide;
        m.within = goal > m.within ? jmin (goal, m.within + m.step) : jmax (goal, m.within - m.step);
        float x = 0.0f, y = 0.0f;
        if (! m.over && length > 0)
        {
            // Both ends of the file are faded, so that a loop closes without a click.
            const auto side = jmin (m.pos, length - 1 - m.pos);
            const float ends = side < m.edge ? (float) side / (float) m.edge : 1.0f;
            const auto& clip = *m.current; const float g = ends * m.cut * m.level; x = clip.data[(size_t) m.pos] * g; y = clip.right.empty() ? x : clip.right[(size_t) m.pos] * g;
            ++m.pos;
        }
        // An instrument has one voice: through the rig the sides are added up.
        const float in = m.mix * m.within, aside = m.mix - in, both = 0.5f * (x + y);
        for (int c = 0; c < channels; ++c) if (c > 31 || (which >> c & 1u) != 0) { auto& s = buffer.getWritePointer (c)[i]; s = s * (1.0f - in) + both * in; }
        if (i < room) { m.beside[0][(size_t) i] = x * aside; m.beside[1][(size_t) i] = y * aside; }
    }
    m.shown.store (m.pos);
}

void Recorder::processOutput (AudioBuffer<float>& buffer, int channels) noexcept
{
    auto& m = *impl_;
    if (channels > 0) for (int i = 0; i < jmin (m.besideLength, buffer.getNumSamples()); ++i)
    {
        // Rig and file together may be too much for the output: then both give way for a moment.
        float a = m.beside[0][(size_t) i], b = m.beside[1][(size_t) i]; auto& l = buffer.getWritePointer (0)[i]; if (channels < 2) { a = 0.5f * (a + b); b = 0.0f; }
        a += l; if (channels > 1) b += buffer.getWritePointer (1)[i]; const float top = jmax (std::abs (a), std::abs (b));
        m.hold += (1.0f - m.hold) * m.ease; if (top * m.hold > 0.98f) m.hold = 0.98f / top; l = a * m.hold; if (channels > 1) buffer.getWritePointer (1)[i] = b * m.hold;
    }
    m.inside.store (true);
    if (m.armed.load() && channels > 0 && ((m.dry[0] == nullptr && m.dry[1] == nullptr) || m.dryRuns.load()))      // with a plain one beside it both begin in the same block
    {
        auto& t = *m.take; const int n = buffer.getNumSamples();
        const float* l = buffer.getReadPointer (0); const float* r = channels > 1 ? buffer.getReadPointer (1) : l;
        const auto w = t.fifo.write (n);
        if (w.blockSize1 > 0) { std::copy (l, l + w.blockSize1, t.left.data() + w.startIndex1); std::copy (r, r + w.blockSize1, t.right.data() + w.startIndex1); }
        if (w.blockSize2 > 0) { std::copy (l + w.blockSize1, l + w.blockSize1 + w.blockSize2, t.left.data() + w.startIndex2); std::copy (r + w.blockSize1, r + w.blockSize1 + w.blockSize2, t.right.data() + w.startIndex2); }
        m.frames.fetch_add (w.blockSize1 + w.blockSize2);
    }
    m.inside.store (false);
}

void Recorder::processDry (const float* const* in, int n) noexcept
{
    auto& m = *impl_; m.insideDry.store (true);
    if (m.armed.load()) { if (m.dry[0] != nullptr) m.dry[0]->push (in[0], in[1], n); if (m.dry[1] != nullptr) m.dry[1]->push (in[2], in[2], n); m.dryRuns.store (true); }
    m.insideDry.store (false);
}

bool Recorder::startRecording (const File& file, String& error, const File& instrument, const File& microphone, int late)
{
    auto& m = *impl_; const auto say = [&] (const char* s) { error = String::fromUTF8 (s); return false; };
    if (m.rate <= 0.0) return say ("No audio yet. Choose an audio device in Settings");
    if (file.exists()) return say ("File already exists");
    m.stop();
    if (file.getParentDirectory().createDirectory().failed()) return say ("Cannot create the folder");
    auto disk = std::make_unique<Disk> (file);
    if (disk->out->failedToOpen()) return say ("Cannot create the file");
    std::unique_ptr<OutputStream> stream (std::move (disk));
    auto writer = WavAudioFormat().createWriterFor (stream, AudioFormatWriterOptions().withSampleRate (m.rate).withNumChannels (2).withBitsPerSample (24));
    if (writer == nullptr) return say ("Cannot record with this device setting");
    m.take = std::make_unique<Impl::Take> (std::move (writer), nextPowerOfTwo ((int) (m.rate * 8.0)));
    m.frames.store (0);
    if (! m.take->startThread (Thread::Priority::high)) { m.take.reset(); return say ("Cannot start recording"); }
    m.dryRuns.store (false); for (size_t i = 0; i < 2; ++i) if (const auto& f = i == 0 ? instrument : microphone; f != File())
    {
        const String note = String (i == 0 ? "The plain instrument" : "The plain microphone") + " of \"" + file.getFileName() + "\", from the same sample on. The finished sound is " + String (late) + " samples later";
        m.dry[i] = TakeWriter::create (f, m.rate, 0.0, { { "ICMT", note } }); if (m.dry[i] == nullptr) { m.take.reset(); for (auto& d : m.dry) d.reset(); file.deleteFile(); instrument.deleteFile(); microphone.deleteFile(); return say ("Cannot create the file for the dry input"); }
    }
    m.armed.store (true);
    return true;
}
void Recorder::stopRecording()                { impl_->stop(); }
bool Recorder::recording() const noexcept     { return impl_->armed.load() && impl_->take != nullptr && ! impl_->take->failed.load(); }
double Recorder::recordedSeconds() const noexcept { return impl_->rate > 0.0 ? (double) impl_->frames.load() / impl_->rate : 0.0; }

bool Recorder::loadFile (const File& file, String& error) { const auto sound = read (file, impl_->rate, error); return sound != nullptr && take (sound); }

std::shared_ptr<Recorder::Sound> Recorder::read (const File& file, double sampleRate, String& error, const std::function<bool()>& stop)
{
    const auto say = [&] (const char* s) { error = String::fromUTF8 (s); return nullptr; };
    if (! file.existsAsFile()) return say ("File not found");
    AudioFormatManager formats; formats.registerBasicFormats();
    const std::unique_ptr<AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->sampleRate <= 0.0 || reader->numChannels == 0 || reader->lengthInSamples <= 0) return say ("Unreadable file. Use WAV, AIFF, FLAC, MP3 or OGG");
    if ((double) reader->lengthInSamples / reader->sampleRate > kLongest) return say ("Files up to 20 minutes only");

    // A very long one is kept in mono: the sides are added up.
    const int total = (int) reader->lengthInSamples, sides = jmin (2, (int) reader->numChannels); const bool wide = sides > 1 && (double) total / reader->sampleRate <= kStereo;
    std::vector<float> mono ((size_t) total), right (wide ? (size_t) total : 0); AudioBuffer<float> part (2, 65536);
    for (int at = 0; at < total; at += part.getNumSamples())
    {
        const int n = jmin (part.getNumSamples(), total - at);
        if (stop && stop()) return nullptr;
        if (! reader->read (&part, 0, n, at, true, sides > 1)) return say ("The file is damaged");
        FloatVectorOperations::copyWithMultiply (mono.data() + at, part.getReadPointer (0), sides > 1 && ! wide ? 0.5f : 1.0f, n);
        if (wide) FloatVectorOperations::copy (right.data() + at, part.getReadPointer (1), n); else if (sides > 1) FloatVectorOperations::addWithMultiply (mono.data() + at, part.getReadPointer (1), 0.5f, n);
    }
    auto sound = std::make_shared<Sound>(); auto& m = *sound;
    m.source = std::move (mono); m.sourceR = std::move (right); m.sourceRate = roundToInt (reader->sampleRate); m.name = file.getFileName(); m.rate = sampleRate;
    for (int i = 0; i < kPeaks; ++i)
    {
        const auto a = (size_t) ((int64) i * total / kPeaks), b = jmax (a + 1, (size_t) ((int64) (i + 1) * total / kPeaks)); float top = 0.0f;
        for (auto k = a; k < jmin (b, m.source.size()); ++k) top = jmax (top, std::abs (m.source[k]), m.sourceR.empty() ? 0.0f : std::abs (m.sourceR[k]));
        m.peaks[(size_t) i] = jmin (1.0f, top);
    }
    m.data = m.rate > 0.0 ? resample (m.source, m.sourceRate, roundToInt (m.rate), stop) : m.source; m.dataR = m.rate > 0.0 ? resample (m.sourceR, m.sourceRate, roundToInt (m.rate), stop) : m.sourceR;
    return stop && stop() ? nullptr : sound;
}

bool Recorder::take (const std::shared_ptr<Sound>& sound)
{
    auto& m = *impl_; if (sound == nullptr || sound->data.empty() || sound->rate != m.rate) return false;
    auto clip = std::make_unique<Impl::Clip>(); clip->data = std::move (sound->data); clip->right = std::move (sound->dataR);
    std::swap (m.source, sound->source); std::swap (m.sourceR, sound->sourceR); m.sourceRate = sound->sourceRate; m.name = sound->name; m.peaks = sound->peaks;
    m.collect(); m.jump.store (-1); m.shown.store (0); m.clipLength.store ((int64) clip->data.size());
    delete m.next.exchange (clip.release());              // one that was never picked up
    return true;
}

void Recorder::setPlaying (bool on) noexcept    { impl_->play.store (on && impl_->clipLength.load() > 0); }
bool Recorder::playing() const noexcept         { return impl_->play.load(); }
void Recorder::setLooping (bool on) noexcept    { impl_->loop.store (on); }
bool Recorder::looping() const noexcept         { return impl_->loop.load(); }
void Recorder::setThroughRig (bool on) noexcept { impl_->through.store (on); }
bool Recorder::throughRig() const noexcept      { return impl_->through.load(); }
void Recorder::setGain (float db) noexcept      { impl_->gainDb.store (db); impl_->gainLinear.store (Decibels::decibelsToGain (db, -90.0f)); }
float Recorder::gain() const noexcept           { return impl_->gainDb.load(); }
double Recorder::position() const noexcept
{
    auto& m = *impl_; m.collect();                        // called regularly: a good moment to free the last file
    const auto j = m.jump.load(); return m.rate > 0.0 ? (double) (j >= 0 ? j : m.shown.load()) / m.rate : 0.0;
}
double Recorder::length() const noexcept
{
    const auto& m = *impl_; const double r = m.rate > 0.0 ? m.rate : (double) m.sourceRate;
    return r > 0.0 ? (double) m.clipLength.load() / r : 0.0;
}
void Recorder::seek (double seconds) noexcept   { auto& m = *impl_; m.jump.store (jlimit ((int64) 0, jmax ((int64) 0, m.clipLength.load() - 1), (int64) (seconds * m.rate))); }
String Recorder::fileName() const               { return impl_->name; }
std::vector<float> Recorder::overview (int points) const
{
    if (points <= 0 || impl_->source.empty()) return {};
    std::vector<float> out ((size_t) points);
    for (int i = 0; i < points; ++i)
    {
        const int a = (int) ((int64) i * kPeaks / points), b = jmax (a + 1, (int) ((int64) (i + 1) * kPeaks / points)); float top = 0.0f;
        for (int k = a; k < jmin (b, kPeaks); ++k) top = jmax (top, impl_->peaks[(size_t) k]);
        out[(size_t) i] = top;
    }
    return out;
}
