#pragma once
// The two blocks that play a file: neural captures (.nam) and impulse responses (.wav).
//
// Build notes
//   NamBlock.cpp needs NeuralAmpModelerCore 0.6.2. Its .cpp files (NAM/*.cpp and
//   NAM/wavenet/*.cpp) must be part of the final target or an object library, not a
//   static library: each architecture registers itself from a static object that the
//   linker would drop. Include paths: the NAM root, Eigen and the folder that holds
//   json.hpp. Define NAM_ENABLE_A2_FAST for the whole target. Do not define
//   NAM_USE_INLINE_GEMM with MSVC: a standard WaveNet then takes twice the time.

#include "../core/Effect.h"

#include <string>
#include <utility>

namespace mr
{
void registerFileBlocks (Registry&);   // both of the following
void registerNamBlock (Registry&);     // "file.capture"
void registerIrBlock (Registry&);      // "file.impulse"

// What an effect made here can say about its file. For the display: get it with
// dynamic_cast from the Effect. Control thread only.
class FileEffect : public Effect
{
public:
    // One line, empty while no file is loaded.
    virtual std::string describeResource() const = 0;
};

// The impulse block takes one or two files, but a block has a single resource
// string, which is what presets store. Two paths are joined by a line feed, a
// character no file name can hold on Windows and practically none does elsewhere.
//   "a.wav"         one response; a second one loaded earlier is removed
//   "a.wav\nb.wav"  two responses
//   ""              no file: the block passes the signal on
inline std::string joinImpulsePaths (const std::string& first, const std::string& second)
{
    return second.empty() ? first : first + '\n' + second;
}
inline std::pair<std::string, std::string> splitImpulsePaths (const std::string& resource)
{
    const auto at = resource.find ('\n');
    if (at == std::string::npos) return { resource, {} };
    return { resource.substr (0, at), resource.substr (at + 1) };
}
} // namespace mr
