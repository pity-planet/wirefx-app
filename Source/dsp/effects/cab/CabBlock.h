#pragma once
// The effect every calculated block of this family is made of. A subclass only says
// which microphones stand where (describe()); the response, the cross-fades, both
// cuts, Mix and Level are done here.
//
// Changing a setting never touches the response that is playing. A new one is
// calculated a little at a time and faded in over 30 ms; a setting that changes again
// meanwhile waits for its turn, so a turning dial is a chain of cross-fades.

#include "Builder.h"
#include "Output.h"

#include <optional>

namespace mr::cab
{
class CabBlock : public Effect
{
public:
    // `params`: the list in the block's EffectInfo. "lowcut", "highcut", "mix" and
    // "level" are taken care of when they are in it.
    CabBlock (std::vector<Source> sources, const std::vector<ParamSpec>& params);

    void prepare (double sampleRate, int maxBlock) override;
    // Off the audio thread this also makes every setting take effect at once. On it,
    // that costs a whole calculation (about a millisecond) if a setting has just changed.
    void reset() noexcept override;
    void setParameter (int index, float value) noexcept override;
    void process (Block&) noexcept override;
    double tailSeconds() const noexcept override;

    // For the picture of a cabinet, never on the audio thread: what stands where with the present settings, and in front of which driver.
    Scene scene() const { Scene s; describe (s); return s; }
    const Source& driverOf (const Setup& s) const { return sourceAt (s.source); }

protected:
    // Reads value() and fills in the microphones. Called on the audio thread.
    virtual void describe (Scene&) const noexcept = 0;

    int find (const char* id) const noexcept;           // index of a parameter, -1 if there is none
    double value (int index) const noexcept { return index < 0 ? 0.0 : values_[(size_t) index]; }
    int choice (int index) const noexcept   { return (int) (value (index) + 0.5); }
    const Source& sourceAt (int index) const noexcept { return sources_[(size_t) index]; }

private:
    void boundary() noexcept;
    void settle() noexcept;

    struct Range { double min, max; bool stepped; };
    std::vector<std::string> ids_;
    std::vector<Range> ranges_;
    std::vector<double> values_;
    int lowCutAt_, highCutAt_, mixAt_, levelAt_;

    std::vector<Source> sources_;
    Grid grid_;
    Builder builder_;
    Player player_;
    Motor motor_;
    Scene wanted_, built_;
    bool changed_ = true;                               // a setting of a microphone moved
    bool waiting_ = false;                              // a finished response waits for the end of a fade
    double fs_ = 48000.0;
    int length_ = 0;
    Output output_;
    std::vector<float> wetL_, wetR_;
};

// One cabinet with the common set of controls.
class CabinetBlock : public CabBlock
{
public:
    CabinetBlock (const Cabinet&, const std::vector<ParamSpec>& params);
    // The controls of every cabinet. Those that only one cabinet has come after Blend.
    static std::vector<ParamSpec> controls (const Cabinet&);
    const Cabinet& cabinet() const noexcept { return cabinet_; }

protected:
    // For a block that chooses between cabinets.
    CabinetBlock (std::vector<Source> sources, const std::vector<ParamSpec>& params);
    void describe (Scene& s) const noexcept override { arrange (s, cabinet_, 0); }
    // `source` is the first one of this cabinet. A control the block does not have stands
    // where it starts in the block of that cabinet.
    void arrange (Scene&, const Cabinet&, int source) const noexcept;
    static std::vector<Source> sourcesOf (const Cabinet&);

private:
    Cabinet cabinet_;
    int mic_, position_, distance_, angle_, mic2_, blend_, position2_, distance2_, angle2_;
    int align_, invert2_, reflections_, damping_, spread_, speaker_, front_, horn_, room_;
};

// Puts a cabinet into the registry.
void add (Registry&, const Cabinet&);

// The cabinet behind a block that is in the registry already, for blocks made from several
// of them. When there is none, stderr says so: the tables have to come first in register.cpp.
std::optional<Cabinet> cabinetIn (const Registry&, const char* id);
} // namespace mr::cab
