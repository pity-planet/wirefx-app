// Third opinion for the amplifier tests: plays a sine through a parts list in the time domain.
//
//   node scripts/amp-waveform.js <project> <block> <volts> <hz> [node ...] [name=value ...]
//       harmonics and extremes of the nodes; values are 0 to 10 or the name of a choice
//
// scripts/amp-reference.js knows only small signals. This one solves the amplifier while it
// clips. The whole parts list is one system of equations, not cut into pieces like the
// engine: the linear part is inverted once, and Newton steps find the currents of all tubes,
// diodes and op-amps together. Backward differences of second order at 384 kHz, where the
// engine uses a trapezoidal rule at 192 kHz. The published tube equations are all they share.
// Supplies are stiff behind the rectifier, their filters are part of the system.
// scripts/amp-more-a.js uses it for the numbers of Tests/AmpTestMoreA*.
'use strict';
const { reference, settingsOf } = require('./amp-reference.js');

const RATE = 384000, KT = 0.02585;
const softplus = x => x > 40 ? x : x < -40 ? 0 : Math.log1p(Math.exp(x));
const logistic = x => x > 40 ? 1 : x < -40 ? 0 : 1 / (1 + Math.exp(-x));

// Currents of the devices and their slopes: f(e, i, g) with controls e, currents i and g[current][control].
const DEVICES = {
  // controls: plate, grid; currents: plate, grid
  triode(t, M) {
    const root = Math.sqrt;
    return (e, i, g) => {
      const v = Math.max(e[0], 0.01), s = root(t.kvb + v * v), u = t.kp * (1 / t.mu + e[1] / s), sp = softplus(u), a = v / t.kp * sp, l = logistic(u);
      const p = 2 * M * Math.pow(a, t.ex) / t.kg1, dp = a > 0 ? t.ex * p / a : 0;
      i[0] = p + 1e-9 * e[0]; g[0][0] = (e[0] > 0.01 ? dp * (sp / t.kp - v * l * e[1] * v / (s * s * s)) : 0) + 1e-9; g[0][1] = dp * v * l / s;
      i[1] = M * 6e-4 * 0.12 * softplus(e[1] / 0.12); g[1][0] = 0; g[1][1] = M * 6e-4 * logistic(e[1] / 0.12);
    };
  },
  // controls: plate, grid, screen; currents: plate, grid, screen
  pentode(t, M) {
    return (e, i, g) => {
      const s = Math.max(e[2], 0.01), p = Math.max(e[0], 0), u = t.kp * (1 / t.mu + e[1] / s), sp = softplus(u), a = s / t.kp * sp, l = logistic(u);
      const f = 2 * M * Math.pow(a, t.ex) / t.kg1, df = a > 0 ? t.ex * f / a : 0, at = Math.atan(p / t.kvb);
      i[0] = f * at + 1e-9 * e[0]; g[0][0] = (e[0] > 0 ? f * t.kvb / (t.kvb * t.kvb + p * p) : 0) + 1e-9; g[0][1] = df * l * at; g[0][2] = e[2] > 0.01 ? df * (sp / t.kp - e[1] * l / s) * at : 0;
      const q = e[1] + s / t.mu, k = 1 + 0.6 * Math.exp(-p / 40), r = q > 0 ? Math.sqrt(q) : 0, c = M / t.kg2;
      i[2] = c * r * r * r * k + 1e-9 * e[2]; g[2][0] = e[0] > 0 ? -c * r * r * r * 0.6 / 40 * Math.exp(-p / 40) : 0; g[2][1] = 1.5 * c * r * k; g[2][2] = (e[2] > 0.01 ? 1.5 * c * r * k / t.mu : 0) + 1e-9;
      i[1] = M * 6e-4 * 0.12 * softplus(e[1] / 0.12); g[1][0] = g[1][2] = 0; g[1][1] = M * 6e-4 * logistic(e[1] / 0.12);
    };
  },
  jfet(r) {
    const beta = r.idss / (r.vp * r.vp);
    const forward = (d, over) => { // drain above source
      if (over <= 0) return [0, 0, 0];
      const m = 1 + 0.01 * d;
      return d < over ? [beta * (2 * over - d) * d * m, beta * ((2 * over - 2 * d) * m + (2 * over - d) * d * 0.01), beta * 2 * d * m]
        : [beta * over * over * m, beta * over * over * 0.01, 2 * beta * over * m];
    };
    return (e, i, g) => { const [c, gd, gm] = forward(e[0], e[1] - r.vp); i[0] = c + 1e-9 * e[0]; g[0][0] = gd + 1e-9; g[0][1] = gm; };
  },
  diode(r) {
    const n = r.n * KT;
    return (e, i, g) => { const u = Math.min(e[0], 2), y = r.is * Math.exp(u / n); i[0] = y - r.is + 1e-9 * e[0]; g[0][0] = y / n + 1e-9; };
  },
  // Two Zener diodes back to back: knee of 0.1 V, 20 ohm behind it.
  clamp(r) {
    const top = r.clampV + 0.7;
    return (e, i, g) => { const a = (e[0] - top) / 0.1, b = (-e[0] - top) / 0.1; i[0] = 0.05 * 0.1 * (softplus(a) - softplus(b)); g[0][0] = 0.05 * (logistic(a) + logistic(b)); };
  },
  // The surplus at the inputs of an op-amp that stands at a rail.
  rails(r) {
    const [lo, hi] = r.rails, k = 0.05;
    return (e, i, g) => { const a = (e[0] - hi) / k, b = (lo - e[0]) / k; i[0] = 100 * k * (softplus(a) - softplus(b)); g[0][0] = 100 * (logistic(a) + logistic(b)); };
  },
};

