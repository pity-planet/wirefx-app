#pragma once
// Small files for blocks that play one: two impulse responses and a NAM model.
// All are made up here, and about as loud as no effect at all.

#include "Measure.h"

#include <filesystem>
#include <fstream>

namespace mr::bench
{
class TestFiles
{
public:
    TestFiles()
    {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        folder_ = std::filesystem::temp_directory_path() / ("modular-rig-bench-" + std::to_string (stamp));
        std::filesystem::create_directories (folder_);
        writeWav (folder_ / "impulse.wav", 0x1B5u, 3500.0, 160.0);
        writeWav (folder_ / "second.wav", 0x2C7u, 1500.0, 90.0);
        writeNam (folder_ / "model.nam");
    }
    ~TestFiles()
    {
        // Only what this object wrote.
        std::error_code ignored;
        for (const char* name : { "impulse.wav", "second.wav", "model.nam" }) std::filesystem::remove (folder_ / name, ignored);
        std::filesystem::remove (folder_, ignored);
    }
    TestFiles (const TestFiles&) = delete;
    TestFiles& operator= (const TestFiles&) = delete;

    std::string wav() const { return utf8 (folder_ / "impulse.wav"); }
    std::string twoWavs() const { return wav() + '\n' + utf8 (folder_ / "second.wav"); } // how the impulse block names a pair
    std::string nam() const { return utf8 (folder_ / "model.nam"); }

    // What this effect accepts: "nam", "two wavs", "wav", or nothing. In this order,
    // because NAM's own loader takes an impulse response as well.
    std::string choose (const EffectDef& def, Setup& setup) const
    {
        for (const auto& [kind, path] : { std::pair<std::string, std::string> { "nam", nam() }, { "two wavs", twoWavs() }, { "wav", wav() } })
        {
            const auto fx = def.create();
            if (fx == nullptr) return {};
            fx->prepare (48000.0, 64);
            std::string error;
            if (fx->loadResource (path, error)) { setup.resource = path; return kind; }
        }
        return {};
    }

private:
    static std::string utf8 (const std::filesystem::path& path) { const auto s = path.u8string(); return { s.begin(), s.end() }; }

    // 48 kHz, 16 bit, mono: a dull, quickly decaying noise with unit energy.
    static void writeWav (const std::filesystem::path& path, uint32_t seed, double toneHz, double decay)
    {
        constexpr int n = 2048;
        std::vector<double> h ((size_t) n);
        dsp::Noise noise (seed);
        dsp::OnePole tone;
        tone.set (48000.0, toneHz);
        double energy = 0.0;
        for (int i = 0; i < n; ++i) { h[(size_t) i] = tone.low (i == 0 ? 4.0 : noise.next()) * std::exp (-i / decay); energy += h[(size_t) i] * h[(size_t) i]; }

        std::ofstream file (path, std::ios::binary);
        const auto number = [&file] (uint32_t value, int bytes) { for (int i = 0; i < bytes; ++i) file.put ((char) (value >> (8 * i) & 0xFFu)); };
        file << "RIFF"; number (36 + 2 * n, 4);
        file << "WAVEfmt "; number (16, 4); number (1, 2); number (1, 2); number (48000, 4); number (96000, 4); number (2, 2); number (16, 2);
        file << "data"; number (2 * n, 4);
        for (double v : h) number ((uint32_t) (int32_t) std::lround (std::clamp (v / std::sqrt (energy), -1.0, 1.0) * 32767.0), 2);
    }

    // Two short filters as the small and the large version of one capture. The levels
    // in the metadata are a little off the usual ones, so that matching them shows.
    static void writeNam (const std::filesystem::path& path)
    {
        const auto filter = [] (const char* weights) { return std::string (R"({"version": "0.5.4", "architecture": "Linear", "config": {"receptive_field": 4, "bias": false}, "weights": [)") + weights + R"(], "sample_rate": 48000})"; };
        std::ofstream file (path);
        file << R"({"version": "0.7.0", "architecture": "SlimmableContainer", "config": {"submodels": [{"max_value": 0.5, "model": )" << filter ("0.4, 0.3, 0.2, 0.1")
             << R"(}, {"max_value": 1.0, "model": )" << filter ("0.6, 0.25, 0.1, 0.05")
             << R"(}]}, "weights": [], "sample_rate": 48000, "metadata": {"loudness": -16.0, "input_level_dbu": 10.0, "output_level_dbu": 15.0}})";
    }

    std::filesystem::path folder_;
};
} // namespace mr::bench
