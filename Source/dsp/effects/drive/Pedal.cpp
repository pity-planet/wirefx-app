#include "Pedal.h"

#include <cassert>
#include <cstring>

namespace mr::drive
{
Pedal::Pedal (std::string id, std::string name, std::string reference, std::string note)
{
    info_.id = std::move (id); info_.name = std::move (name); info_.reference = std::move (reference); info_.note = std::move (note);
    info_.category = "Drive";
    info_.method = Method::circuit;
}

Pedal::Target Pedal::target (const std::string& text)
{
    const size_t colon = text.find (':');
    return colon == std::string::npos ? Target { 0, text } : Target { std::stoi (text) - 1, text.substr (colon + 1) };
}

Pedal& Pedal::knob (std::string id, std::string name, double def, std::vector<std::string> pots)
{
    Control c { Role::knob, {}, {} };
    for (const auto& p : pots) c.targets.push_back (target (p));
    controls_.push_back (std::move (c));
    info_.params.push_back ({ std::move (id), std::move (name), mr::Unit::none, 0.0f, 10.0f, (float) def });
    return *this;
}

Pedal& Pedal::choice (std::string id, std::string name, int def, std::vector<std::pair<std::string, std::string>> choices, std::string selector)
{
    Control c { Role::selector, { target (selector.empty() ? id : selector) }, {} };
    ParamSpec p { std::move (id), std::move (name), mr::Unit::choice, 0.0f, (float) choices.size() - 1.0f, (float) def };
    for (const auto& [word, shown] : choices) { c.words.push_back (word); p.choices.push_back (shown); }
    if (c.words == std::vector<std::string> { "off", "on" }) { p.unit = mr::Unit::onOff; p.choices.clear(); }
    controls_.push_back (std::move (c));
    info_.params.push_back (std::move (p));
    return *this;
}

// "V VA va 0 {9|18}": the value of one variant.
std::string Pedal::pick (const std::string& text, int variant)
{
    std::string out;
    for (size_t at = 0; at < text.size();)
    {
        const size_t open = text.find ('{', at), close = text.find ('}', open);
        if (open == std::string::npos || close == std::string::npos) return out + text.substr (at);
        out += text.substr (at, open - at);
        size_t from = open + 1;
        for (int i = 0; i < variant; ++i) if (const size_t bar = text.find ('|', from); bar < close) from = bar + 1;
        out += text.substr (from, std::min (text.find ('|', from), close) - from);
        at = close + 1;
    }
    return out;
}

Pedal& Pedal::levelDb (double def, double min, double max, std::string id, std::string name)
{
    controls_.push_back ({ Role::level, {}, {} });
    info_.params.push_back ({ std::move (id), std::move (name), mr::Unit::decibel, (float) min, (float) max, (float) def });
    return *this;
}

Pedal& Pedal::variant (std::string id, std::string name, int def, std::vector<std::pair<std::string, std::string>> choices)
{
    choice (std::move (id), std::move (name), def, std::move (choices), "variant");
    controls_.back().role = Role::variant;
    return *this;
}

Pedal& Pedal::gate()
{
    controls_.push_back ({ Role::gate, {}, {} });
    info_.params.push_back ({ "gate", "Gate", mr::Unit::decibel, (float) InputGate::kOff, 0.0f, (float) InputGate::kOff });
    controls_.push_back ({ Role::gateRange, {}, {} });
    info_.params.push_back ({ "gate-range", "Gate Range", mr::Unit::choice, 0.0f, 1.0f, 0.0f, 1.0f, { "Normal", "Extended" } });
    return *this;
}

Pedal& Pedal::blend (double def)
{
    controls_.push_back ({ Role::blend, {}, {} });
    info_.params.push_back ({ "blend", "Blend", mr::Unit::percent, 0.0f, 100.0f, (float) def });
    return *this;
}

Pedal& Pedal::engage (std::string id, std::string name, bool def, int circuit)
{
    controls_.push_back ({ Role::engage, { { circuit, {} } }, {} });
    info_.params.push_back ({ std::move (id), std::move (name), mr::Unit::onOff, 0.0f, 1.0f, def ? 1.0f : 0.0f });
    return *this;
}

void Pedal::addTo (Registry& registry) const
{
    const auto shared = std::make_shared<const Pedal> (*this);
    [[maybe_unused]] const bool added = registry.add ({ info_, [shared] { return std::make_unique<PedalEffect> (shared); } });
    assert (added && "two blocks share an id");
}

// -----------------------------------------------------------------------------------

PedalEffect::PedalEffect (std::shared_ptr<const Pedal> pedal)
    : pedal_ (std::move (pedal)), smooth_ (pedal_->controls_.size()), value_ (pedal_->controls_.size())
{
    factor_ = pedal_->factor_;
    for (size_t i = 0; i < value_.size(); ++i) { value_[i] = pedal_->info_.params[i].def; smooth_[i].snap (value_[i]); }
}

std::string PedalEffect::error() const
{
    for (const auto& u : units_) if (! u.net.error().empty()) return u.net.error();
    return {};
}

int PedalEffect::choice (int parameter, const std::string& word) const
{
    const auto& words = pedal_->controls_[(size_t) parameter].words;
    for (size_t i = 0; i < words.size(); ++i) if (words[i] == word) return (int) i;
    return -1;
}

circuit::SolverStats PedalEffect::solverStats() const noexcept
{
    circuit::SolverStats all;
    for (const auto& u : units_)
    {
        const auto& s = u.state[0].stats;
        all.samples += s.samples; all.iterations += s.iterations; all.failures += s.failures; all.nonFinite += s.nonFinite;
        all.maxIterations = std::max (all.maxIterations, s.maxIterations);
    }
    return all;
}

void PedalEffect::prepare (double sampleRate, int)
{
    const Pedal& p = *pedal_;
    ok_ = false;
    variants_ = 1;
    for (const auto& c : p.controls_) if (c.role == Pedal::Role::variant) variants_ = (int) c.words.size();
    units_.clear();
    units_.resize (p.circuits_.size() * (size_t) variants_);
    for (size_t i = 0; i < units_.size(); ++i)
    {
        auto& u = units_[i];
        u.circuit = (int) i / variants_; u.variant = (int) i % variants_;
        std::vector<Selector> selectors;
        for (const auto& c : p.controls_) if (c.role == Pedal::Role::selector && c.targets[0].circuit == u.circuit) selectors.push_back ({ c.targets[0].name, c.words });
        u.net.fineSteps (p.bend_, p.parts_);
        u.net.observe (observed_);
        if (! u.net.compile (Pedal::pick (p.circuits_[(size_t) u.circuit], u.variant), selectors, whole_)) return;
    }
    targets_.assign (p.controls_.size(), {});
    for (size_t i = 0; i < p.controls_.size(); ++i)
        for (const auto& t : p.controls_[i].targets) for (size_t u = 0; u < units_.size(); ++u)
        {
            const Net& net = units_[u].net;
            const auto role = p.controls_[i].role;
            if (units_[u].circuit != t.circuit || (role != Pedal::Role::knob && role != Pedal::Role::selector)) continue;
            const int id = role == Pedal::Role::knob ? net.pot (t.name) : net.selector (t.name);
            if (id < 0) return;                        // a control without its part: solved() is false
            targets_[i].push_back ({ u, id });
        }

    for (auto& o : over_) { o.setFactor (factor_); o.reset(); }
    for (auto& b : block_) b.set (sampleRate, 2.0);
    for (auto& s : smooth_) s.prepare (sampleRate / kInterval, 12.0);
    for (auto& g : gate_) g.prepare (sampleRate);
    fadeOut_ = 1.0 / (0.003 * sampleRate);
    fadeIn_ = 1.0 / (0.008 * sampleRate);
    mixStep_ = 1.0 / (0.010 * sampleRate);
    applyKnobs (true);
    applySwitches();
    for (auto& u : units_) for (auto& s : u.state) if (! u.net.prepare (sampleRate * factor_, s)) return;
    ok_ = true;
    reset();
}

void PedalEffect::settle() noexcept
{
    for (auto& u : units_) { u.net.settle (u.state[0]); u.state[1] = u.state[0]; } // equal sizes: no allocation
}

void PedalEffect::reset() noexcept
{
    if (! ok_) return;
    for (auto& o : over_) o.reset();
    for (auto& b : block_) b.reset();
    for (auto& g : gate_) g.reset();
    applyKnobs (true);
    applySwitches();
    for (auto& u : units_) u.mix = u.wanted ? 1.0 : 0.0;
    settle();
    fade_ = 1.0;
    counter_ = 0;
    stereo_ = switching_ = false;
}

void PedalEffect::setParameter (int index, float value) noexcept
{
    const auto i = (size_t) index;
    const auto role = pedal_->controls_[i].role;
    if (role == Pedal::Role::selector || role == Pedal::Role::variant || role == Pedal::Role::engage || role == Pedal::Role::gateRange)
    {
        const float choice = std::round (value);
        switching_ = switching_ || (choice != value_[i] && (role == Pedal::Role::selector || role == Pedal::Role::variant));
        value_[i] = choice;
        if (role == Pedal::Role::engage) for (auto& u : units_) if (u.circuit == pedal_->controls_[i].targets[0].circuit) u.wanted = choice != 0.0f;
        if (role == Pedal::Role::gateRange) extended_ = choice != 0.0f;
    }
    else if (role == Pedal::Role::gate) threshold_ = value_[i] = value;
    else { value_[i] = value; smooth_[i].set (value); }
}

void PedalEffect::applySwitches() noexcept
{
    for (size_t i = 0; i < value_.size(); ++i)
    {
        const auto role = pedal_->controls_[i].role;
        if (role == Pedal::Role::selector) for (const auto& t : targets_[i]) units_[t.unit].net.setSelector (t.id, (int) value_[i]);
        if (role == Pedal::Role::variant)  variant_ = std::clamp ((int) value_[i], 0, variants_ - 1);
        if (role == Pedal::Role::engage)   for (auto& u : units_) if (u.circuit == pedal_->controls_[i].targets[0].circuit) u.wanted = value_[i] != 0.0f;
    }
}

void PedalEffect::applyKnobs (bool snap) noexcept
{
    double gain = dsp::dbToGain (pedal_->trim_), wet = 1.0;
    for (size_t i = 0; i < smooth_.size(); ++i)
    {
        const auto role = pedal_->controls_[i].role;
        auto& s = smooth_[i];
        if (role != Pedal::Role::knob && role != Pedal::Role::level && role != Pedal::Role::blend) continue;
        const bool moves = snap || s.moving();
        if (snap) s.snap (s.target()); else if (moves) s.next();
        if (role == Pedal::Role::knob) { if (moves) for (const auto& t : targets_[i]) units_[t.unit].net.setPot (t.id, s.value() / 10.0); }
        else if (role == Pedal::Role::level) gain *= dsp::dbToGain (s.value());
        else wet = s.value() / 100.0;
    }
    if (snap) { gain_ = gain; wet_ = wet; gainStep_ = wetStep_ = 0.0; return; }
    gainStep_ = (gain - gain_) / kInterval;
    wetStep_ = (wet - wet_) / kInterval;
}

double PedalEffect::run (int channel, double volts) noexcept
{
    double y = volts;
    for (auto& u : units_)
        if (u.mix > 0.0 && u.variant == variant_) { const double x = y; y = u.net.process (u.state[channel], x); if (u.mix < 1.0) y = x + u.mix * (y - x); }
    return wet_ < 1.0 ? volts + wet_ * (y - volts) : y;
}

void PedalEffect::process (Block& b) noexcept
{
    if (! ok_) return;
    const bool same = b.left == b.right || std::memcmp (b.left, b.right, sizeof (float) * (size_t) b.numSamples) == 0;
    if (! same && ! stereo_)                           // equal sizes: copies without allocating
    {
        for (auto& u : units_) u.state[1] = u.state[0];
        over_[1] = over_[0];
        block_[1] = block_[0];
        gate_[1] = gate_[0];
    }
    stereo_ = ! same;

    for (int i = 0; i < b.numSamples; ++i)
    {
        if (--counter_ <= 0) { counter_ = kInterval; applyKnobs (false); }
        if (switching_ || fade_ < 1.0)
        {
            // A switch changes the circuit itself, bias points included: fade out,
            // change it, start from the new resting state, fade in. A scene turns knobs along with it:
            // they arrive in the silence, or the new circuit would begin at the volume of the old one.
            if (switching_ && fade_ > 0.0) fade_ = std::max (0.0, fade_ - fadeOut_);
            else if (switching_) { switching_ = false; applyKnobs (true); applySwitches(); settle(); }
            else fade_ = std::min (1.0, fade_ + fadeIn_);
        }
        for (auto& u : units_)
        {
            if (! u.wanted) { if (u.mix > 0.0) u.mix = std::max (0.0, u.mix - mixStep_); continue; }
            if (u.mix >= 1.0) continue;
            if (u.mix <= 0.0) { u.net.settle (u.state[0]); u.state[1] = u.state[0]; } // it slept
            u.mix = std::min (1.0, u.mix + mixStep_);
        }
        const double scale = gain_ * fade_ / kFullScaleVolts;
        const auto channel = [&] (int c, float x)
        {
            const double y = block_[c].high (over_[c].process (x * kFullScaleVolts, [this, c] (double v) { return run (c, v); }));
            return (float) (scale * gate_[c].process (x, threshold_, extended_) * y);
        };
        const float l = channel (0, b.left[i]);
        const float r = stereo_ ? channel (1, b.right[i]) : l;
        b.left[i] = l;
        b.right[i] = r;
        gain_ += gainStep_;
        wet_ += wetStep_;
    }
}
} // namespace mr::drive