function inverse(A) {
  const n = A.length, M = A.map((r, i) => { const x = new Float64Array(2 * n); x.set(r); x[n + i] = 1; return x; });
  for (let c = 0; c < n; c++) {
    let p = c;
    for (let r = c + 1; r < n; r++) if (Math.abs(M[r][c]) > Math.abs(M[p][c])) p = r;
    if (Math.abs(M[p][c]) < 1e-30) throw Error('singular matrix');
    [M[p], M[c]] = [M[c], M[p]];
    const d = 1 / M[c][c];
    for (let k = c; k < 2 * n; k++) M[c][k] *= d;
    for (let r = 0; r < n; r++) if (r !== c && M[r][c] !== 0) { const f = M[r][c]; for (let k = c; k < 2 * n; k++) M[r][k] -= f * M[c][k]; }
  }
  return M.map(r => r.slice(n));
}

class Waveform {
  // Like Reference, whose node numbers, active parts and operating point it takes over.
  constructor(block, tubes, over, rows) {
    const rest = this.rest = reference(block, tubes, over, rows);
    const n = this.n = rest.size, A = this.A = rest.empty(), h = 1 / RATE;
    this.memory = [];                                      // [row, sign.., value]: terms with a time derivative
    this.devices = [];
    const put = (r, c, y) => { if (r >= 0 && c >= 0) A[r][c] += y; };
    const g = (a, b, y) => { put(a, a, y); put(b, b, y); put(a, b, -y); put(b, a, -y); };
    // y * d(xa - xb)/dt added to row r and taken from row q.
    const rate = (r, q, a, b, y) => { if (!y) return; const w = 1.5 * y / h; put(r, a, w); put(r, b, -w); put(q, a, -w); put(q, b, w); this.memory.push([r, q, a, b, y / h]); };
    const device = (kind, f, controls, outs) => this.devices.push({ kind, f, controls, outs });
    for (let i = 0; i < rest.nodes; i++) A[i][i] += 1e-12;
    put(0, rest.source, 1); put(rest.source, 0, 1);
    this.fixed = new Float64Array(n);
    for (const r of rest.rows) {
      const [a, b, c, d] = r.n, M = r.parallel || 1;
      switch (r.type) {
        case 'resistor': g(a, b, 1 / r.value); break;
        case 'capacitor': rate(a, b, a, b, r.value); break;
        case 'pot': g(a, b, 1 / (r.value * r.f + 1)); g(b, c, 1 / (r.value * (1 - r.f) + 1)); break;
        case 'rheostat': g(a, b, 1 / (r.value * r.f + 1)); break;
        case 'inductor': put(a, r.i, 1); put(r.i, a, 1); put(b, r.i, -1); put(r.i, b, -1); put(r.i, r.i, -(r.windingOhm || 1)); rate(r.i, -1, r.i, -1, -r.value); break;
        case 'supply': put(a, r.i, 1); put(r.i, a, 1); this.fixed[r.i] = r.value; break;
        case 'op-amp': put(c, r.i, 1); put(r.i, a, 1); put(r.i, b, -1); put(r.i, c, -1 / 2e5); rate(r.i, -1, c, -1, -1 / (2 * Math.PI * 3e6)); device('rails', DEVICES.rails(r), [[c, -1]], [[-1, r.i]]); break;
        case 'ideal gain': put(b, r.i, 1); put(r.i, b, 1); put(r.i, a, -r.value); break;
        case 'clamp': device('clamp', DEVICES.clamp(r), [[a, b]], [[a, b]]); break;
        case 'diode': device('diode', DEVICES.diode({ ...r, n: r.emission }), [[a, b]], [[a, b]]); break;
        case 'jfet': device('jfet', DEVICES.jfet(r), [[a, c], [b, c]], [[a, c]]); break;
        case 'triode': device('triode', DEVICES.triode(tubes[r.value], M), [[a, c], [b, c]], [[a, c], [b, c]]); break;
        case 'pentode': device('pentode', DEVICES.pentode(tubes[r.value], M), [[a, c], [b, c], [d, c]], [[a, c], [b, c], [d, c]]); break;
        case 'output transformer, push-pull': case 'output transformer, single ended': {
          const single = r.type.endsWith('single ended'), N = r.turnsHalfPrimaryToSecondary, spk = single ? c : d;
          const half = (k, p, turns) => { put(k, p, 1); put(k, b, -1); put(k, spk, -turns); put(k, k, -r.windingOhmPerSide); rate(k, -1, k, -1, -r.leakageHenry / 2); put(p, k, 1); put(b, k, -1); put(spk, k, -turns); };
          half(r.i, a, N); if (!single) half(r.j, c, -N);
          put(spk, r.m, 1); put(r.m, spk, 1); rate(r.m, -1, r.m, -1, -r.primaryHenry / ((single ? 1 : 4) * N * N));
          break;
        }
        default: throw Error('part type ' + r.type);
      }
      if (r.type === 'triode' || r.type === 'pentode') { const t = tubes[r.value]; rate(b, a, b, a, t.cgp * M); rate(b, c, b, c, t.cgk * M); rate(a, c, a, c, t.cpk * M); }
    }
    this.B = inverse(A);
    this.controls = this.devices.flatMap(d => d.controls); this.outs = this.devices.flatMap(d => d.outs);
    const x = (r, c) => r < 0 || c < 0 ? 0 : this.B[r][c];
    // Voltage of control p per ampere of current q.
    this.K = this.controls.map(([a, b]) => Float64Array.from(this.outs, ([p, q]) => -(x(a, p) - x(a, q) - x(b, p) + x(b, q))));
    // Columns by which the currents reach the unknowns.
    this.reach = this.outs.map(([p, q]) => Float64Array.from({ length: n }, (_, i) => -(x(i, p) - x(i, q))));
  }

