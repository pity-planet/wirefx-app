// Plays neural captures of amplifiers and pedals (.nam) with NeuralAmpModelerCore.
#include "FileBlocks.h"
#include "FileSupport.h"
#include "SincResampler.h"
#include "../core/CircuitEffect.h" // kFullScaleVolts

#include "NAM/activations.h"
#include "NAM/convnet.h"
#include "NAM/get_dsp.h"
#include "NAM/slimmable.h"
#include "NAM/wavenet/model.h"

#include <array>
#include <cstdio>
#include <fstream>
#include <new>
#include <optional>

namespace mr
{
namespace
{
using dsp::Smoother;
using namespace file;
using json = nlohmann::json;

constexpr int kChunk = 128;             // captures run fastest in blocks of 64 to 256
constexpr int kControlInterval = 32;
constexpr double kCommonLoudness = -18.0; // dB; every capture is brought here by "Loudness"

// Level of a full-scale sine in this rig, in dBu (0 dBu is 0.7746 V rms).
double fullScaleDbu() { return dsp::gainToDb (kFullScaleVolts / std::sqrt (2.0) / std::sqrt (0.6)); }

// --- faster parts for the library -------------------------------------------------

// Same function as the library's own, correct to 3e-7 instead of being an approximation,
// and vectorised: a standard WaveNet needs half the time with it.
struct VectorTanh : nam::activations::Activation
{
    using Activation::apply;
    void apply (float* data, long size) override { Eigen::Map<Eigen::ArrayXf> x (data, size); x = x.tanh(); }
};

// The library's ConvNet allocates in process(). This one computes the same without.
class QuietConvNet : public nam::convnet::ConvNet
{
public:
    QuietConvNet (const nam::convnet::ConvNetConfig& c, std::vector<float>& weights, double rate)
        : ConvNet (c.in_channels, c.out_channels, c.channels, c.dilations, c.batchnorm, c.activation, weights, rate, c.groups),
          head_ (c.out_channels, c.channels), bias_ (c.out_channels)
    {
        const float* w = weights.data() + weights.size() - (size_t) (c.out_channels * c.channels + c.out_channels); // stored last
        for (int o = 0; o < c.out_channels; ++o) for (int i = 0; i < c.channels; ++i) head_ (o, i) = *w++;
        for (int o = 0; o < c.out_channels; ++o) bias_ (o) = *w++;
    }

    void SetMaxBufferSize (const int frames) override
    {
        ConvNet::SetMaxBufferSize (frames);
        first_.setZero (NumInputChannels(), frames);
        between_.setZero (head_.cols(), frames);
        last_.setZero (head_.rows(), frames);
    }

