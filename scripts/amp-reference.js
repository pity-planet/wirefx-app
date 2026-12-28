// Second opinion for the amplifier tests: solves a parts list in the frequency domain.
//
//   node scripts/amp-reference.js <project> <block> <node> [name=value ...] [hz ...]
//       gain in dB from the input jack to a node; values are 0 to 10 or the name of a choice
//   node scripts/amp-reference.js <project> <block> dc [name=value ...]
//       node voltages without signal
//
// Modified nodal analysis with every node of the amplifier in one matrix: damped Newton
// steps for the operating point, one complex linear solution per frequency for the
// response. It shares nothing with the C++ engine except the published tube equations.
// scripts/amp-tables.js uses it for the numbers that the specification does not hold.
'use strict';

const softplus = x => x > 40 ? x : Math.log1p(Math.exp(x));
const kT = 0.02585;

function triode(t, vp, vg) {
  const v = Math.max(vp, 0.01), e = v / t.kp * softplus(t.kp * (1 / t.mu + vg / Math.sqrt(t.kvb + v * v)));
  return 2 * Math.pow(e, t.ex) / t.kg1;
}
const gridCurrent = vg => 6e-4 * 0.12 * softplus(vg / 0.12);
function pentode(t, vp, vg, vs) {
  const s = Math.max(vs, 0.01), p = Math.max(vp, 0), e = s / t.kp * softplus(t.kp * (1 / t.mu + vg / s)), q = vg + s / t.mu;
  return [2 * Math.pow(e, t.ex) / t.kg1 * Math.atan(p / t.kvb), q > 0 ? Math.pow(q, 1.5) / t.kg2 * (1 + 0.6 * Math.exp(-p / 40)) : 0];
}
function jfet(r, vd, vg) {
  if (vg <= r.vp) return 0;
  const over = vg - r.vp, beta = r.idss / (r.vp * r.vp);
  return beta * (vd < over ? (2 * over - vd) * vd : over * over) * (1 + 0.01 * vd);
}
const slope = (f, x, h) => (f(x + h) - f(x - h)) / (2 * h);

const LAWS = {
  B: x => x, A: x => x <= 0.5 ? 0.3 * x : 0.15 + 1.7 * (x - 0.5), A20: x => x <= 0.5 ? 0.4 * x : 0.2 + 1.6 * (x - 0.5), A30: x => x <= 0.5 ? 0.6 * x : 0.3 + 1.4 * (x - 0.5),
  A5: x => (Math.pow(361, x) - 1) / 360, A10: x => (Math.pow(81, x) - 1) / 80,
};
LAWS.A15 = LAWS.A; LAWS.C = x => 1 - LAWS.A(1 - x);

// Complex numbers as [re, im] would be slow and long here: two real matrices instead.
function solveComplex(R, I, br, bi) {
  const n = br.length;
  for (let c = 0; c < n; c++) {
    let p = c, m = -1;
    for (let r = c; r < n; r++) { const q = R[r][c] ** 2 + I[r][c] ** 2; if (q > m) { m = q; p = r; } }
    if (m < 1e-60) throw Error('singular matrix');
    for (const a of [R, I, br, bi]) [a[p], a[c]] = [a[c], a[p]];
    const a = R[c][c], b = I[c][c], d = a * a + b * b;
    for (let r = c + 1; r < n; r++) {
      const x = R[r][c], y = I[r][c];
      if (x === 0 && y === 0) continue;
      const mr = (x * a + y * b) / d, mi = (y * a - x * b) / d;
      for (let k = c; k < n; k++) { const u = R[c][k], v = I[c][k]; R[r][k] -= mr * u - mi * v; I[r][k] -= mr * v + mi * u; }
      br[r] -= mr * br[c] - mi * bi[c]; bi[r] -= mr * bi[c] + mi * br[c];
    }
  }
  const xr = new Float64Array(n), xi = new Float64Array(n);
  for (let r = n - 1; r >= 0; r--) {
    let s = br[r], t = bi[r];
    for (let k = r + 1; k < n; k++) { s -= R[r][k] * xr[k] - I[r][k] * xi[k]; t -= R[r][k] * xi[k] + I[r][k] * xr[k]; }
    const a = R[r][r], b = I[r][r], d = a * a + b * b;
    xr[r] = (s * a + t * b) / d; xi[r] = (t * a - s * b) / d;
  }
  return [xr, xi];
}

