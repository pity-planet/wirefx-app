// The reference solver of amp-reference.js with signal: what an amplifier does to a sine
// that drives it into distortion.
//
//   node scripts/amp-driven.js <project> <block> <hz> <volts> [name=value ...] [node ...]
//       harmonics 1 to 8 in dB (1 V) and the highest and lowest voltage of each node, as the
//       mean of two steps: behind a steep edge the voltages ring at half the rate of the steps
//
// The matrices of the linear parts come from amp-reference.js, with all nodes of the
// amplifier in one piece. Every step solves for all of them at once with Newton steps on
// the published tube equations. Nothing is cut and nothing is left out for speed, and it
// shares no code with the C++ engine. The supplies are ideal, the core never saturates,
// and rails of op-amps are not modelled: stay below them.
'use strict';

const softplus = x => x > 40 ? x : Math.log1p(Math.exp(x));
const sigmoid = x => x > 40 ? 1 : 1 / (1 + Math.exp(-x));
const RATE = 192000, THETA = 0.52;      // of the new sample, as little damping as keeps it from ringing

// Plate voltage that reaches the equations: electrons leave the cathode with some speed,
// so the current fades out over a volt instead of ending in a corner (see Tubes.h).
const seen = v => 0.5 * softplus(v / 0.5), seenSlope = v => sigmoid(v / 0.5);

// Currents and their slopes against grid, plate (and screen), all against the cathode.
function triode(t, vg, vpReal, out) {
  const v = Math.max(seen(vpReal), 1e-9), w = 1 / Math.sqrt(t.kvb + v * v), a = t.kp * (1 / t.mu + vg * w), sp = softplus(a), sg = sigmoid(a);
  const e = v / t.kp * sp, k = 2 / t.kg1 * Math.pow(e, t.ex - 1);
  out[0] = k * e;
  out[1] = k * t.ex * v * sg * w;
  out[2] = k * t.ex * (sp / t.kp - v * v * sg * vg * w * w * w) * seenSlope(vpReal);
}
function pentode(t, vg, vpReal, vs, out) {
  const s = Math.max(vs, 0.01), p = seen(vpReal), dp = seenSlope(vpReal), a = t.kp * (1 / t.mu + vg / s), sp = softplus(a), sg = sigmoid(a);
  const e = s / t.kp * sp, k = 2 / t.kg1 * Math.pow(e, t.ex - 1), bend = Math.atan(p / t.kvb);
  out[0] = k * e * bend;
  out[1] = k * t.ex * sg * bend;
  out[2] = k * e / t.kvb / (1 + (p / t.kvb) ** 2) * dp;
  out[3] = k * t.ex * (sp / t.kp - sg * vg / s) * bend;
  const q = vg + s / t.mu, rise = 0.6 * Math.exp(-p / 40);
  if (q <= 0) { out[4] = out[5] = out[6] = out[7] = 0; return; }
  const root = Math.sqrt(q) / t.kg2;
  out[4] = root * q * (1 + rise);
  out[5] = 1.5 * root * (1 + rise);
  out[6] = -root * q * rise / 40 * dp;
  out[7] = out[5] / t.mu;
}

function factor(A, order) {             // in place, rows swapped by reference
  const n = A.length;
  for (let c = 0; c < n; c++) {
    let p = c, m = Math.abs(A[c][c]);
    for (let r = c + 1; r < n; r++) { const q = Math.abs(A[r][c]); if (q > m) { m = q; p = r; } }
    if (!(m > 1e-30)) throw Error('singular matrix');
    order[c] = p;
    if (p !== c) { const x = A[p]; A[p] = A[c]; A[c] = x; }
    const top = A[c], inverse = 1 / top[c];
    for (let r = c + 1; r < n; r++) {
      const row = A[r];
      if (row[c] === 0) continue;
      const f = row[c] *= inverse;
      for (let k = c + 1; k < n; k++) row[k] -= f * top[k];
    }
  }
}
function substitute(A, order, b) {
  const n = b.length;
  for (let c = 0; c < n; c++) { const p = order[c]; if (p !== c) { const x = b[p]; b[p] = b[c]; b[c] = x; } }
  for (let r = 1; r < n; r++) { const row = A[r]; let s = b[r]; for (let k = 0; k < r; k++) s -= row[k] * b[k]; b[r] = s; }
  for (let r = n - 1; r >= 0; r--) { const row = A[r]; let s = b[r]; for (let k = r + 1; k < n; k++) s -= row[k] * b[k]; b[r] = s / row[r]; }
}