    void process (NAM_SAMPLE** input, NAM_SAMPLE** output, const int frames) override
    {
        for (int i = 0; i < frames; ++i) for (int c = 0; c < NumInputChannels(); ++c) first_ (c, i) = (float) input[c][i];
        _blocks[0].Process (first_, frames);
        for (size_t k = 1; k < _blocks.size(); ++k)
        {
            between_.leftCols (frames) = _blocks[k - 1].GetOutput (frames);
            _blocks[k].Process (between_, frames);
        }
        between_.leftCols (frames) = _blocks.back().GetOutput (frames);
        last_.leftCols (frames).noalias() = head_ * between_.leftCols (frames);
        last_.leftCols (frames).colwise() += bias_;
        for (int c = 0; c < NumOutputChannels(); ++c) for (int i = 0; i < frames; ++i) output[c][i] = (NAM_SAMPLE) last_ (c, i);
    }

private:
    Eigen::MatrixXf head_, first_, between_, last_;
    Eigen::VectorXf bias_;
};

struct QuietConvNetConfig : nam::convnet::ConvNetConfig
{
    std::unique_ptr<nam::DSP> create (std::vector<float> weights, double rate) override { return std::make_unique<QuietConvNet> (*this, weights, rate); }
};

const char* const kQuietConvNet = "ModularRig.ConvNet";

// Once per process, before any audio runs.
void installParts()
{
    struct Access : nam::activations::Activation { static auto& all() { return _activations; } };
    static const bool done = []
    {
        Access::all()["Tanh"] = std::make_shared<VectorTanh>();
        nam::ConfigParserRegistry::instance().registerParser (kQuietConvNet, [] (const json& config, double)
        {
            auto c = std::make_unique<QuietConvNetConfig>();
            static_cast<nam::convnet::ConvNetConfig&> (*c) = nam::convnet::parse_config_json (config);
            return c;
        });
        return true;
    }();
    (void) done;
}

// --- checking a file before the library sees it -------------------------------------
// The library reads weights without looking at the end of the list, and looks up keys
// that must exist. A damaged file would make it read foreign memory, so everything it
// relies on is checked here first, for every model inside the file.

struct Damaged : std::runtime_error { using std::runtime_error::runtime_error; };

const json& need (const json& j, const char* key)
{
    const auto it = j.find (key);
    if (it == j.end()) throw Damaged (std::string ("The capture is damaged: \"") + key + "\" is missing.");
    return *it;
}

int64_t whole (const json& j, const char* name, int64_t lo, int64_t hi)
{
    if (! j.is_number()) throw Damaged (std::string ("The capture is damaged: \"") + name + "\" is not a number.");
    const double v = j.get<double>();
    if (v != std::floor (v) || v < (double) lo || v > (double) hi) throw Damaged (std::string ("The capture is damaged: \"") + name + "\" has an impossible value.");
    return (int64_t) v;
}
int64_t whole (const json& parent, const char* key, int64_t lo, int64_t hi, std::optional<int64_t> otherwise)
{
    if (otherwise && parent.find (key) == parent.end()) return *otherwise;
    return whole (need (parent, key), key, lo, hi);
}

constexpr int64_t kMaxWidth = 4096, kMaxKernel = 65536, kMaxDilation = 1 << 22;

int64_t convolution (int64_t in, int64_t out, int64_t kernel, bool bias, int64_t groups)
{
    if (in % groups != 0 || out % groups != 0) throw Damaged ("The capture is damaged: its channels cannot be divided into groups.");
    return kernel * (in / groups) * out + (bias ? out : 0);
}

void checkActivation (const json& a)
{
    if (a.is_string()) return;
    if (! a.is_object() || ! need (a, "type").is_string()) throw Damaged ("The capture is damaged: an activation is not described.");
    if (const auto s = a.find ("negative_slopes"); s != a.end() && (! s->is_array() || s->empty())) throw Damaged ("The capture is damaged: an activation is not described.");
}

// Everything the configuration of a WaveNet is asked for without a question.
void checkWaveNetKeys (const json& c)
{
    const json& layers = need (c, "layers");
    if (! layers.is_array() || layers.empty() || layers.size() > 64) throw Damaged ("The capture is damaged: it has no layers.");
    if (! need (c, "head_scale").is_number()) throw Damaged ("The capture is damaged: \"head_scale\" is not a number.");
    whole (c, "in_channels", 1, 64, 1);
    for (const json& l : layers)
    {
        if (! l.is_object()) throw Damaged ("The capture is damaged: a layer is not described.");
        const auto width = whole (l, "channels", 1, kMaxWidth, {});
        whole (l, "bottleneck", 1, kMaxWidth, width);
        whole (l, "input_size", 1, kMaxWidth, {});
        whole (l, "condition_size", 1, kMaxWidth, {});
        whole (l, "groups_input", 1, kMaxWidth, 1);
        whole (l, "groups_input_mixin", 1, kMaxWidth, 1);
        const json& dilations = need (l, "dilations");
        if (! dilations.is_array() || dilations.empty() || dilations.size() > 1024) throw Damaged ("The capture is damaged: \"dilations\" is not a list.");
        for (const json& d : dilations) whole (d, "dilations", 1, kMaxDilation);
        if (const auto k = l.find ("kernel_size"); k != l.end()) whole (*k, "kernel_size", 1, kMaxKernel);
        if (const auto k = l.find ("kernel_sizes"); k != l.end())
        {
            if (! k->is_array()) throw Damaged ("The capture is damaged: \"kernel_sizes\" is not a list.");
            for (const json& v : *k) whole (v, "kernel_sizes", 1, kMaxKernel);
        }
        const json& a = need (l, "activation");
        if (a.is_array()) { for (const json& v : a) checkActivation (v); } else checkActivation (a);
        if (const auto s = l.find ("secondary_activation"); s != l.end() && ! s->is_null())
        {
            if (s->is_array()) { for (const json& v : *s) if (! v.is_null()) checkActivation (v); } else checkActivation (*s);
        }
        if (const auto h = l.find ("head"); h != l.end() && h->is_object())
        {
            whole (*h, "out_channels", 1, kMaxWidth, {});
            whole (*h, "kernel_size", 1, kMaxKernel, {});
            whole (*h, "head_dilation", 1, kMaxDilation, 1);
        }
        else whole (l, "head_size", 1, kMaxWidth, {});
        for (const char* key : { "layer1x1", "head1x1" })
            if (const auto o = l.find (key); o != l.end())
            {
                if (! o->is_object()) throw Damaged (std::string ("The capture is damaged: \"") + key + "\" is not described.");
                need (*o, "active"); whole (*o, "groups", 1, kMaxWidth, {});
                if (std::string (key) == "head1x1") whole (*o, "out_channels", 1, kMaxWidth, {});
            }
        for (const char* key : { "conv_pre_film", "conv_post_film", "input_mixin_pre_film", "input_mixin_post_film", "activation_pre_film", "activation_post_film", "layer1x1_post_film", "head1x1_post_film" })
            if (const auto f = l.find (key); f != l.end())
            {
                if (f->is_object()) whole (*f, "groups", 1, kMaxWidth, 1);
                else if (! f->is_boolean() || f->get<bool>()) throw Damaged (std::string ("The capture is damaged: \"") + key + "\" is not described.");
            }
        if (const auto s = l.find ("slimmable"); s != l.end() && s->is_object())
            if (const auto k = s->find ("kwargs"); k != s->end() && k->is_object())
                if (const auto widths = k->find ("allowed_channels"); widths != k->end())
                {
                    if (! widths->is_array()) throw Damaged ("The capture is damaged: \"allowed_channels\" is not a list.");
                    for (const json& v : *widths) whole (v, "allowed_channels", 1, width);
                }
    }
    if (const auto h = c.find ("head"); h != c.end() && ! h->is_null())
    {
        if (! h->is_object()) throw Damaged ("The capture is damaged: \"head\" is not described.");
        whole (*h, "channels", 1, kMaxWidth, {}); whole (*h, "out_channels", 1, kMaxWidth, {});
        const json& kernels = need (*h, "kernel_sizes");
        if (! kernels.is_array() || kernels.empty()) throw Damaged ("The capture is damaged: \"kernel_sizes\" is not a list.");
        for (const json& v : kernels) whole (v, "kernel_sizes", 1, kMaxKernel);
        checkActivation (need (*h, "activation"));
    }
}

// The library only compares some of the sizes that have to be equal.
void checkWaveNetSizes (const nam::wavenet::WaveNetConfig& c)
{
    const auto same = [] (int64_t a, int64_t b) { if (a != b) throw Damaged ("The capture is damaged: the sizes of its layers do not fit together."); };
    const auto& all = c.layer_array_params;
    for (size_t i = 0; i < all.size(); ++i)
    {
        const auto& a = all[i];
        same (a.input_size, i == 0 ? c.in_channels : all[i - 1].channels);
        if (! c.condition_dsp) same (a.condition_size, c.in_channels);
        if (i > 0) same (a.head1x1_params.active ? a.head1x1_params.out_channels : a.bottleneck, all[i - 1].head_size);
        // Behind a gate each channel needs its own slope, or the library reads past the list.
        const auto slopes = [&] (const nam::activations::ActivationConfig& f)
        {
            if (f.type == nam::activations::ActivationType::PReLU) same (f.negative_slopes ? (int64_t) f.negative_slopes->size() : 1, a.bottleneck);
        };
        for (size_t k = 0; k < a.dilations.size(); ++k)
            if (a.gating_modes[k] != nam::wavenet::GatingMode::NONE) { slopes (a.activation_configs[k]); slopes (a.secondary_activation_configs[k]); }
        int64_t reach = (int64_t) (a.head_kernel_size - 1) * a.head_dilation;
        for (size_t k = 0; k < a.dilations.size(); ++k) reach += (int64_t) (a.kernel_sizes[k] - 1) * a.dilations[k];
        if (reach > kMaxDilation) throw Damaged ("The capture is damaged: its memory would be impossibly long.");
    }
}

int64_t countWaveNet (const nam::wavenet::WaveNetConfig& c)
{
    using namespace nam::wavenet;
    int64_t n = 0;
    for (const auto& a : c.layer_array_params)
    {
        const int64_t width = a.channels, inner = a.bottleneck, cond = a.condition_size;
        const auto film = [&] (const _FiLMParams& f, int64_t size) { return f.active ? convolution (cond, (f.shift ? 2 : 1) * size, 1, true, f.groups) : 0; };
        n += convolution (a.input_size, width, 1, false, 1);
        for (size_t i = 0; i < a.dilations.size(); ++i)
        {
            const int64_t out = a.gating_modes[i] == GatingMode::NONE ? inner : 2 * inner;
            n += convolution (width, out, a.kernel_sizes[i], true, a.groups_input) + convolution (cond, out, 1, false, a.groups_input_mixin);
            if (a.layer1x1_params.active) n += convolution (inner, width, 1, true, a.layer1x1_params.groups);
            if (a.head1x1_params.active)  n += convolution (inner, a.head1x1_params.out_channels, 1, true, a.head1x1_params.groups);
            n += film (a.conv_pre_film_params, width) + film (a.conv_post_film_params, out) + film (a.input_mixin_pre_film_params, cond)
               + film (a.input_mixin_post_film_params, out) + film (a.activation_pre_film_params, out) + film (a.activation_post_film_params, inner);
            if (a.layer1x1_params.active) n += film (a._layer1x1_post_film_params, width);
            if (a.head1x1_params.active)  n += film (a.head1x1_post_film_params, a.head1x1_params.out_channels);
        }
        n += convolution (a.head1x1_params.active ? a.head1x1_params.out_channels : inner, a.head_size, a.head_kernel_size, a.head_bias, 1);
    }
    if (c.head_params)
    {
        int64_t in = c.head_params->in_channels;
        const auto& k = c.head_params->kernel_sizes;
        for (size_t i = 0; i < k.size(); ++i)
        {
            const int64_t out = i + 1 == k.size() ? c.head_params->out_channels : c.head_params->channels;
            n += convolution (in, out, k[i], true, 1); in = out;
        }
    }
    return n + 1; // the head's scale
}

// Checks one model and those inside it, and returns how many weights they have in total.
// Leaves out what could only do harm: metadata of the wrong kind, a missing sample rate.
int64_t checkModel (json& m, int depth = 0)
{
    if (depth > 8) throw Damaged ("The capture is damaged: its models are nested too deeply.");
    if (! m.is_object()) throw Damaged ("This is not a capture: the file does not describe a model.");
    if (! need (m, "version").is_string() || ! need (m, "architecture").is_string()) throw Damaged ("The capture is damaged: version or architecture are not readable.");
    const auto version = m["version"].get<std::string>(), kind = m["architecture"].get<std::string>();
    if (nam::is_version_supported (version) == nam::Supported::NO)
        throw Damaged ("The capture has file version " + version + ". Versions " + nam::EARLIEST_SUPPORTED_NAM_FILE_VERSION + " to " + nam::LATEST_FULLY_SUPPORTED_NAM_FILE_VERSION + " can be used.");

    json& c = m["config"];
    if (! c.is_object()) throw Damaged ("The capture is damaged: \"config\" is missing.");
    const json& w = need (m, "weights");
    if (! w.is_array()) throw Damaged ("The capture is damaged: \"weights\" is not a list.");
    for (const json& v : w)
        if (! v.is_number() || ! std::isfinite (v.get<float>())) throw Damaged ("The capture is damaged: a weight is not a usable number.");

    if (const auto r = m.find ("sample_rate"); r != m.end())
    {
        if (! r->is_number()) m.erase (r);
        else if (const double hz = r->get<double>(); hz <= 0.0) m.erase (r);
        else if (hz < 8000.0 || hz > 768000.0) throw Damaged ("The capture is damaged: its sample rate is impossible.");
    }
    if (const auto d = m.find ("metadata"); d != m.end())
    {
        if (! d->is_object()) m.erase (d);
        else for (const char* key : { "loudness", "input_level_dbu", "output_level_dbu" })
            if (const auto v = d->find (key); v != d->end() && (! v->is_number() || std::abs (v->get<double>()) > 200.0)) d->erase (v);
    }

    const auto given = (int64_t) w.size();
    int64_t expected = 0, inside = 0;
    if (kind == "WaveNet")
    {
        if (const auto d = c.find ("condition_dsp"); d != c.end() && ! d->is_null()) inside = checkModel (*d, depth + 1);
        checkWaveNetKeys (c);
        const auto described = nam::wavenet::parse_config_json (c, nam::get_sample_rate_from_nam_file (m));
        checkWaveNetSizes (described);
        expected = countWaveNet (described);
    }
    else if (kind == "LSTM")
    {
        const auto layers = whole (c, "num_layers", 0, 256, {}), size = whole (c, "hidden_size", 1, kMaxWidth, {}), first = whole (c, "input_size", 1, kMaxWidth, {});
        const auto ins = whole (c, "in_channels", 1, 64, 1), outs = whole (c, "out_channels", 1, 64, 1);
        if (first != ins) throw Damaged ("The capture is damaged: its input sizes do not fit together.");
        for (int64_t i = 0; i < layers; ++i) expected += 4 * size * ((i == 0 ? first : size) + size) + 4 * size + 2 * size;
        expected += outs * size + outs;
    }
    else if (kind == "ConvNet")
    {
        const auto width = whole (c, "channels", 1, kMaxWidth, {}), groups = whole (c, "groups", 1, kMaxWidth, 1);
        const auto ins = whole (c, "in_channels", 1, 64, 1), outs = whole (c, "out_channels", 1, 64, 1);
        const json& dilations = need (c, "dilations");
        if (! dilations.is_array() || dilations.empty()) throw Damaged ("The capture is damaged: \"dilations\" is not a list.");
        if (! need (c, "batchnorm").is_boolean()) throw Damaged ("The capture is damaged: \"batchnorm\" is not readable.");
        checkActivation (need (c, "activation"));
        const bool norm = c["batchnorm"].get<bool>();
        for (size_t i = 0; i < dilations.size(); ++i)
        {
            whole (dilations[i], "dilations", 1, kMaxDilation);
            expected += convolution (i == 0 ? ins : width, width, 2, ! norm, groups) + (norm ? 4 * width + 1 : 0);
        }
        expected += width * outs + outs;
        m["architecture"] = kQuietConvNet;
    }
    else if (kind == "Linear")
    {
        const auto taps = whole (c, "receptive_field", 1, 1 << 24, {}), ins = whole (c, "in_channels", 1, 64, 1), outs = whole (c, "out_channels", 1, 64, 1);
        if (! need (c, "bias").is_boolean()) throw Damaged ("The capture is damaged: \"bias\" is not readable.");
        expected = taps * (ins == outs ? 1 : std::max (ins, outs)) + (c["bias"].get<bool>() ? (ins == outs ? 1 : outs) : 0);
    }
    else if (kind == "SlimmableContainer" || kind == "Sequential")
    {
        const bool sizes = kind == "SlimmableContainer";
        json& models = c[sizes ? "submodels" : "models"];
        if (! models.is_array() || models.empty()) throw Damaged ("The capture is damaged: it contains no models.");
        for (json& e : models)
        {
            if (sizes && (! e.is_object() || ! need (e, "max_value").is_number())) throw Damaged ("The capture is damaged: a size is not described.");
            if (sizes) need (e, "model");
            inside += checkModel (sizes ? e["model"] : e, depth + 1);
        }
        expected = sizes ? given : 0; // a container ignores its own list
    }
    else throw Damaged ("The capture uses the architecture \"" + kind + "\", which is not known here.");

    if (given != expected) throw Damaged ("The capture is damaged: it needs " + std::to_string (expected) + " weights and contains " + std::to_string (given) + ".");
    return expected + inside;
}

// --- a checked file -------------------------------------------------------------------

struct Capture
{
    std::string name, kind;
    json model;
    int64_t weights = 0;
    double rate = 48000.0;               // files without one are older than the field, and all of those are 48 kHz

