#pragma once
// Another block of the family working inside a composite one: the same circuit, never a
// copy of it.

#include "../../core/Effect.h"
#include "Pedal.h"
#include "register.h"

#include <memory>
#include <string>

namespace mr::drive
{
class Borrowed
{
public:
    // Off the audio thread. False when the family has no such block.
    bool take (const std::string& id)
    {
        static const Registry family = [] { Registry r; registerDrive (r); return r; }();
        def_ = family.find (id);
        if (def_ != nullptr) effect_ = def_->create();
        return def_ != nullptr;
    }
    void prepare (double sampleRate, int block) { effect_->prepare (sampleRate, block); }
    void reset() noexcept                       { effect_->reset(); }
    // How often it samples, for a dry signal that has to arrive at the same time.
    int oversampling() const                    { const auto* p = dynamic_cast<const PedalEffect*> (effect_.get()); return p != nullptr ? p->oversampling() : 4; }
    // Index of a parameter, -1 when there is none.
    int index (const std::string& id) const
    {
        for (size_t i = 0; i < def_->info.params.size(); ++i) if (def_->info.params[i].id == id) return (int) i;
        return -1;
    }
    const ParamSpec& spec (int index) const noexcept { return def_->info.params[(size_t) index]; }
    void set (int index, double value) noexcept { effect_->setParameter (index, (float) value); }
    void set (const std::string& id, double value) { if (const int i = index (id); i >= 0) set (i, value); }
    void process (float* left, float* right, int count) noexcept
    {
        Block b;
        b.left = left; b.right = right; b.numSamples = count;
        effect_->process (b);
    }

private:
    const EffectDef* def_ = nullptr;
    std::unique_ptr<Effect> effect_;
};
} // namespace mr::drive