// `ref`: an object of amp-reference.js at its operating point. C x' + G x + i (x) = u.
class Driven {
  constructor(ref) {
    this.ref = ref;
    const n = this.n = ref.size, all = ref.rows, tubes = all.filter(r => r.type === 'triode' || r.type === 'pentode');
    if (all.some(r => ['diode', 'jfet', 'clamp'].includes(r.type))) throw Error('only tubes are solved with signal');
    this.C = ref.empty(); this.G = ref.empty();
    const unused = ref.empty(), none = ref.empty();
    ref.stamp(unused, this.C, 1, ref.x);
    ref.rows = all.filter(r => !tubes.includes(r));
    ref.stamp(this.G, none, 1, ref.x);
    ref.rows = all;
    this.tubes = tubes.map(r => ({ t: ref.tubes[r.value], m: r.parallel || 1, p: r.n[0], g: r.n[1], k: r.n[2], s: r.type === 'pentode' ? r.n[3] : -2 }));
    this.x = Float64Array.from(ref.x);
    this.u = new Float64Array(n);
    for (const r of all) if (r.type === 'supply') this.u[r.i] = r.value;
    this.linear = Array.from({ length: n }, (_, i) => Float64Array.from(this.G[i], (g, j) => THETA * g + this.C[i][j] * RATE));
    this.A = Array.from({ length: n }, () => new Float64Array(n)); this.rows = [...this.A];
    this.order = new Int32Array(n); this.b = new Float64Array(n); this.known = new Float64Array(n); this.f = new Float64Array(n);
    this.step_ = new Float64Array(n); this.tried = new Float64Array(n); this.now = new Float64Array(8); this.steps = 0; this.rounds = 0;
    // Direct currents of the transformer: the operating point has the core as a short, so
    // the currents of the windings are worked out here from the plate voltages.
    for (const r of all) if (/^output transformer/.test(r.type)) {
      const [a, b, c] = r.n, single = r.type.endsWith('single ended'), v = i => i < 0 ? 0 : this.x[i], ohm = r.windingOhmPerSide;
      const one = (v(b) - v(a)) / ohm, two = single ? 0 : (v(b) - v(c)) / ohm;
      this.x[r.i] = -one; if (!single) this.x[r.j] = -two;
      this.x[r.m] = -r.turnsHalfPrimaryToSecondary * (-one + two) * 1; // corrected below by a few steps at rest
      const spk = single ? c : r.n[3]; if (spk >= 0) this.x[spk] = 0;
    }
    this.balance();
  }
  // Magnetising current that makes the sum at the loudspeaker zero.
  balance() {
    this.residual(this.x, this.f);
    for (const r of this.ref.rows) if (/^output transformer/.test(r.type)) {
      const spk = r.type.endsWith('single ended') ? r.n[2] : r.n[3];
      this.x[r.m] -= this.f[spk];
    }
    this.residual(this.x, this.f);
  }
  // f = G x + i (x) - u
  residual(x, f) {
    const { n, G, u, now } = this;
    for (let i = 0; i < n; i++) { const g = G[i]; let s = -u[i]; for (let j = 0; j < n; j++) s += g[j] * x[j]; f[i] = s; }
    for (const q of this.tubes) this.currents(q, x, (at, i) => { f[at] += i; });
  }
  currents(q, x, add) {
    const v = i => i < 0 ? 0 : x[i], { now } = this, vk = v(q.k), vg = v(q.g) - vk, put = (from, to, i) => { if (from >= 0) add(from, i); if (to >= 0) add(to, -i); };
    if (q.s === -2) triode(q.t, vg, v(q.p) - vk, now); else { pentode(q.t, vg, v(q.p) - vk, v(q.s) - vk, now); put(q.s, q.k, now[4] * q.m); }
    put(q.p, q.k, now[0] * q.m);
    put(q.g, q.k, 6e-4 * 0.12 * softplus(vg / 0.12) * q.m);
  }
  // What is missing in the equations of the present step.
  missing(x, b) {
    const { n, linear, known, u } = this;
    for (let i = 0; i < n; i++) { const g = linear[i]; let s = known[i] + THETA * u[i]; for (let j = 0; j < n; j++) s -= g[j] * x[j]; b[i] = s; }
    for (const q of this.tubes) this.currents(q, x, (at, i) => { b[at] -= THETA * i; });
  }
  step(input) {
    const { n, C, linear, rows, b, known, f, now, x, order } = this;
    // theta f (new) + (1 - theta) f (old) + C (new - old) * rate = 0
    for (let i = 0; i < n; i++) { const c = C[i]; let s = -(1 - THETA) * f[i]; for (let j = 0; j < n; j++) s += c[j] * RATE * x[j]; known[i] = s; }
    this.u[this.ref.source] = input;
    const v = i => i < 0 ? 0 : x[i];
    for (let round = 0; ; round++) {
      if (round === 300) throw Error('no solution at step ' + this.steps);
      this.rounds++;
      for (let i = 0; i < n; i++) { rows[i] = this.A[i]; rows[i].set(linear[i]); b[i] = known[i] + THETA * this.u[i]; }
      const slope = (from, to, plus, minus, g) => { if (from >= 0) { if (plus >= 0) rows[from][plus] += g; if (minus >= 0) rows[from][minus] -= g; } if (to >= 0) { if (plus >= 0) rows[to][plus] -= g; if (minus >= 0) rows[to][minus] += g; } };
      const flow = (from, to, i) => { if (from >= 0) b[from] -= i; if (to >= 0) b[to] += i; };
      for (const q of this.tubes) {
        const vk = v(q.k), vg = v(q.g) - vk, vp = v(q.p) - vk, m = THETA * q.m;
        const ig = 6e-4 * 0.12 * softplus(vg / 0.12), gg = 6e-4 * sigmoid(vg / 0.12);
        slope(q.g, q.k, q.g, q.k, m * gg); flow(q.g, q.k, m * (ig - gg * vg));
        if (q.s === -2) {
          triode(q.t, vg, vp, now);
          slope(q.p, q.k, q.g, q.k, m * now[1]); slope(q.p, q.k, q.p, q.k, m * now[2]); flow(q.p, q.k, m * (now[0] - now[1] * vg - now[2] * vp));
        } else {
          const vs = v(q.s) - vk;
          pentode(q.t, vg, vp, vs, now);
          slope(q.p, q.k, q.g, q.k, m * now[1]); slope(q.p, q.k, q.p, q.k, m * now[2]); slope(q.p, q.k, q.s, q.k, m * now[3]); flow(q.p, q.k, m * (now[0] - now[1] * vg - now[2] * vp - now[3] * vs));
          slope(q.s, q.k, q.g, q.k, m * now[5]); slope(q.s, q.k, q.p, q.k, m * now[6]); slope(q.s, q.k, q.s, q.k, m * now[7]); flow(q.s, q.k, m * (now[4] - now[5] * vg - now[6] * vp - now[7] * vs));
        }
      }
      factor(rows, order); substitute(rows, order, b);
      let move = 0;
      const { step_: d, tried } = this;
      for (let i = 0; i < n; i++) d[i] = b[i] - x[i];
      for (let i = 0; i < this.ref.nodes; i++) move = Math.max(move, Math.abs(d[i]));
      // Where the curves bend within one step Newton jumps to and fro. A shorter step is
      // taken unless the next one, with the same slopes, would be smaller than this one.
      let share = 1;
      if (round > 3) for (; share > 1e-3; share *= 0.5) {
        for (let i = 0; i < n; i++) tried[i] = x[i] + share * d[i];
        this.missing(tried, b); substitute(rows, order, b);
        let next = 0;
        for (let i = 0; i < this.ref.nodes; i++) next = Math.max(next, Math.abs(b[i]));
        if (next < (1 - share / 4) * move) break;
      }
      for (let i = 0; i < n; i++) x[i] += share * d[i];
      if (move < 1e-6) break;
    }
    this.steps++;
    this.residual(x, f);
  }
}