    struct Levels { std::optional<double> loudness, inputDbu, outputDbu; };

    // A capture with several models may describe each of them.
    Levels levels (int size) const
    {
        Levels out;
        const auto read = [&out] (const json& from)
        {
            const auto d = from.find ("metadata");
            if (d == from.end()) return;
            const std::pair<const char*, std::optional<double>*> fields[] { { "loudness", &out.loudness }, { "input_level_dbu", &out.inputDbu }, { "output_level_dbu", &out.outputDbu } };
            for (const auto& [key, value] : fields)
                if (const auto v = d->find (key); v != d->end()) *value = v->get<double>();
        };
        read (model);
        if (kind == "SlimmableContainer")
        {
            const json& all = model["config"]["submodels"];
            read (all[std::min ((size_t) size, all.size() - 1)]["model"]);
        }
        return out;
    }
};

std::shared_ptr<const Capture> readCapture (const std::string& path)
{
    std::error_code ec;
    const auto file = toPath (path);
    if (! std::filesystem::is_regular_file (file, ec)) throw Damaged ("The file does not exist.");
    if (std::filesystem::file_size (file, ec) > (1u << 29)) throw Damaged ("The file is too large for a capture.");
    std::ifstream in (file, std::ios::binary);
    if (! in) throw Damaged ("The file cannot be opened.");

    auto c = std::make_shared<Capture>();
    c->name = fileName (path);
    c->model = json::parse (in, nullptr, false);
    if (c->model.is_discarded()) throw Damaged ("This is not a capture, or the file is incomplete.");
    c->weights = checkModel (c->model);
    c->kind = c->model["architecture"] == kQuietConvNet ? "ConvNet" : c->model["architecture"].get<std::string>();
    if (const double r = nam::get_sample_rate_from_nam_file (c->model); r > 0.0) c->rate = r;
    return c;
}

// --- a capture ready to play -----------------------------------------------------------

// Which of a capture's sizes belongs to a position 0 .. 1.
int sizeIndex (const std::vector<double>& steps, double position)
{
    return (int) std::count_if (steps.begin(), steps.end(), [position] (double s) { return s <= position; });
}

class Player
{
public:
    // Everything slow happens here: building, warming up, one trial run.
    Player (const Capture& c, double hostRate, double size, bool trial)
    {
        model_ = nam::get_dsp (c.model, nam::DspLoadOptions { false });
        if (model_->NumInputChannels() != 1 || model_->NumOutputChannels() != 1)
            throw Damaged ("Only captures with one input and one output can be used. This one has " + std::to_string (model_->NumInputChannels()) + " and " + std::to_string (model_->NumOutputChannels()) + ".");
        // Linear models adapt to any rate by themselves.
        const double rate = model_->SupportsArbitrarySampleRate() ? hostRate : c.rate;
        bridge_.prepare (hostRate, rate, kChunk);
        const int frames = bridge_.maxInner();
        model_->SetPrewarmOnReset (false);
        model_->Reset (rate, frames);
        if (auto* sizes = dynamic_cast<nam::SlimmableModel*> (model_.get()))
        {
            steps_ = sizes->GetSlimmableSizeBreakpoints();
            try
            {
                sizes->SetSlimmableSize (size);
                run (0.0, 1); // the new size is only taken over, and the old one freed, by the next call
            }
            catch (const std::exception&) { steps_.clear(); } // some layouts cannot be made smaller: they play at full size
        }
        model_->SetPrewarmOnReset (true);
        model_->Reset (rate, frames);
        if (! trial) return;

        std::vector<NAM_SAMPLE> in ((size_t) frames), out ((size_t) frames);
        dsp::Noise noise;
        for (int i = 0; i < 4096; i += frames)
        {
            for (auto& x : in) x = (NAM_SAMPLE) (0.5 * noise.next());
            NAM_SAMPLE* a = in.data(); NAM_SAMPLE* b = out.data();
            model_->process (&a, &b, frames);
            for (auto y : out) if (! std::isfinite (y) || std::abs (y) > 1.0e6) throw Damaged ("The capture is damaged: it produces invalid numbers.");
        }
        model_->Reset (rate, frames);
    }