  // Plays a sine from rest and gives the voltages of the nodes against their rest.
  play(volts, hz, seconds, nodes) {
    const { n, B, K, controls, outs, devices, memory } = this, nc = controls.length, no = outs.length, steps = Math.round(seconds * RATE);
    const at = (x, i) => i < 0 ? 0 : x[i], ids = nodes.map(m => { const k = this.rest.names.get(m); if (k === undefined) throw Error('no node ' + m); return k; });
    let x1 = this.settle(), x2 = x1.slice(), free = new Float64Array(n);
    const base = ids.map(k => x1[k]), out = ids.map(() => new Float64Array(steps));
    const e = Float64Array.from(controls, ([a, b]) => at(x1, a) - at(x1, b)), p = new Float64Array(nc), i = new Float64Array(no), d = new Float64Array(nc), b = new Float64Array(n);
    // The unknowns that ever get something on the right hand side, and their columns.
    const touched = [...new Set([...memory.flatMap(m => m.slice(0, 2)), this.rest.source, ...this.fixed.keys()].filter(k => k >= 0))].filter(k => k === this.rest.source || this.fixed[k] || memory.some(m => m[0] === k || m[1] === k));
    const columns = touched.map(c => Float64Array.from(B, row => row[c]));
    const J = Array.from({ length: nc }, () => new Float64Array(nc + 1)), rows = [...J];
    // Each device works on its own piece of e and i.
    let k0 = 0, q0 = 0;
    const own = devices.map(q => { const o = { q, k: k0, at: q0, ne: q.controls.length, ni: q.outs.length, e: e.subarray(k0, k0 + q.controls.length), i: i.subarray(q0, q0 + q.outs.length), g: q.outs.map(() => new Float64Array(q.controls.length)) }; k0 += o.ne; q0 += o.ni; return o; });
    const evaluate = () => { for (const o of own) o.q.f(o.e, o.i, o.g); };
    this.rounds = 0;
    for (let s = 0; s < steps; s++) {
      b.set(this.fixed); b[this.rest.source] = volts * Math.sin(2 * Math.PI * hz * (s + 1) / RATE);
      for (const [r, q, u, v, y] of memory) { const old = y * (2 * (at(x1, u) - at(x1, v)) - 0.5 * (at(x2, u) - at(x2, v))); if (r >= 0) b[r] += old; if (q >= 0) b[q] -= old; }
      free.fill(0);
      touched.forEach((c, m) => { const f = b[c], column = columns[m]; if (f) for (let r = 0; r < n; r++) free[r] += column[r] * f; });
      for (let k = 0; k < nc; k++) p[k] = at(free, controls[k][0]) - at(free, controls[k][1]);
      // e = p + K i(e): Newton steps in the controls.
      let round = 0;
      for (; round < 200; round++) {
        evaluate();
        for (let r = 0; r < nc; r++) {
          const w = rows[r] = J[r], k = K[r];
          w.fill(0); w[r] = 1;
          let rest = p[r] - e[r];
          for (const o of own) for (let q = 0; q < o.ni; q++) { const y = k[o.at + q], g = o.g[q]; rest += y * o.i[q]; for (let c = 0; c < o.ne; c++) w[o.k + c] -= y * g[c]; }
          w[nc] = rest;
        }
        for (let c = 0; c < nc; c++) {
          let m = c; for (let r = c + 1; r < nc; r++) if (Math.abs(rows[r][c]) > Math.abs(rows[m][c])) m = r;
          const top = rows[m]; rows[m] = rows[c]; rows[c] = top;
          const inverse = 1 / top[c];
          for (let r = c + 1; r < nc; r++) { const w = rows[r], f = w[c] * inverse; if (f) for (let k = c + 1; k <= nc; k++) w[k] -= f * top[k]; }
        }
        for (let r = nc - 1; r >= 0; r--) { const w = rows[r]; let y = w[nc]; for (let k = r + 1; k < nc; k++) y -= w[k] * d[k]; d[r] = y / w[r]; }
        // Diodes and grids take small steps forward, everything else what Newton asks for.
        let share = 1, move = 0;
        for (const o of own) for (let c = 0; c < o.ne; c++) {
          const x = d[o.k + c], limit = o.q.kind === 'diode' ? 0.1 : o.q.kind === 'rails' ? 1 : c === 1 ? 2 : 60;
          move = Math.max(move, Math.abs(x));
          if (x > limit || (x < -limit && round > 20)) share = Math.min(share, limit / Math.abs(x));
        }
        for (let r = 0; r < nc; r++) e[r] += share * d[r];
        if (move < 1e-7) break;
      }
      if (round === 200) throw Error('no solution at ' + (s / RATE).toFixed(6) + ' s');
      this.rounds = Math.max(this.rounds, round);
      evaluate();
      for (let q = 0; q < no; q++) { const f = i[q], c = this.reach[q]; if (f) for (let r = 0; r < n; r++) free[r] += c[r] * f; }
      const old = x2; x2 = x1; x1 = free; free = old;
      for (let m = 0; m < ids.length; m++) out[m][s] = x1[ids[m]] - base[m];
    }
    return { out, base };
  }