class Reference {
  // rows: the values list of a block, settings: parameter -> 0..1 or name of a choice.
  constructor(rows, tubes, settings) {
    this.tubes = tubes; this.names = new Map([['0', -1]]);
    const at = n => { n = String(n); if (!this.names.has(n)) this.names.set(n, this.names.size - 1); return this.names.get(n); };
    at('in');
    const here = r => Object.entries(r.when || {}).every(([k, v]) => (Array.isArray(v) ? v : [v]).map(String).includes(String(settings[k])));
    this.rows = rows.filter(here).map(r => ({ ...r, n: r.nodes.map(at) }));
    for (const r of this.rows) if (r.control) {
      const m = /^(.*?)(_inv|_x)?$/.exec(r.control), x = settings[m[1]] === undefined ? 0.5 : settings[m[1]];
      r.f = LAWS[r.taper || 'B'](Math.min(1, Math.max(0, m[2] === '_inv' ? 1 - x : x)));
    }
    this.nodes = this.names.size - 1;
    let k = this.nodes; // one more unknown for every current that no voltage determines
    this.source = k++;
    for (const r of this.rows) {
      if (['supply', 'op-amp', 'ideal gain', 'inductor'].includes(r.type)) r.i = k++;
      if (r.type === 'output transformer, push-pull') { r.i = k++; r.j = k++; r.m = k++; }
      if (r.type === 'output transformer, single ended') { r.i = k++; r.m = k++; }
    }
    this.size = k;
    this.operate();
  }
  empty() { return Array.from({ length: this.size }, () => new Float64Array(this.size)); }
  value(x, i) { return i < 0 ? 0 : x[i]; }

