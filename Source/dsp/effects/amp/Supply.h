#pragma once
// High-voltage supply: rectifier with a source resistance, reservoir, and the chain of
// chokes, resistors and capacitors behind it. Runs once per host sample.

#include "Model.h"

#include <array>
#include <functional>
#include <vector>

namespace mr::amp
{
class PowerSupply
{
public:
    static constexpr int kMaxNodes = 10;
    static constexpr double kMainsHz = 60.0;

    // `nodes`: names of the network's supply nodes, the first one behind the rectifier.
    void prepare (const BlockData& data, double sampleRate, const std::vector<std::string>& nodes);

    // What the supply has to give in one position of the switches.
    struct Point
    {
        double sourceOhm = 100.0;
        std::array<double, kMaxNodes> volts {}, amps {};     // at rest: of every node, and drawn from it
        double correction = 0.0;                             // of the transformer voltage, found by calibrate()
        bool own = false; std::array<double, kMaxNodes> farads {}; std::array<double, 12> links {};   // what choose() found
    };
    // The capacitors and resistors of the chain that are there with the switches as they stand.
    void choose (Point& point, const BlockData& data, const std::function<int (int)>& choiceOf) const;
    void calibrate (Point& point) noexcept;                  // takes a millisecond or so
    void use (const Point& point) noexcept;
    void setSag (double ratio) noexcept;                    // 1: the listed source resistance, 0: stiff
    void setRipple (double ratio) noexcept { ripple_ = ratio; }

    void start() noexcept;                                  // at rest, with the first charging pulse to come
    // Moves the operating point after a switch and keeps the sag.
    void shift (const PowerSupply& before) noexcept;

    void step (const double* amps, double* volts) noexcept;
    int  size() const noexcept { return total_; }

private:
    void invert (std::array<double, kMaxNodes * kMaxNodes>& to, double atRectifier) const noexcept;
    void solve (const std::array<double, kMaxNodes * kMaxNodes>& matrix, double fromRectifier, const double* amps) noexcept;
    void update() noexcept;

    struct Choke { int a, b; double henry, ohm, g, keep; };
    struct Link { int a, b; double g; int part; };
    struct Filter { int node, part; };

    double fs_ = 48000.0;
    int total_ = 0, chain_ = 0;                             // the nodes behind the chain follow the first one
    std::array<double, kMaxNodes> farads_ {}, v_ {}, sum_ {};
    Point point_;
    std::array<Choke, 4> chokes_ {}; int numChokes_ = 0;
    std::array<double, 4> chokeAmps_ {};
    std::array<Link, 12> links_ {}; int numLinks_ = 0;
    std::array<Filter, 24> filters_ {}; int numFilters_ = 0; bool switched_ = false;   // switched_: some of them hang on a switch
    std::array<double, kMaxNodes * kMaxNodes> open_ {}, conducting_ {};
    double peak_ = 0.0, sag_ = 1.0, ripple_ = 1.0;
    double sourceG_ = 0.0, phase_ = 0.0, lagging_ = 1.0, lag_ = 0.0;
    std::vector<double> history_;                           // half a mains period of every node: its mean is free of ripple
    int length_ = 1, at_ = 0;
};
} // namespace mr::amp