  // The operating point of the reference solver in the unknowns of this one: the currents of
  // the transformer windings are missing there.
  settle() {
    const x = Float64Array.from(this.rest.x), at = i => i < 0 ? 0 : x[i];
    for (const r of this.rest.rows) if (/^output transformer/.test(r.type)) {
      const single = r.type.endsWith('single ended'), [a, b, c] = r.n, i1 = (at(a) - at(b)) / r.windingOhmPerSide, i2 = single ? 0 : (at(c) - at(b)) / r.windingOhmPerSide;
      x[r.i] = i1; if (!single) x[r.j] = i2;
      x[r.m] = r.turnsHalfPrimaryToSecondary * (i1 - i2);
      const spk = single ? c : r.n[3]; x[spk] = 0;
    }
    return x;
  }
}

// Complex harmonics 1.. of a sine that began at rest, with a raised cosine over the last `periods` of it.
function harmonics(y, rate, hz, count, periods) {
  const length = Math.round(periods * rate / hz), from = y.length - length, h = [];
  for (let k = 1; k <= count; k++) {
    let re = 0, im = 0;
    for (let i = 0; i < length; i++) { const w = 1 - Math.cos(2 * Math.PI * i / length), p = 2 * Math.PI * k * hz * (from + i + 1) / rate; re += w * y[from + i] * Math.sin(p); im += w * y[from + i] * Math.cos(p); }
    h.push([2 * re / length, 2 * im / length]);
  }
  return h;
}
module.exports = { Waveform, harmonics, settingsOf, RATE };

