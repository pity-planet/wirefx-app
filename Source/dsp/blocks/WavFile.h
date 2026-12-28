#pragma once
// Reads RIFF/WAVE: integer PCM of 8, 16, 24 and 32 bits, float of 32 and 64 bits,
// plain or in the extensible format, also RF64. Control thread only.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace mr::file
{
struct Recording
{
    int sampleRate = 0;
    std::vector<std::vector<float>> channels; // full scale is 1
    bool shortened = false;                   // the file is longer than asked for
    size_t length() const noexcept { return channels.empty() ? 0 : channels.front().size(); }
};

namespace wav
{
inline uint32_t u32 (const uint8_t* p) noexcept { return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24; }
inline uint32_t u16 (const uint8_t* p) noexcept { return (uint32_t) p[0] | (uint32_t) p[1] << 8; }
inline uint64_t u64 (const uint8_t* p) noexcept { return (uint64_t) u32 (p) | (uint64_t) u32 (p + 4) << 32; }

struct Format { uint32_t tag = 0, channels = 0, rate = 0, frameBytes = 0, bits = 0; };

inline float sample (const uint8_t* p, const Format& f) noexcept
{
    if (f.tag == 3)
    {
        if (f.bits == 32) { const uint32_t v = u32 (p); float x; std::memcpy (&x, &v, 4); return x; }
        const uint64_t v = u64 (p); double x; std::memcpy (&x, &v, 8); return (float) x;
    }
    switch (f.bits)
    {
        case 8:  return ((float) p[0] - 128.0f) / 128.0f; // the only unsigned one
        case 16: return (float) (int16_t) u16 (p) / 32768.0f;
        case 24: return (float) ((int32_t) (u16 (p) << 8 | (uint32_t) p[2] << 24) >> 8) / 8388608.0f;
        default: return (float) ((double) (int32_t) u32 (p) / 2147483648.0);
    }
}
} // namespace wav

// At most `maxSeconds` are kept. On failure `error` says what is wrong with the file.
inline bool readWav (const std::filesystem::path& path, double maxSeconds, Recording& out, std::string& error)
{
    using namespace wav;
    const auto fail = [&error] (std::string why) { error = std::move (why); return false; };

    std::error_code ec;
    if (! std::filesystem::is_regular_file (path, ec)) return fail ("The file does not exist.");
    std::ifstream in (path, std::ios::binary);
    if (! in) return fail ("The file cannot be opened.");
    const uint64_t size = std::filesystem::file_size (path, ec);
    if (ec) return fail ("The file cannot be read.");

    std::array<uint8_t, 12> top {};
    in.read ((char*) top.data(), (std::streamsize) top.size());
    const bool big = std::memcmp (top.data(), "RF64", 4) == 0 || std::memcmp (top.data(), "BW64", 4) == 0;
    if (! in || (! big && std::memcmp (top.data(), "RIFF", 4) != 0) || std::memcmp (top.data() + 8, "WAVE", 4) != 0)
        return fail ("This is not a WAV file.");

    Format f;
    bool haveFormat = false;
    uint64_t at = 12, dataAt = 0, dataBytes = 0, bigDataBytes = 0;
    while (at + 8 <= size)
    {
        std::array<uint8_t, 8> head {};
        in.clear(); in.seekg ((std::streamoff) at);
        in.read ((char*) head.data(), 8);
        if (! in) break;
        const uint64_t body = at + 8, left = size - body;
        uint64_t bytes = u32 (head.data() + 4);
        const auto is = [&head] (const char* name) { return std::memcmp (head.data(), name, 4) == 0; };

        if (is ("ds64") && bytes >= 24 && left >= 24)
        {
            std::array<uint8_t, 24> d {};
            in.read ((char*) d.data(), 24);
            bigDataBytes = u64 (d.data() + 8);
        }
        else if (is ("fmt "))
        {
            std::array<uint8_t, 40> d {};
            const auto take = (std::streamsize) std::min<uint64_t> ({ bytes, left, d.size() });
            if (take < 16) return fail ("The WAV header is damaged.");
            in.read ((char*) d.data(), take);
            if (! in) return fail ("The WAV header is damaged.");
            f = { u16 (d.data()), u16 (d.data() + 2), u32 (d.data() + 4), u16 (d.data() + 12), u16 (d.data() + 14) };
            if (f.tag == 0xFFFE)
            {
                if (take < 40) return fail ("The WAV header is damaged.");
                f.tag = u16 (d.data() + 24); // the sub-format starts with the plain tag
            }
            haveFormat = true;
        }
        else if (is ("data"))
        {
            dataAt = body;
            // Recorders that were cut off leave 0 or the maximum here: take what there is.
            if (big && bytes == 0xFFFFFFFFu) bytes = bigDataBytes;
            dataBytes = bytes == 0 || bytes == 0xFFFFFFFFu ? left : std::min (bytes, left);
            if (haveFormat) break;
        }
        at = body + bytes + (bytes & 1); // chunks are padded to an even length
    }

    if (! haveFormat) return fail ("The WAV header is damaged: it does not describe a format.");
    if (f.tag != 1 && f.tag != 3) return fail ("The WAV file is compressed (format " + std::to_string (f.tag) + "). Only PCM and float are supported.");
    const bool known = f.tag == 1 ? (f.bits == 8 || f.bits == 16 || f.bits == 24 || f.bits == 32) : (f.bits == 32 || f.bits == 64);
    if (! known) return fail ("WAV files with " + std::to_string (f.bits) + " bits per sample are not supported.");
    if (f.channels == 0 || f.frameBytes != f.channels * f.bits / 8) return fail ("The WAV header is damaged: its sizes do not fit together.");
    if (f.rate < 4000 || f.rate > 768000) return fail ("The WAV header is damaged: " + std::to_string (f.rate) + " Hz is not a usable sample rate.");

    uint64_t frames = dataBytes / f.frameBytes;
    if (dataAt == 0 || frames == 0) return fail ("The WAV file contains no audio.");
    const auto most = (uint64_t) std::ceil (maxSeconds * f.rate);
    out = {};
    out.shortened = frames > most;
    frames = std::min (frames, most);

    // Many channels are read too, so that the caller can say what it does not support.
    std::vector<uint8_t> raw ((size_t) (frames * f.frameBytes));
    in.clear(); in.seekg ((std::streamoff) dataAt);
    in.read ((char*) raw.data(), (std::streamsize) raw.size());
    if ((uint64_t) in.gcount() != raw.size()) return fail ("The file cannot be read to the end.");
    out.sampleRate = (int) f.rate;
    out.channels.assign (f.channels, std::vector<float> ((size_t) frames));
    const size_t width = f.bits / 8;
    for (size_t c = 0; c < f.channels; ++c)
        for (size_t i = 0; i < (size_t) frames; ++i)
        {
            const float x = sample (raw.data() + i * f.frameBytes + c * width, f);
            if (! std::isfinite (x)) return fail ("The WAV file is damaged: it contains invalid numbers.");
            out.channels[c][i] = x;
        }
    return true;
}
} // namespace mr::file