// A sine from the moment it begins: harmonics over `periods` after `wait` seconds.
function drive(ref, hz, volts, nodes, { wait = 0.03, periods = 4 } = {}) {
  const d = new Driven(ref), before = Math.round(wait * RATE), count = Math.round(periods * RATE / hz), at = nodes.map(n => { const i = ref.names.get(n); if (i === undefined) throw Error('no node ' + n); return i; });
  const out = nodes.map(() => ({ high: -1e9, low: 1e9, last: 0, mean: 0, re: new Float64Array(9), im: new Float64Array(9) }));
  for (let i = 0; i < before + count; i++) {
    const phase = 2 * Math.PI * hz * i / RATE;
    d.step(volts * Math.sin(phase));
    if (i < before) { out.forEach((o, k) => { o.last = d.x[at[k]]; }); continue; }
    out.forEach((o, k) => {
      const v = d.x[at[k]], two = 0.5 * (v + o.last);
      o.high = Math.max(o.high, two); o.low = Math.min(o.low, two); o.last = v; o.mean += v / count;
      for (let h = 1; h <= 8; h++) { o.re[h] += v * Math.cos(h * phase); o.im[h] += v * Math.sin(h * phase); }
    });
  }
  return out.map((o, k) => ({ node: nodes[k], high: o.high, low: o.low, mean: o.mean, harmonics: Array.from({ length: 8 }, (_, h) => 20 * Math.log10(2 * Math.hypot(o.re[h + 1], o.im[h + 1]) / count + 1e-12)), rounds: d.rounds / d.steps }));
}
module.exports = { drive, Driven, RATE };

if (require.main === module) {
  const { reference } = require('./amp-reference.js'), { partsOf, spec } = require('./amp-tables.js');
  const [, id, hz, volts, ...rest] = process.argv.slice(2), block = spec.blocks.find(b => b.id === id), over = {}, nodes = [];
  for (const a of rest) if (a.includes('=')) { const [k, v] = a.split('='); over[k] = isNaN(+v) ? v : +v; } else nodes.push(a);
  if (!nodes.length) nodes.push(block.taps.preampOut, 'spk');
  for (const r of drive(reference(block, spec.tubes, over, partsOf(block)), +hz, +volts, nodes)) console.log(r.node.padEnd(8), r.low.toFixed(3), '..', r.high.toFixed(3), ' ', r.harmonics.map(h => h.toFixed(2)).join('  '), ' rounds', r.rounds.toFixed(1));
}