    void process (NAM_SAMPLE* in, NAM_SAMPLE* out, int n) noexcept
    {
        bridge_.process (in, out, n, [this] (const NAM_SAMPLE* a, NAM_SAMPLE* b, int frames)
        {
            NAM_SAMPLE* x = const_cast<NAM_SAMPLE*> (a); // the library does not write to its input
            model_->process (&x, &b, frames);
        });
    }

    int latency() const noexcept { return bridge_.latency(); }
    const std::vector<double>& steps() const noexcept { return steps_; }

private:
    void run (double value, int n)
    {
        std::vector<NAM_SAMPLE> in ((size_t) n, (NAM_SAMPLE) value), out ((size_t) n);
        NAM_SAMPLE* a = in.data(); NAM_SAMPLE* b = out.data();
        model_->process (&a, &b, n);
    }

    std::unique_ptr<nam::DSP> model_;
    RateBridge<NAM_SAMPLE> bridge_;
    std::vector<double> steps_;
};

// The unit that is swapped: one player for each side and the capture's own levels.
// Without players the block is a clean stage.
struct Rack
{
    std::unique_ptr<Player> side[2];
    double inputDb = 0.0;                      // so that the capture sees the voltage it was made with
    double loudnessDb = 0.0, voltageDb = 0.0;  // after it: same loudness, or true voltage
    int latency = 0;
    bool used = false;                         // audio thread: no longer in its initial state
    bool playing() const noexcept { return side[0] != nullptr; }
};

std::string number (double v, const char* format) { char text[32]; std::snprintf (text, sizeof text, format, v); return text; }

class NamBlock : public FileEffect
{
public:
    enum Param { input, gate, bass, middle, treble, output, release, calibrate, match, size, channels, numParams };
    static constexpr float kGateOff = -100.0f;

