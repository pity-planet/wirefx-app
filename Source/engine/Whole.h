#pragma once
// Effects that do not give the same bits when a block of samples comes to them in small pieces: they look at their dials or turn their wave once for each block,
// or add up in another order. A row plays them in one go (Engine.cpp, relay). Which ones these are is measured by Tests/PiecesTest.cpp, which fails when one is missing here.
#include <string>
#include <string_view>

namespace mr::engine
{
inline bool wants_whole (const std::string& id) noexcept
{
    const std::string_view s (id); for (const std::string_view kind : { "modulation.", "cab.", "file." }) if (s.starts_with (kind)) return true; for (const std::string_view one : { "drive.delta", "reverb.back-bloom", "reverb.worn-and-whole", "reverb.noise-wall" }) if (s == one) return true; return false;
}
} // namespace mr::engine
