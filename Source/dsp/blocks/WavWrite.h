#pragma once
// Writes a recording as a WAV of 32-bit float: beside the place first, then renamed, so that a file is whole or not there.
// Control thread only.
#include "FileSupport.h"
#include "WavFile.h"

#include <fstream>

namespace mr::file
{
inline bool writeWav (const std::filesystem::path& path, const std::vector<std::vector<float>>& channels, double rate, std::string& error)
{
    if (channels.empty() || channels.front().empty()) { error = "There is nothing to write."; return false; }
    std::error_code failed; std::filesystem::create_directories (path.parent_path(), failed); auto beside = path; beside += ".part";
    {
        std::ofstream f (beside, std::ios::binary); if (! f) { error = "The folder cannot be written to."; return false; }
        const auto u32 = [&f] (uint32_t v) { const char b[4] { (char) (v & 255), (char) (v >> 8 & 255), (char) (v >> 16 & 255), (char) (v >> 24 & 255) }; f.write (b, 4); }; const auto u16 = [&f] (uint32_t v) { const char b[2] { (char) (v & 255), (char) (v >> 8 & 255) }; f.write (b, 2); };
        const auto w = (uint32_t) channels.size(), n = (uint32_t) channels.front().size(), r = (uint32_t) std::lround (rate), bytes = n * w * 4;
        f.write ("RIFF", 4); u32 (36 + bytes); f.write ("WAVEfmt ", 8); u32 (16); u16 (3); u16 (w); u32 (r); u32 (r * w * 4); u16 (w * 4); u16 (32); f.write ("data", 4); u32 (bytes);
        std::vector<float> all ((size_t) n * w); for (size_t c = 0; c < channels.size(); ++c) for (size_t i = 0; i < n && i < channels[c].size(); ++i) all[i * w + c] = channels[c][i];
        f.write ((const char*) all.data(), (std::streamsize) (all.size() * 4)); f.flush();
        if (! f) { f.close(); std::filesystem::remove (beside, failed); error = "The disk did not take the recording."; return false; }
    }
    std::filesystem::rename (beside, path, failed); if (failed) { std::error_code ignored; std::filesystem::remove (beside, ignored); error = "The recording could not be put in its place."; return false; }
    return true;
}
} // namespace mr::file