    NamBlock() { active_ = std::make_unique<Rack>(); }
    ~NamBlock() override { delete spare_.load(); }

    void prepare (double sampleRate, int) override
    {
        fs_ = sampleRate;
        swap_.clear();
        delete spare_.exchange (nullptr);
        const double wanted = wantedSize();
        try { active_ = build (fs_, wanted, false); spare_.store (capture_ ? build (fs_, wanted, false).release() : nullptr); }
        catch (const std::exception&) { active_ = std::make_unique<Rack>(); } // it was fine at another rate; stay silent about it and pass the signal on
        report (*active_);

        for (auto* s : { &in_, &out_, &match_ }) s->prepare (fs_, 10.0);
        for (auto& s : tone_) s.prepare (fs_ / kControlInterval, 15.0);
        fade_.prepare (fs_, 8.0);
        mono_.prepare (fs_, 10.0);
        split_.prepare (fs_, 15.0);
        holdLength_ = (int) (0.5 * fs_);
        gateHold_ = (int) (0.03 * fs_);
        gateAttack_ = 1.0 - std::exp (-1000.0 / (0.7 * fs_));
        level_.prepare (fs_); level_.set (0.1, 12.0);
        for (int i = 0; i < numParams; ++i) apply (i);
        reset();
    }

    void reset() noexcept override
    {
        // The state inside a capture cannot be cleared here without a long computation or
        // allocation. A second, warmed-up rack is kept for that and replaced later.
        if (swap_.canRetire())
        {
            Rack* next = swap_.take();
            if (next == nullptr && active_->used) next = spare_.exchange (nullptr, std::memory_order_acq_rel);
            if (next != nullptr) { swap_.retire (active_.release()); active_.reset (next); }
        }
        fade_.snap (true); silence_ = 0;
        takeLevels();
        for (auto* s : { &in_, &out_, &match_ }) s->snap (s->target());
        for (auto& s : tone_) s.snap (s.target());
        design();
        for (auto& e : eq_) for (auto& b : e) b.reset();
        level_.reset(); gateGain_ = openGate_ ? 1.0 : 0.0; gateWait_ = 0;
        mono_.snap (mono_.rising());
        restartSides();
        counter_ = 0;
        started_ = false;
    }

