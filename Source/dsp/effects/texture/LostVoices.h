#pragma once
// The twelve voices of Lost Property, two to a drawer. Each is a small effect of its own;
// all they share is this interface: one Time dial, or a note in milliseconds.
#include "Parts.h"

#include <memory>

namespace mr::texture::lost
{
constexpr double kTurn = 2.0 * kPi;

class Voice
{
public:
    virtual ~Voice() = default;
    virtual void prepare (double fs) = 0;
    virtual void clear() noexcept = 0;
    virtual void set (double time, double noteMs) noexcept = 0;     // 0..1; 0 ms: no note
    virtual void process (double& l, double& r) noexcept = 0;       // sound in, effect alone out
};
constexpr size_t kVoices = 12;
std::array<std::unique_ptr<Voice>, kVoices> makeVoices (uint32_t seed);
} // namespace mr::texture::lost
