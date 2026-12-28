#include "Net.h"

#include "../../core/Dsp.h"

#include <cassert>
#include <cstring>

namespace mr::modulation
{
int Net::node (const char* name) noexcept
{
    if (std::strcmp (name, "0") == 0) return -1;
    for (int i = 0; i < nodes_; ++i) if (std::strcmp (names_[(size_t) i], name) == 0) return i;
    assert (nodes_ < kNodes);
    names_[(size_t) nodes_] = name;
    return nodes_++;
}

void Net::add (Kind kind, int a, int b, double value, int c) noexcept
{
    assert (count_ < kParts);
    parts_[(size_t) count_++] = { kind, a, b, c, value };
    if (kind == Kind::capacitor) ++states_;
    if (kind == Kind::diodes) { assert (! hasDiodes_); hasDiodes_ = true; }
}

bool Net::prepare (double sampleRate, double exactHz) noexcept
{
    assert (states_ <= kStates && inputs_ <= kInputs && outputs_ <= kOutputs);
    const double w = dsp::kPi * exactHz / sampleRate;
    rate_ = w > 0.0 ? sampleRate * w / std::tan (w) : sampleRate;
    ok_ = build();
    reset();
    y_.fill (0.0);
    return ok_;
}

// Nodal analysis with one more unknown per input and op-amp: the current they
// deliver. Capacitors become a conductance and a current source that remembers.
bool Net::build() noexcept
{
    dirty_ = false;
    constexpr int kSize = kNodes + kInputs + 10;
    static_assert (kColumns <= 24);
    double a[kSize][kSize + 24] {};
    int extra = 0;
    for (int i = 0; i < count_; ++i) if (parts_[(size_t) i].kind == Kind::opamp || parts_[(size_t) i].kind == Kind::input) ++extra;
    const int size = nodes_ + extra, columns = states_ + inputs_ + (hasDiodes_ ? 1 : 0), width = size + columns;
    assert (size <= kSize);

    const auto conduct = [&a] (int p, int q, double g)
    {
        if (p >= 0) a[p][p] += g;
        if (q >= 0) a[q][q] += g;
        if (p >= 0 && q >= 0) { a[p][q] -= g; a[q][p] -= g; }
    };
    struct Branch { int a, b; double g; } caps[kStates] {}, port { -1, -1, 0.0 };
    int outs[kOutputs] { -1, -1, -1 };
    int state = 0, in = 0, out = 0, row = nodes_;
    for (int i = 0; i < count_; ++i)
    {
        const Part& p = parts_[(size_t) i];
        switch (p.kind)
        {
            case Kind::resistor: conduct (p.a, p.b, 1.0 / p.value); break;
            case Kind::capacitor:
            {
                const double g = 2.0 * rate_ * p.value;
                conduct (p.a, p.b, g);
                if (p.a >= 0) a[p.a][size + state] += 1.0;
                if (p.b >= 0) a[p.b][size + state] -= 1.0;
                caps[state++] = { p.a, p.b, g };
                break;
            }
            case Kind::opamp:
                if (p.a >= 0) a[row][p.a] += 1.0;
                if (p.b >= 0) a[row][p.b] -= 1.0;
                if (p.c >= 0) a[p.c][row] += 1.0;
                ++row;
                break;
            case Kind::input:
                a[row][p.a] = 1.0; a[p.a][row] = 1.0;
                a[row][size + states_ + in++] = 1.0;
                ++row;
                break;
            case Kind::diodes:
                if (p.a >= 0) a[p.a][size + states_ + inputs_] -= 1.0;
                if (p.b >= 0) a[p.b][size + states_ + inputs_] += 1.0;
                port = { p.a, p.b, 0.0 };
                break;
            case Kind::output: outs[out++] = p.a; break;
        }
    }

    for (int c = 0; c < size; ++c)
    {
        int best = c;
        for (int r = c + 1; r < size; ++r) if (std::abs (a[r][c]) > std::abs (a[best][c])) best = r;
        if (std::abs (a[best][c]) < 1.0e-15) return false;
        if (best != c) for (int q = c; q < width; ++q) std::swap (a[best][q], a[c][q]);
        const double inverse = 1.0 / a[c][c];
        for (int q = c; q < width; ++q) a[c][q] *= inverse;
        for (int r = 0; r < size; ++r)
        {
            const double f = a[r][c];
            if (r == c || f == 0.0) continue;
            for (int q = c; q < width; ++q) a[r][q] -= f * a[c][q];
        }
    }

    const auto across = [&] (int p, int q, int column) { return (p >= 0 ? a[p][size + column] : 0.0) - (q >= 0 ? a[q][size + column] : 0.0); };
    for (int c = 0; c < columns; ++c)
    {
        auto& column = m_[(size_t) c];
        column.fill (0.0);
        for (int s = 0; s < states_; ++s) column[(size_t) s] = 2.0 * caps[s].g * across (caps[s].a, caps[s].b, c) - (s == c ? 1.0 : 0.0);
        for (int o = 0; o < outputs_; ++o) column[(size_t) (states_ + o)] = across (outs[o], -1, c);
        if (hasDiodes_) column[(size_t) (states_ + outputs_)] = across (port.a, port.b, c);
    }
    if (hasDiodes_) series_ = -m_[(size_t) (states_ + inputs_)][(size_t) (states_ + outputs_)];
    rows_ = states_ + outputs_ + (hasDiodes_ ? 1 : 0);
    assert (rows_ <= kRows);
    padded_ = (rows_ + 3) & ~3;
    return true;
}

// Solves v + r * i (v) = open for the voltage across the diodes, where r is what
// the rest of the network looks like from there. Newton's method starts at the voltage of
// the last sample. On this curve it cannot overshoot when it comes from above; a step up
// that is larger than the bend of the curve is replaced by a bound that lies above.
double Net::diodeCurrent (double open) noexcept
{
    const double size = std::abs (open);
    double v = open * v_ > 0.0 ? std::min (std::abs (v_), size) : 0.0;
    for (int k = 0; k < 16; ++k)
    {
        const double e = std::exp (v / nVt_), inverse = 1.0 / e;
        const double step = (v + series_ * is_ * (e - inverse) - size) / (1.0 + series_ * is_ * (e + inverse) / nVt_);
        if (step < -nVt_) { v = std::min (size, nVt_ * std::asinh (size / (2.0 * is_ * series_))); continue; }
        v -= step;
        if (std::abs (step) < 2.0e-6) break;        // what is left is the square of this, over nVt
    }
    v_ = open < 0.0 ? -v : v;
    return (open < 0.0 ? v - size : size - v) / series_;
}

// The matrix times the state and the inputs, for one number of rows known beforehand.
template <int Rows>
void Net::addColumns (const double* u, double* sum) const noexcept
{
    const auto add = [&] (double k, size_t column) { const double* m = m_[column].data(); for (int r = 0; r < Rows; ++r) sum[r] += k * m[r]; };
    for (int c = 0; c < states_; ++c) add (x_[(size_t) c], (size_t) c);
    for (int c = 0; c < inputs_; ++c) add (u[c], (size_t) (states_ + c));
}

void Net::processAll (const double* u) noexcept
{
    if (dirty_) ok_ = build();
    if (! ok_) return;
    alignas (32) double sum[kRows] {};
    switch (padded_)
    {
        case 4:  addColumns<4> (u, sum); break;
        case 8:  addColumns<8> (u, sum); break;
        case 12: addColumns<12> (u, sum); break;
        default: addColumns<kRows> (u, sum); break;
    }
    if (hasDiodes_)
    {
        const double k = diodeCurrent (sum[rows_ - 1]); const double* m = m_[(size_t) (states_ + inputs_)].data();
        for (int r = 0; r < kRows; ++r) sum[r] += k * m[r];
    }
    for (int s = 0; s < states_; ++s) x_[(size_t) s] = sum[s] + 1.0e-30; // never a subnormal number
    for (int o = 0; o < outputs_; ++o) y_[(size_t) o] = sum[states_ + o];
}

double Net::held (int outputIndex) noexcept
{
    if (dirty_) ok_ = build();
    double sum = 0.0;
    for (int c = 0; c < states_; ++c) sum += x_[(size_t) c] * m_[(size_t) c][(size_t) (states_ + outputIndex)];
    return sum;
}
} // namespace mr::modulation