if (require.main === module) {
  const path = require('path'), [root, id, volts, hz, ...rest] = process.argv.slice(2);
  process.argv[2] = path.resolve(root);
  const { partsOf, spec } = require('./amp-tables.js'), block = spec.blocks.find(b => b.id === id), over = {}, nodes = [];
  for (const a of rest) if (a.includes('=')) { const [k, v] = a.split('='); over[k] = isNaN(+v) ? v : +v; } else nodes.push(a);
  if (!nodes.length) nodes.push(block.taps.preampOut, 'spk');
  const w = new Waveform(block, spec.tubes, over, partsOf(block)), t = Date.now(), { out, base } = w.play(+volts, +hz, 0.08, nodes);
  console.log(`${w.n} unknowns, ${w.controls.length} controls, at most ${w.rounds} rounds, ${Date.now() - t} ms`);
  nodes.forEach((m, k) => {
    const h = harmonics(out[k], RATE, +hz, 8, Math.floor(0.04 * hz)).map(([a, b]) => Math.hypot(a, b));
    console.log(m.padEnd(8), 'rest', base[k].toFixed(3), 'from', (base[k] + Math.min(...out[k])).toFixed(3), 'to', (base[k] + Math.max(...out[k])).toFixed(3), 'fundamental', h[0].toFixed(4), 'V, harmonics dB', h.slice(1).map(x => (20 * Math.log10(x / h[0] + 1e-12)).toFixed(1)).join(' '));
  });
}