  // Everything that is the same at rest and with signal. `w` = 0 gives the matrix at rest.
  stamp(R, I, w, x) {
    const g = (M, a, b, y) => { if (a >= 0) M[a][a] += y; if (b >= 0) M[b][b] += y; if (a >= 0 && b >= 0) { M[a][b] -= y; M[b][a] -= y; } };
    const gm = (a, b, c, d, y) => { for (const [r, s] of [[a, 1], [b, -1]]) if (r >= 0) { if (c >= 0) R[r][c] += s * y; if (d >= 0) R[r][d] -= s * y; } };
    const put = (M, r, c, y) => { if (r >= 0 && c >= 0) M[r][c] += y; };
    for (let i = 0; i < this.nodes; i++) R[i][i] += 1e-12;
    put(R, 0, this.source, 1); put(R, this.source, 0, 1);
    for (const r of this.rows) {
      const [a, b, c, d, e] = r.n;
      switch (r.type) {
        case 'resistor': g(R, a, b, 1 / r.value); break;
        case 'capacitor': g(I, a, b, w * r.value); break;
        case 'pot': g(R, a, b, 1 / (r.value * r.f + 1)); g(R, b, c, 1 / (r.value * (1 - r.f) + 1)); break;
        case 'rheostat': g(R, a, b, 1 / (r.value * r.f + 1)); break;
        case 'inductor': put(R, a, r.i, 1); put(R, r.i, a, 1); put(R, b, r.i, -1); put(R, r.i, b, -1); R[r.i][r.i] -= r.windingOhm || 1; I[r.i][r.i] -= w * r.value; break;
        case 'supply': put(R, a, r.i, 1); put(R, r.i, a, 1); break;
        case 'op-amp': put(R, c, r.i, 1); put(R, r.i, a, 1); put(R, r.i, b, -1); put(R, r.i, c, -1 / 2e5); put(I, r.i, c, -w / (2 * Math.PI * 3e6)); break;
        case 'ideal gain': put(R, b, r.i, 1); put(R, r.i, b, 1); put(R, r.i, a, -r.value); break;
        case 'clamp': break; // does not conduct at small signals
        case 'output transformer, push-pull': case 'output transformer, single ended': {
          const single = r.type.endsWith('single ended'), N = r.turnsHalfPrimaryToSecondary, ohm = r.windingOhmPerSide, leak = r.leakageHenry / 2;
          const [p1, ct, p2, spk] = single ? [a, b, -2, c] : [a, b, c, d];
          if (w === 0) { // the core shorts the secondary at rest
            g(R, p1, ct, 1 / ohm); if (!single) g(R, p2, ct, 1 / ohm); g(R, spk, -1, 2);
            for (const k of [r.i, r.j, r.m]) if (k !== undefined) R[k][k] = 1;
            break;
          }
          const half = (k, p, turns) => { put(R, k, p, 1); put(R, k, ct, -1); put(R, k, spk, -turns); R[k][k] -= ohm; I[k][k] -= w * leak; put(R, p, k, 1); put(R, ct, k, -1); put(R, spk, k, -turns); };
          half(r.i, p1, N); if (!single) half(r.j, p2, -N);
          put(R, spk, r.m, 1); put(R, r.m, spk, 1); I[r.m][r.m] -= w * r.primaryHenry / ((single ? 1 : 4) * N * N);
          break;
        }
        case 'triode': case 'pentode': {
          const t = this.tubes[r.value], M = r.parallel || 1, v = i => this.value(x, i);
          const [p, q, k] = r.n, vg = v(q) - v(k), vp = v(p) - v(k);
          const gg = slope(gridCurrent, vg, 1e-4) * M; g(R, q, k, gg + 1e-12); r.ig = gridCurrent(vg) * M - gg * vg;
          if (r.type === 'triode') {
            const gp = slope(y => triode(t, y, vg), vp, 1e-4) * M + 1e-9, m = slope(y => triode(t, vp, y), vg, 1e-4) * M;
            g(R, p, k, gp); gm(p, k, q, k, m); r.i0 = triode(t, vp, vg) * M - gp * vp - m * vg;
            r.op = { plateV: v(p), cathodeV: v(k), grid: vg, amps: triode(t, vp, vg) };
          } else {
            const s = r.n[3], vs = v(s) - v(k); r.i0 = 0; r.i1 = 0;
            [p, s].forEach((out, j) => {
              const f = (y0, y1, y2) => pentode(t, y0, y1, y2)[j], h = 1e-3;
              const gp = slope(y => f(y, vg, vs), vp, h) * M, m = slope(y => f(vp, y, vs), vg, h) * M, gs = slope(y => f(vp, vg, y), vs, h) * M;
              gm(out, k, p, k, gp + (j ? 0 : 1e-9)); gm(out, k, q, k, m); gm(out, k, s, k, gs + (j ? 1e-9 : 0));
              r[j ? 'i1' : 'i0'] = f(vp, vg, vs) * M - gp * vp - m * vg - gs * vs;
            });
            r.op = { plateV: v(p), cathodeV: v(k), grid: vg, amps: pentode(t, vp, vg, vs)[0], screenAmps: pentode(t, vp, vg, vs)[1] };
          }
          g(I, q, p, w * t.cgp * M); g(I, q, k, w * t.cgk * M); g(I, p, k, w * t.cpk * M);
          break;
        }
        case 'diode': { const u = Math.max(-0.9, Math.min(0.9, this.value(x, a) - this.value(x, b))), y = r.is * Math.exp(u / (r.n1 * kT)), s = y / (r.n1 * kT) + 1e-12; g(R, a, b, s); r.i0 = y - r.is - s * u; break; }
        case 'jfet': {
          const v = i => this.value(x, i), vd = v(a) - v(c), vg = v(b) - v(c), gd = slope(y => jfet(r, y, vg), vd, 1e-5) + 1e-9, m = slope(y => jfet(r, vd, y), vg, 1e-5);
          g(R, a, c, gd); gm(a, c, b, c, m); r.i0 = jfet(r, vd, vg) - gd * vd - m * vg;
          break;
        }
        default: throw Error('part type ' + r.type);
      }
    }
  }
  operate() {
    for (const r of this.rows) if (r.type === 'diode') r.n1 = r.n1 || r.emission;
    let x = new Float64Array(this.size);
    const none = () => new Float64Array(this.size);
    for (const part of [0.02, 0.1, 0.3, 0.6, 1]) for (let round = 0; round < 500; round++) {
      const R = this.empty(), I = this.empty(), b = none();
      this.stamp(R, I, 0, x);
      const flow = (from, to, i) => { if (from >= 0) b[from] -= i; if (to >= 0) b[to] += i; };
      for (const r of this.rows) {
        if (r.type === 'supply') b[r.i] = r.value * part;
        if (r.type === 'triode' || r.type === 'pentode') { flow(r.n[0], r.n[2], r.i0); flow(r.n[1], r.n[2], r.ig); if (r.type === 'pentode') flow(r.n[3], r.n[2], r.i1); }
        if (r.type === 'diode') flow(r.n[0], r.n[1], r.i0);
        if (r.type === 'jfet') flow(r.n[0], r.n[2], r.i0);
      }
      const [y] = solveComplex(R, this.empty(), b, none());
      let move = 0;
      for (let i = 0; i < this.nodes; i++) move = Math.max(move, Math.abs(y[i] - x[i]));
      const share = move > 40 ? 40 / move : 1;
      for (let i = 0; i < this.size; i++) x[i] += share * (y[i] - x[i]);
      if (move < 1e-7) break;
      if (round === 499 && part === 1) throw Error('no operating point, still moving by ' + move + ' V');
    }
    this.x = x;
    this.stamp(this.empty(), this.empty(), 0, x);
  }
  volts(node) { const i = this.names.get(node); if (i === undefined) throw Error('no node ' + node); return this.value(this.x, i); }
  gainDb(node, hz) {
    const R = this.empty(), I = this.empty(), br = new Float64Array(this.size), bi = new Float64Array(this.size);
    this.stamp(R, I, 2 * Math.PI * hz, this.x);
    br[this.source] = 1;
    const [xr, xi] = solveComplex(R, I, br, bi), i = this.names.get(node);
    if (i === undefined) throw Error('no node ' + node);
    return 20 * Math.log10(Math.hypot(xr[i], xi[i]) + 1e-30);
  }
}

