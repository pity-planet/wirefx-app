// Checks how the library was built: every kind of NAM model reaches a program
// that only links rig_dsp, the compiler settings leave NaN checks alone, and the
// catalogue holds what the families register.
#include "../Source/dsp/Catalog.h"
#include "bench/TestFiles.h"

#include <NAM/get_dsp.h>
#include <NAM/model_config.h>
#include <NAM/version.h>

#include <cstdio>
#include <limits>
#include <set>

namespace
{
int failed = 0, total = 0;
void between (const char* name, double got, double lo, double hi)
{
    const bool ok = got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-58s %-12.6g range %.6g .. %.6g\n", ok ? "ok  " : "FAIL", name, got, lo, hi);
}
void yes (const std::string& name, bool ok) { between (name.c_str(), ok ? 1 : 0, 1, 1); }

std::vector<double> play (nam::DSP& model, std::vector<double> in)
{
    std::vector<double> out (in.size());
    double* i[1] { in.data() }; double* o[1] { out.data() };
    model.process (i, o, (int) in.size());
    return out;
}

// One hidden unit, worked out by hand below.
nlohmann::json smallLstm()
{
    nlohmann::json j;
    j["version"] = "0.5.4"; j["architecture"] = "LSTM"; j["sample_rate"] = 48000;
    j["config"] = { { "num_layers", 1 }, { "input_size", 1 }, { "hidden_size", 1 } };
    j["weights"] = { 0.5, 0.1,  -0.3, 0.2,  0.8, -0.4,  0.6, 0.3,   0.1, 0.2, 0.3, 0.4,   0.0, 0.0,   1.5, 0.05 };
    return j;
}
} // namespace

int main()
{
    std::printf ("Neural Amp Modeler %d.%d.%d\n", NEURAL_AMP_MODELER_DSP_VERSION_MAJOR, NEURAL_AMP_MODELER_DSP_VERSION_MINOR, NEURAL_AMP_MODELER_DSP_VERSION_PATCH);
    for (const char* kind : { "Linear", "ConvNet", "LSTM", "WaveNet", "SlimmableContainer", "Sequential" })
        yes (std::string ("model type is registered: ") + kind, nam::ConfigParserRegistry::instance().has (kind));
    {
        const mr::bench::TestFiles files;
        auto model = nam::get_dsp (std::filesystem::path (files.nam()));
        model->Reset (48000.0, 64);
        std::vector<double> in (64, 0.0); in[0] = 1.0;
        const auto out = play (*model, in);
        double worst = 0.0;
        const double want[4] { 0.6, 0.25, 0.1, 0.05 };
        for (size_t n = 0; n < 4; ++n) worst = std::max (worst, std::abs (out[n] - want[n]));
        between ("filter model, impulse response error", worst, 0, 1.0e-6);
        yes ("  with its level metadata", model->HasLoudness() && model->HasInputLevel() && model->HasOutputLevel());
        model = nam::get_dsp (std::filesystem::path (files.wav()));
        between ("impulse response file as a model, sample rate", model->GetExpectedSampleRate(), 48000, 48000);
    }
    {
        auto model = nam::get_dsp (smallLstm());
        model->Reset (48000.0, 8); // runs silence through it until it has settled
        double h = 0.0, c = 0.0, worst = 0.0;
        const auto sigmoid = [] (double x) { return 1.0 / (1.0 + std::exp (-x)); };
        const auto step = [&] (double x)
        {
            const double i = sigmoid (0.5 * x + 0.1 * h + 0.1), f = sigmoid (-0.3 * x + 0.2 * h + 0.2), g = std::tanh (0.8 * x - 0.4 * h + 0.3), o = sigmoid (0.6 * x + 0.3 * h + 0.4);
            c = f * c + i * g; h = o * std::tanh (c);
            return 1.5 * h + 0.05;
        };
        for (int n = 0; n < 24000; ++n) step (0.0);
        const std::vector<double> in { 0.5, -0.25, 1.0, 0.0, -1.0, 0.3, 0.3, 0.0 };
        const auto out = play (*model, in);
        for (size_t n = 0; n < in.size(); ++n) worst = std::max (worst, std::abs (out[n] - step (in[n])));
        between ("recurrent model against the same sums by hand", worst, 0, 2.0e-6);
    }
    {
        volatile double zero = 0.0;
        const double nan = zero / zero, inf = 1.0 / zero;
        yes ("std::isfinite notices NaN and infinity", ! std::isfinite (nan) && ! std::isfinite (inf) && std::isfinite (1.0 + zero));
        yes ("NaN is not equal to itself", nan != nan && ! (nan < 1.0) && ! (nan >= 1.0));
        volatile float tiny = std::numeric_limits<float>::min();
        yes ("subnormal numbers exist until flush-to-zero is on", tiny * 0.5f > 0.0f);
        const mr::bench::FlushToZero on (true);
        yes ("  and vanish after that", tiny * 0.5f == 0.0f);
    }
    {
        mr::Registry all; mr::registerAll (all);
        size_t sum = 0; std::set<std::string> ids;
        for (const auto& family : mr::effectFamilies())
        {
            mr::Registry own; family.add (own);
            std::printf ("      %-14s %d effects\n", family.name, (int) own.all().size());
            sum += own.all().size();
            for (const auto& d : own.all()) ids.insert (d->info.id);
        }
        between ("effects in the catalogue against the families' sum", (double) all.all().size(), (double) sum, (double) sum);
        between ("different ids", (double) ids.size(), (double) sum, (double) sum);
    }
    std::printf ("\n%d checks, %d failed\n", total, failed);
    return failed ? 1 : 0;
}
