#pragma once
// A pedal as data: its text, its controls and its circuit. Everything else (volts,
// oversampling, smooth controls, silent switching, stereo) is the same for all of them.

#include "InputGate.h"
#include "Net.h"

#include "../../core/CircuitEffect.h"

#include <memory>

namespace mr::drive
{
// Describes one block. The calls can be chained; Docs/drive-engine.md has an example.
class Pedal
{
public:
    Pedal (std::string id, std::string name, std::string reference, std::string note);

    // A knob from 0 to 10 that turns pots of the netlist: { "GAIN_A", "GAIN_B" }.
    // "2:GAIN" is a pot of the second circuit.
    Pedal& knob (std::string id, std::string name, double def, std::vector<std::string> pots);
    // A switch. `choices` pairs the word used in the netlist with the one on the display.
    // The selector carries the parameter's id unless given; with the choices off and on
    // it is shown as a simple switch.
    Pedal& choice (std::string id, std::string name, int def, std::vector<std::pair<std::string, std::string>> choices, std::string selector = {});
    // Ours, not the original's: level in dB after the circuit, and the dry signal beside it.
    Pedal& levelDb (double def, double min = -24.0, double max = 12.0, std::string id = "level", std::string name = "Level");
    Pedal& blend (double def);
    // A choice that exchanges values instead of parts, a supply voltage for example: the
    // netlist has {9|18} where the values differ. Every variant is a circuit of its own.
    Pedal& variant (std::string id, std::string name, int def, std::vector<std::pair<std::string, std::string>> choices);
    // A noise gate that listens to the input and works behind the circuit, with its range switch.
    Pedal& gate();
    // Takes one circuit out of the chain.
    Pedal& engage (std::string id, std::string name, bool def, int circuit);

    Pedal& oversampling (int factor)  { factor_ = factor; return *this; }
    // Net::fineSteps(), in volts: instead of a higher rate, where more than a pair of diodes clips.
    Pedal& fineSteps (double volts, int parts = 8) { bend_ = volts; parts_ = parts; return *this; }
    // Fixed gain after the circuit, for originals that stay below their input. Say so in the note.
    Pedal& trimDb (double db)         { trim_ = db; return *this; }
    // For a circuit whose values are partly ours.
    Pedal& behavioural()              { info_.method = Method::behavioural; return *this; }
    // The netlist. A second call puts a second circuit behind the first.
    Pedal& circuit (std::string text) { circuits_.push_back (std::move (text)); return *this; }

    void addTo (Registry&) const;

private:
    friend class PedalEffect;
    enum class Role { knob, selector, level, blend, engage, variant, gate, gateRange };
    struct Target  { int circuit; std::string name; };
    struct Control { Role role; std::vector<Target> targets; std::vector<std::string> words; };
    static Target target (const std::string& text);
    static std::string pick (const std::string& text, int variant);

    EffectInfo info_;
    std::vector<Control> controls_;
    std::vector<std::string> circuits_;
    int factor_ = 4;
    double bend_ = 0.0;
    int parts_ = 8;
    double trim_ = 0.0;
};

class PedalEffect : public Effect
{
public:
    explicit PedalEffect (std::shared_ptr<const Pedal>);

    void prepare (double sampleRate, int maxBlock) override;
    void reset() noexcept override;
    void setParameter (int index, float value) noexcept override;
    void process (Block&) noexcept override;
    double tailSeconds() const noexcept override { return 0.6; } // coupling capacitors finding their rest

    // For tests.
    bool solved() const noexcept { return ok_; }
    std::string error() const;
    const Net& net (int circuit = 0) const { return units_[place (circuit)].net; }
    const Net::State& state (int circuit = 0) const { return units_[place (circuit)].state[0]; }
    circuit::SolverStats solverStats() const noexcept; // of all circuits together
    int oversampling() const noexcept { return factor_; }
    double trimDb() const noexcept { return pedal_->trim_; }
    // Before prepare(): without the shortcuts of the text, or at another rate.
    void solveWhole (bool whole) noexcept { whole_ = whole; }
    void observe (std::vector<std::string> nodes) { observed_ = std::move (nodes); }   // see Net::observe()
    void oversampleBy (int factor) noexcept { factor_ = factor; }
    // Index of a choice by the word the netlist uses for it, -1 when there is none.
    int choice (int parameter, const std::string& word) const;

private:
    static constexpr int kInterval = 32;               // samples between two looks at the controls
    struct Unit { Net net; Net::State state[2]; double mix = 1.0; bool wanted = true; int circuit = 0, variant = 0; };
    struct Resolved { size_t unit; int id; };          // a pot or a selector
    size_t place (int circuit) const noexcept { return (size_t) (circuit * variants_ + variant_); }

    double run (int channel, double volts) noexcept;
    void   applyKnobs (bool snap) noexcept;
    void   applySwitches() noexcept;
    void   settle() noexcept;

    std::shared_ptr<const Pedal> pedal_;
    std::vector<Unit> units_;
    std::vector<std::vector<Resolved>> targets_;       // by parameter
    std::vector<dsp::Smoother> smooth_;                // by parameter, unused for switches
    std::vector<float> value_;
    std::vector<std::string> observed_;
    dsp::Oversampler over_[2];
    dsp::OnePole block_[2];                            // the coupling capacitor of whatever comes next
    double gain_ = 1.0, gainStep_ = 0.0, wet_ = 1.0, wetStep_ = 0.0, fade_ = 1.0, fadeOut_ = 0.01, fadeIn_ = 0.01, mixStep_ = 0.01;
    InputGate gate_[2];
    double threshold_ = InputGate::kOff;
    int counter_ = 0, factor_ = 4, variants_ = 1, variant_ = 0; // units_: circuits times variants
    bool extended_ = false, ok_ = false, stereo_ = false, switching_ = false, whole_ = false;
};
} // namespace mr::drive