    void setParameter (int index, float value) noexcept override
    {
        if (index < 0 || index >= numParams || ! std::isfinite (value)) return;
        if (index == size) { size_.store (value, std::memory_order_relaxed); return; }
        values_[(size_t) index] = value;
        apply (index);
    }

    void process (Block& b) noexcept override
    {
        const FlushTiny guard;
        for (int done = 0; done < b.numSamples;)
        {
            int n = std::min (kChunk, b.numSamples - done);
            if (! started_) { if (swap_.waiting()) reset(); started_ = true; } // nothing was heard yet that would have to be faded out
            changeRack (n);
            float* l = b.left + done; float* r = b.right + done;
            for (int i = 0; i < n; ++i)
            {
                double x = clean (l[i]), y = clean (r[i]);
                follow (std::max (std::abs (x), std::abs (y)), i);
                if (const double m = mono_.next(); m > 0.0) { const double mid = 0.5 * (x + y); x += m * (mid - x); y += m * (mid - y); if (m >= 1.0) y = x; }
                const double g = in_.next();
                x_[0][i] = (NAM_SAMPLE) (x * g); x_[1][i] = (NAM_SAMPLE) (y * g);
            }
            play (n);
            for (int i = 0; i < n; ++i)
            {
                if (--counter_ <= 0) { counter_ = kControlInterval; control(); }
                double fade = 1.0;
                if (silence_ > 0) { --silence_; fade = 0.0; } else if (! fade_.done() || ! fade_.rising()) fade = Ramp::smooth (fade_.next());
                const double before = match_.next() * gateCurve_[i] * fade, after = out_.next();
                double x = (double) y_[0][i] * before, y = (double) y_[1][i] * before;
                for (auto& e : eq_) { x = e[0].process (x); y = e[1].process (y); }
                l[i] = (float) (x * after); r[i] = (float) (y * after);
            }
            done += n;
        }
        gateReadout_.store ((float) dsp::gainToDb (std::max (gateGain_, 1.0e-5)), std::memory_order_relaxed);
    }

    int latencySamples() const noexcept override { return latency_.load (std::memory_order_relaxed); }

    bool loadResource (const std::string& path, std::string& error) override
    {
        const auto fail = [&, capture = capture_, steps = steps_, built = builtSize_] (const std::string& why)
        {
            capture_ = capture; steps_ = steps; builtSize_ = built;
            error = fileName (path) + ": " + why;
            return false;
        };
        try
        {
            capture_ = path.empty() ? nullptr : readCapture (path);
            const double rate = fs_ > 0.0 ? fs_ : 48000.0; // not prepared yet: only find out whether it works
            const double wanted = wantedSize();
            auto next = build (rate, wanted, true);
            if (fs_ <= 0.0) return true;
            std::unique_ptr<Rack> spare = capture_ ? build (rate, wanted, false) : nullptr;
            report (*next);
            delete spare_.exchange (nullptr, std::memory_order_acq_rel);
            swap_.reclaim();
            swap_.publish (std::move (next));
            spare_.store (spare.release(), std::memory_order_release);
            return true;
        }
        catch (const std::bad_alloc&)   { return fail ("There is not enough memory for this capture."); }
        catch (const Damaged& e)        { return fail (e.what()); }
        catch (const std::exception& e) { return fail (std::string ("The capture cannot be used: ") + e.what()); }
    }

    // Also the place where slow work is done that the audio thread has asked for.
    void collectGarbage() override
    {
        swap_.reclaim();
        if (! capture_ || fs_ <= 0.0) return;
        const double wanted = wantedSize();
        try
        {
            if (sizeIndex (steps_, wanted) != builtSize_)
            {
                auto next = build (fs_, wanted, true);
                delete spare_.exchange (nullptr, std::memory_order_acq_rel);
                report (*next);
                swap_.publish (std::move (next));
            }
            if (spare_.load (std::memory_order_acquire) == nullptr) spare_.store (build (fs_, wanted, false).release(), std::memory_order_release);
        }
        catch (const std::exception&) {} // out of memory: what plays goes on playing
    }

    std::string describeResource() const override
    {
        if (! capture_) return {};
        const auto& c = *capture_; const auto v = c.levels (builtSize_);
        std::string text = c.name + ", " + c.kind + ", " + std::to_string (c.weights) + " weights, " + number (c.rate / 1000.0, "%g kHz");
        if (! steps_.empty()) text += ", size " + std::to_string (builtSize_ + 1) + " of " + std::to_string (steps_.size() + 1);
        text += v.inputDbu ? ", full scale " + number (*v.inputDbu, "%.1f dBu") : ", input level unknown";
        text += v.loudness ? ", loudness " + number (*v.loudness, "%.1f dB") : ", loudness unknown";
        return text;
    }