// Settings of a block as the solver takes them: 0..1, or the name of a choice.
function settingsOf(block, over = {}) {
  const s = {};
  for (const p of block.params) s[p.id] = p.choices ? p.choices[p.def] : p.unit === 'onOff' ? p.def : p.def / 10;
  for (const k in over) { const p = block.params.find(q => q.id === k); if (!p) throw Error(block.id + ' has no ' + k); s[k] = p.choices ? (typeof over[k] === 'number' ? p.choices[over[k]] : over[k]) : p.unit === 'onOff' ? +over[k] : over[k] / 10; }
  return s;
}
function reference(block, tubes, over, rows = block.values) {
  return new Reference(rows.map(r => r.type === 'diode' ? { ...r, emission: r.n } : r), tubes, settingsOf(block, over));
}
module.exports = { reference, settingsOf };

if (require.main === module) {
  const fs = require('fs'), path = require('path'), [root, id, node, ...rest] = process.argv.slice(2);
  const spec = JSON.parse(fs.readFileSync(path.join(root, 'research/specs/amp.json'), 'utf8')), block = spec.blocks.find(b => b.id === id);
  const over = {}, hz = [];
  for (const a of rest) if (a.includes('=')) { const [k, v] = a.split('='); over[k] = isNaN(+v) ? v : +v; } else hz.push(+a);
  const r = reference(block, spec.tubes, over);
  if (node === 'dc') for (const n of r.names.keys()) console.log(n.padEnd(12), r.volts(n).toFixed(3));
  else for (const f of hz.length ? hz : [82, 250, 700, 2000, 5000]) console.log(String(f).padStart(6), 'Hz', r.gainDb(node, f).toFixed(3), 'dB');
}