    int numReadouts() const noexcept override { return 4; }
    const char* readoutName (int i) const noexcept override
    {
        static constexpr const char* names[] { "Gate, dB", "Input calibration, dB", "Loudness match, dB", "Size of the capture" };
        return i >= 0 && i < 4 ? names[i] : "";
    }
    float readout (int i) const noexcept override { return i == 0 ? gateReadout_.load (std::memory_order_relaxed) : (i > 0 && i < 4 ? readouts_[(size_t) i].load (std::memory_order_relaxed) : 0.0f); }

private:
    // --- control thread ---
    double wantedSize() const noexcept { return std::clamp ((double) size_.load (std::memory_order_relaxed) / 100.0, 0.0, 1.0); }

    std::unique_ptr<Rack> build (double rate, double wanted, bool trial)
    {
        auto rack = std::make_unique<Rack>();
        if (! capture_) { steps_.clear(); builtSize_ = 0; return rack; }
        for (auto& p : rack->side) { p = std::make_unique<Player> (*capture_, rate, wanted, trial); trial = false; }
        steps_ = rack->side[0]->steps();
        builtSize_ = sizeIndex (steps_, wanted);
        rack->latency = rack->side[0]->latency();
        const auto v = capture_->levels (builtSize_);
        const double ours = fullScaleDbu();
        // Full scale stands for `ours` here and for the capture's input level inside it.
        if (v.inputDbu)  rack->inputDb = ours - *v.inputDbu;
        if (v.outputDbu) rack->voltageDb = *v.outputDbu - ours;
        if (v.loudness)  rack->loudnessDb = kCommonLoudness - *v.loudness;
        return rack;
    }

    void report (const Rack& r) noexcept
    {
        latency_.store (r.latency, std::memory_order_relaxed);
        readouts_[1].store ((float) r.inputDb, std::memory_order_relaxed);
        readouts_[2].store ((float) r.loudnessDb, std::memory_order_relaxed);
        readouts_[3].store ((float) (builtSize_ + 1), std::memory_order_relaxed);
    }

    // --- audio thread ---
    void apply (int index) noexcept
    {
        switch (index)
        {
            case input: case calibrate: case match: takeLevels(); break;
            case output: out_.set (dsp::dbToGain (values_[output])); break;
            case bass: case middle: case treble: tone_[(size_t) (index - bass)].set (std::clamp (values_[(size_t) index], -24.0f, 24.0f)); break;
            case gate:
                openGate_ = values_[gate] <= kGateOff;
                gateOpen_ = dsp::dbToGain (values_[gate]); gateClose_ = 0.63 * gateOpen_; // 4 dB apart, so that a decaying note does not flutter
                break;
            case release: gateRelease_ = 1.0 - std::exp (-1000.0 / (std::max (1.0, (double) values_[release]) * fs_)); break;
            case channels: mono_.set (values_[channels] >= 0.5f); break;
            default: break;
        }
    }

    void takeLevels() noexcept
    {
        const Rack& r = *active_;
        in_.set (dsp::dbToGain (values_[input] + (values_[calibrate] >= 0.5f ? r.inputDb : 0.0)));
        const int how = (int) std::lround (values_[match]);
        match_.set (dsp::dbToGain (how == 1 ? r.loudnessDb : (how == 2 ? r.voltageDb : 0.0)));
    }

    // Two captures never run at once: the budget of a small machine may not allow it.
    // The old one fades out, the new one gets a moment to settle and fades in.
    void changeRack (int& n) noexcept
    {
        if (fade_.rising() && fade_.done() && silence_ == 0 && swap_.waiting() && swap_.canRetire()) fade_.set (false);
        if (fade_.rising()) return;
        if (! fade_.done()) { n = std::min (n, std::max (1, fade_.samplesLeft())); return; }
        if (auto* next = swap_.take())
        {
            swap_.retire (active_.release()); active_.reset (next);
            takeLevels();
            in_.snap (in_.target()); match_.snap (match_.target());
            silence_ = next->latency + (int) (0.004 * fs_);
            restartSides();
        }
        fade_.set (true);
    }

    void restartSides() noexcept { hold_ = 0; split_.snap (false); sideReady_ = true; }

    // Peak follower on the plain input. The gate acts behind the capture, where the noise is.
    void follow (double level, int i) noexcept
    {
        if (openGate_) { gateGain_ += gateAttack_ * (1.0 - gateGain_); if (gateGain_ > 0.99999) gateGain_ = 1.0; gateCurve_[i] = gateGain_; return; }
        const double e = level_.process (level);
        if (e >= gateOpen_) gateWait_ = gateHold_;
        else if (e < gateClose_) { if (gateWait_ > 0) --gateWait_; }
        else if (gateWait_ > 0) gateWait_ = gateHold_; // between the two: stays as it is
        gateGain_ += gateWait_ > 0 ? gateAttack_ * (1.0 - gateGain_) : -gateRelease_ * gateGain_;
        if (gateGain_ < 1.0e-6) gateGain_ = 0.0;
        gateCurve_[i] = gateGain_;
    }

    // x_ to y_. The second player only runs while the sides really differ and for a while
    // after. It joins with a short fade, because its past is not that of the signal, unless
    // it is new and has missed nothing but silence.
    void play (int n) noexcept
    {
        if (! active_->playing())
        {
            for (int s = 0; s < 2; ++s) std::copy_n (x_[s], n, y_[s]);
            return;
        }
        active_->used = true;
        for (int at = 0; at < n;)
        {
            // Find the stretch in which the answer to "is it stereo?" does not change, so
            // that the result does not depend on how the host cuts the signal into blocks.
            int same = 0;
            while (at + same < n && x_[0][at + same] == x_[1][at + same]) ++same;
            int m;
            if (same == 0)
            {
                m = 1; while (at + m < n && x_[0][at + m] != x_[1][at + m]) ++m;
                if (sideReady_) split_.snap (true);
                sideReady_ = false; hold_ = holdLength_;
                split_.set (true);
            }
            else if (hold_ > 0) { m = std::min (same, hold_); hold_ -= m; }
            else
            {
                m = same; split_.set (false);
                if (split_.value() > 0.0) m = std::min (m, std::max (1, split_.samplesLeft()));
                for (int i = at; i < at + m && sideReady_; ++i) sideReady_ = x_[0][i] == 0;
            }

            active_->side[0]->process (x_[0] + at, y_[0] + at, m);
            if (split_.value() > 0.0 || split_.rising())
            {
                active_->side[1]->process (x_[1] + at, y_[1] + at, m);
                for (int i = at; i < at + m; ++i) if (const double g = split_.next(); g < 1.0) y_[1][i] = (NAM_SAMPLE) (y_[0][i] + g * (y_[1][i] - y_[0][i]));
            }
            else std::copy_n (y_[0] + at, m, y_[1] + at);
            at += m;
        }
        // A recursive model that has run away does not come back by itself.
        bool good = true;
        for (int i = 0; i < n; ++i) good = good && std::abs (y_[0][i]) < 1.0e6 && std::abs (y_[1][i]) < 1.0e6;
        if (! good)
        {
            for (auto& y : y_) std::fill_n (y, n, NAM_SAMPLE (0));
            if (swap_.canRetire())
                if (auto* next = spare_.exchange (nullptr, std::memory_order_acq_rel)) { swap_.retire (active_.release()); active_.reset (next); restartSides(); }
        }
    }

    void control() noexcept
    {
        bool moved = false;
        for (auto& s : tone_) if (s.moving()) { s.next(); moved = true; }
        if (moved) design();
    }
    void design() noexcept
    {
        for (int s = 0; s < 2; ++s)
        {
            eq_[0][s].lowShelf (fs_, 130.0, 0.6, tone_[0].value());
            eq_[1][s].peak (fs_, 620.0, 0.7, tone_[1].value());
            eq_[2][s].highShelf (fs_, 2400.0, 0.6, tone_[2].value());
        }
    }

    // control thread
    std::shared_ptr<const Capture> capture_;
    std::vector<double> steps_;
    int builtSize_ = 0;
    double fs_ = 0.0;

    // shared
    Swap<Rack> swap_;
    std::atomic<Rack*> spare_ { nullptr };
    std::atomic<int> latency_ { 0 };
    std::atomic<float> size_ { 100.0f }, gateReadout_ { 0.0f };
    std::array<std::atomic<float>, 4> readouts_ {};

    // audio thread
    std::array<float, numParams> values_ { 0.0f, kGateOff, 0.0f, 0.0f, 0.0f, 0.0f, 120.0f, 1.0f, 1.0f, 100.0f, 0.0f };
    std::unique_ptr<Rack> active_; // never null
    Smoother in_, out_, match_;
    std::array<Smoother, 3> tone_;
    dsp::Biquad eq_[3][2];
    Ramp fade_, mono_, split_;
    int silence_ = 0, hold_ = 0, holdLength_ = 1, counter_ = 0;
    bool started_ = false, sideReady_ = true; // sideReady_: the second player has not missed anything
    dsp::Envelope level_;
    bool openGate_ = true;
    double gateOpen_ = 0.0, gateClose_ = 0.0, gateGain_ = 1.0, gateAttack_ = 1.0, gateRelease_ = 1.0;
    int gateWait_ = 0, gateHold_ = 1;
    double gateCurve_[kChunk] {};
    NAM_SAMPLE x_[2][kChunk] {}, y_[2][kChunk] {};
};
} // namespace

void registerNamBlock (Registry& r)
{
    installParts();
    EffectInfo i;
    i.id = "file.capture";
    i.name = "Twin Portrait";
    i.category = "Amp";
    i.method = Method::behavioural;
    i.note = "Plays a neural capture (.nam) of an amplifier or pedal. With Calibrate on, the capture sees the voltage it was made with, "
             "if the file says which. Level match brings captures to the same loudness, or to the voltage the real device puts out. "
             "The gate listens to the input and acts behind the capture; at the lower end of its travel it is off. "
             "Size chooses between the versions some captures contain: smaller ones need less computing. "
             "A capture made at another sample rate is converted, which adds about a millisecond.";
    i.params = {
        { "input",     "Input",       Unit::decibel,      -24.0f, 24.0f, 0.0f },
        { "gate",      "Gate",        Unit::decibel,      NamBlock::kGateOff, -20.0f, NamBlock::kGateOff },
        { "bass",      "Bass",        Unit::decibel,      -12.0f, 12.0f, 0.0f },
        { "middle",    "Middle",      Unit::decibel,      -12.0f, 12.0f, 0.0f },
        { "treble",    "Treble",      Unit::decibel,      -12.0f, 12.0f, 0.0f },
        { "output",    "Output",      Unit::decibel,      -36.0f, 12.0f, 0.0f },
        { "release",   "Gate release", Unit::milliseconds, 10.0f, 1000.0f, 120.0f, 0.4f },
        { "calibrate", "Calibrate",   Unit::onOff,        0.0f, 1.0f, 1.0f },
        { "match",     "Level match", Unit::choice,       0.0f, 2.0f, 1.0f, 1.0f, { "Off", "Loudness", "Voltage" } },
        { "size",      "Size",        Unit::percent,      0.0f, 100.0f, 100.0f },
        { "channels",  "Channels",    Unit::choice,       0.0f, 1.0f, 0.0f, 1.0f, { "Stereo", "Mono" } },
    };
    r.add ({ i, [] { return std::make_unique<NamBlock>(); } });
}

void registerFileBlocks (Registry& r)
{
    registerNamBlock (r);
    registerIrBlock (r);
}
} // namespace mr
