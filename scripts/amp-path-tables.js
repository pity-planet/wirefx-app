// Writes the paths of the amplifiers without a netlist and the numbers their tests compare with.
//
//   node scripts/amp-path-tables.js <project>
//
// From research/specs/amp.json (blocks with netlist: false) and scripts/amp-path-trims.json:
//   Source/dsp/effects/amp/PathTables.cpp   the blocks, in the order of the specification
//   Tests/AmpTestPathData.h                 what the specification expects of them
//
// Every number of an element is read from the specification. What it leaves open is
// decided in PATHS below, one entry per block, and said in the block's note.
const fs = require('fs'), path = require('path');
const root = process.argv[2];
const spec = JSON.parse(fs.readFileSync(path.join(root, 'research/specs/amp.json'), 'utf8'));
const trimFile = path.join(root, 'scripts/amp-path-trims.json');
const trims = fs.existsSync(trimFile) ? JSON.parse(fs.readFileSync(trimFile, 'utf8')) : {};
const head = 'Written by scripts/amp-path-tables.js from research/specs/amp.json: change those, not this file.';

const str = s => { if (/[^\x20-\x7e]/.test(s)) throw Error('not plain ASCII: ' + s); return JSON.stringify(s); };
const num = x => {
  if (typeof x !== 'number' || !isFinite(x)) throw Error('not a number: ' + x);
  const s = String(+x.toPrecision(9));
  return /[.e]/.test(s) ? s : s + '.0';
};
const nums = list => list.map(num).join(', ');
const farad = s => parseFloat(s) * { p: 1e-12, n: 1e-9, u: 1e-6 }[/[pnu]/.exec(s)[0]];
const ohm = s => parseFloat(s) * (/k/.test(s) ? 1e3 : /M/.test(s) ? 1e6 : 1);
const dBu = x => 20 * Math.log10(0.774597 * Math.SQRT2) + x;         // peak of a sine, in dB above 1 V

// --- sections: the analogue one the specification means ------------------------------------
// Checked against its lists: a peak is centred on f; a shelf has 90 % of its decibels at f,
// which puts its middle at modelCornerHz.
function size(type, f, corner, q, db) {
  const A = 10 ** (db / 40), r = Math.sqrt(A) / q, w = f / corner, s = w * w;
  const [n2, n1, n0, d2, d1, d0] = type === 'peak' ? [1, A / q, 1, 1, 1 / (A * q), 1] : type === 'lowshelf' ? [A, A * r, A * A, A, r, 1] : [A * A, A * r, A, 1, r, A];
  return 10 * Math.log10(((n0 - n2 * s) ** 2 + n1 * n1 * s) / ((d0 - d2 * s) ** 2 + d1 * d1 * s));
}
// Middle of a shelf that has 90 % of its decibels at f.
function shelfCorner(type, f, q, db) {
  let lo = f / 50, hi = f * 50;
  for (let i = 0; i < 80; ++i) { const m = Math.sqrt(lo * hi), more = Math.abs(size(type, f, m, q, db)) > 0.9 * Math.abs(db); if ((type === 'highshelf') === more) lo = m; else hi = m; }
  return +Math.sqrt(lo * hi).toPrecision(5);
}

// --- transformers ----------------------------------------------------------------------------
// Flux at which the magnetising current has doubled, such that a sine of `level` dBu at `hz`
// comes out 1 dB weaker than a quiet one. Worked out here with small steps of its own.
function flux(lowCorner, level, hz) {
  const peak = 10 ** (dBu(level) / 20), w = 2 * Math.PI * lowCorner, n = 4000, h = 1 / (hz * n);
  const gain = limit => {
    let f = -peak / (2 * Math.PI * hz), re = 0, im = 0, plain = f, re0 = 0, im0 = 0;
    const slope = (x, y) => x - w * y * (1 + (y / limit) ** 6);
    for (let i = 0; i < 24 * n; ++i) {
      const p = 2 * Math.PI * i / n, x0 = peak * Math.sin(p), x1 = peak * Math.sin(p + 2 * Math.PI / n);
      const k = slope(x0, f), v = slope(x1, f + h * k); f += h * (k + v) / 2;
      const a = x0 - w * plain, b = x1 - w * (plain + h * a); plain += h * (a + b) / 2;
      if (i >= 23 * n) { const y = slope(x1, f), z = x1 - w * plain, q = p + 2 * Math.PI / n; re += y * Math.sin(q); im += y * Math.cos(q); re0 += z * Math.sin(q); im0 += z * Math.cos(q); }
    }
    return 20 * Math.log10(Math.hypot(re, im) / Math.hypot(re0, im0));
  };
  let lo = 1e-4, hi = 10; // far too small a flux makes the steps blow up: not a number counts as too small
  for (let i = 0; i < 40; ++i) { const m = Math.sqrt(lo * hi); if (gain(m) >= -1) hi = m; else lo = m; }
  return +Math.sqrt(lo * hi).toPrecision(5);
}

// --- tubes -----------------------------------------------------------------------------------
// Load line of a 12AX7 with 100k at the plate, solved by halving: what the curves of the
// engine are compared with. Output against input, both as volts at the plate.
const twelve = spec.tubes['12AX7'];
const halve = (f, a, b) => { const up = f(b) > f(a); for (let i = 0; i < 100; ++i) { const m = (a + b) / 2; if ((f(m) > 0) === up) b = m; else a = m; } return (a + b) / 2; };
const soft = x => x > 40 ? x : Math.log1p(Math.exp(x));
const current = (g, v) => v <= 0 ? 0 : 2 / twelve.kg1 * (v / twelve.kp * soft(twelve.kp * (1 / twelve.mu + g / Math.sqrt(twelve.kvb + v * v)))) ** twelve.ex;
function plate(up, down, bias, feedbackDb = 0) {
  const rest = halve(v => current(bias, v) - up / 1e5, 1, 900), supply = rest + up;
  const volts = g => halve(v => v + 1e5 * current(g, v) - supply, 0, supply);
  if (rest - down < 5) throw Error('no such stage: ' + [up, down, bias]);
  const top = halve(g => rest - down - volts(g), bias, 30), slope = (volts(bias - 1e-3) - volts(bias + 1e-3)) / 2e-3;
  const open = u => rest - volts(top - 0.12 * soft((top - bias - u / slope) / 0.12)), at0 = open(0), loop = 10 ** (feedbackDb / 20);
  return x => { if (loop === 1) return open(x) - at0; const u = halve(u => (u + (loop - 1) * (open(u) - at0)) / loop - x, -Math.abs(x) * loop - 1, Math.abs(x) * loop + 1); return open(u) - at0; };
}

// --- expected sizes in dB of what the lists of the specification leave out ------------------------
const butterworth = (order, x) => -10 * Math.log10(1 + x ** (2 * order));                       // low-pass; x: frequency by corner
const audio = (lo, hi, x, middle = 0.15) => { const a = lo === null ? 0 : 10 ** (lo / 20), b = 10 ** (hi / 20); return 20 * Math.log10(a + (b - a) * (x === 1 ? 1 : x === 0 ? 0 : middle)); };
// Treble, bass and middle network by its nodes: top of the treble pot, behind the slope
// resistor, top of the bass pot, top and wiper of the middle pot.
function network(v, t, b, m, hz) {
  const w = 2 * Math.PI * hz, G = [...Array(5)].map(() => [...Array(6)].map(() => [0, 0]));
  const join = (p, q, re, im) => { for (const [i, k] of [[p, q], [q, p]]) if (i < 5) { G[i][i][0] += re; G[i][i][1] += im; if (k < 5) { G[i][k][0] -= re; G[i][k][1] -= im; } else if (k === 5) { G[i][5][0] += re; G[i][5][1] += im; } } };
  const source = 5, ground = 6, ohms = (p, q, x) => join(p, q, 1 / Math.max(1, x), 0), farads = (p, q, x) => join(p, q, 0, w * x);
  farads(source, 0, v.ct); ohms(source, 1, v.rs); farads(1, 2, v.cb); farads(1, 4, v.cm);
  ohms(0, 2, v.t); ohms(2, 3, v.b * b); ohms(3, 4, v.m * (1 - m)); ohms(4, ground, v.m * m);
  const mul = (a, c) => [a[0] * c[0] - a[1] * c[1], a[0] * c[1] + a[1] * c[0]], over = (a, c) => { const d = c[0] ** 2 + c[1] ** 2; return mul(a, [c[0] / d, -c[1] / d]); };
  for (let i = 0; i < 5; ++i) for (let k = 0; k < 5; ++k) if (k !== i) { const f = over(G[k][i], G[i][i]); for (let c = i; c < 6; ++c) { const x = mul(f, G[i][c]); G[k][c] = [G[k][c][0] - x[0], G[k][c][1] - x[1]]; } }
  const at = i => over(G[i][5], G[i][i]), top = at(0), low = at(2);
  return 20 * Math.log10(Math.hypot(low[0] + t * (top[0] - low[0]), low[1] + t * (top[1] - low[1])));
}

// --- one block at a time ------------------------------------------------------------------------
class Path {
  constructor(b) {
    this.b = b; this.used = new Set(); this.rows = []; this.arrays = []; this.checks = { filters: [], clips: [], dynamics: [], transformers: [] };
    this.controls = b.params.map(p => ({ ...p }));
    this.name = 'k' + b.name.replace(/[^A-Za-z0-9]/g, '');
  }
  index(id) { const i = this.controls.findIndex(c => c.id === id); if (i < 0) throw Error(this.b.id + ': no control ' + id); return i; }
  control(id) { return this.controls[this.index(id)]; }
  add(c) { this.controls.push(c); return this; }
  el(name) {
    const v = this.b.values.find(x => x.name === name && !this.used.has(x));
    if (!v) throw Error(this.b.id + ': no element ' + name);
    this.used.add(v); return v;
  }
  row(text) { this.rows.push('    ' + text + ','); return this; }
  list(values) { const n = this.name + 'Steps' + (this.arrays.length + 1); this.arrays.push(`constexpr double ${n}[] = { ${nums(values)} };`); return n; }

  // An element alone with these controls: decibels at some frequencies.
  expect(name, set, pts) { this.checks.filters.push({ name, set: set.map(([id, x]) => [this.index(id), x]), pts }); return this; }
  level(name, set, db) { return this.expect(name, set, [100, 1000, 5000].map(f => [f, db])); }
  corner(name, set, type, order, f) { return this.expect(name, set, [f / 2, f, 2 * f].filter(x => x <= 10000).map(x => [x, butterworth(order, type === 'lowpass' ? x / f : f / x)])); }

  // The pot of a gain or volume control: 15 % at half travel, or 10 % where the maker gives the middle.
  volume(name, id, lo = null, hi = 0) {
    const c = this.control(id);
    if (c.taper !== 'A') throw Error(this.b.id + ': taper of ' + id);
    for (const x of [0, 0.5, 1]) if (x || lo !== null) this.level(name, [[id, c.min + x * (c.max - c.min)]], audio(lo, hi, x));
    return this.row(`gain (${str(name)}, pot (${this.index(id)}, ${lo === null ? 'kSilent' : num(lo)}, ${num(hi)}))`);
  }
  gain(name) {
    const v = this.el(name), i = this.index(v.control), c = this.controls[i];
    for (const x of [0, 0.5, 1]) this.level(name, [[v.control, c.min + x * (c.max - c.min)]], c.unit === 'decibel' ? v.db[0] + x * (v.db[1] - v.db[0]) : x === 0.5 && v.centre !== undefined ? v.centre : audio(...v.db, x));
    if (c.unit === 'decibel') return this.row(`gain (${str(name)}, turn (${i}, ${nums(v.db)}))`);
    if (c.taper !== 'A') throw Error(this.b.id + ': taper of ' + v.control);
    const middle = v.centre !== undefined ? ', Way::audio10' : '';
    if (middle && Math.abs(v.db[1] - 20 - v.centre) > 0.01) throw Error(this.b.id + ': middle of ' + name);
    return this.row(`gain (${str(name)}, pot (${i}, ${nums(v.db)}${middle}))`);
  }
  // Decibels of a filter by its control.
  range(v, natural) {
    const i = this.index(v.control), c = this.controls[i], [lo, hi] = v.db;
    if (c.unit === 'decibel') { if (c.min !== lo || c.max !== hi) throw Error(this.b.id + ': range of ' + v.name); return [`turn (${i}, ${nums(v.db)})`, lo, hi]; }
    if (lo < 0 && hi > 0) return [`turn (${i}, ${nums(v.db)}, ${num((c.def - c.min) / (c.max - c.min))})`, lo, hi]; // flat where the control stands by itself
    if (natural) return [`turn (${i}, ${nums(v.db)})`, lo, hi];
    const most = lo === 0 ? hi : lo;                                 // an effect: none at the bottom, all of it at the top
    return [`turn (${i}, 0.0, ${num(most)})`, 0, most];
  }
  filter(name, o = {}) {
    const v = this.el(name), kind = { peak: 'peak', lowshelf: 'lowShelf', highshelf: 'highShelf' }[v.type];
    const fixed = v.db[0] === v.db[1], point = (this.b.checks.find(c => c.what === 'filters') || { points: [] }).points.find(p => p.filter === name);
    let hz, at = null;
    if (v.freqControl) { const c = this.control(v.freqControl); if (c.min !== v.f[0] || c.max !== v.f[1]) throw Error('range of ' + name); hz = `turn (${this.index(v.freqControl)}, ${nums(v.f)})`; at = v.freqControl; }
    else if (Array.isArray(v.f)) { at = o.by || v.control; hz = `steps (${this.index(at)}, ${this.list(v.f.map(x => x || 0))})`; }
    else if (o.moves) hz = `steps (${this.index(o.moves.by)}, ${this.list([v.modelCornerHz, shelfCorner(v.type, o.moves.to, v.q, Math.max(...v.db))])})`;
    else hz = `at (${num(v.type === 'peak' ? v.f : v.modelCornerHz)})`;
    let db, lo, hi;
    if (fixed) { db = `at (${num(v.db[0])})`; hi = v.db[0]; }
    else if (o.stepped) { hi = v.db[1]; db = `steps (${this.index(at)}, ${this.list(v.f.map(x => x ? hi : 0))})`; }
    else [db, lo, hi] = this.range(o.gainBy ? { ...v, control: o.gainBy } : v, o.natural);
    // The place a switch moves it to: 90 % of its decibels are there.
    if (o.moves) this.expect(name, [[v.control, this.control(v.control).max], [o.moves.by, 1]], [[o.moves.to, 0.9 * hi]]);
    this.row(`${kind} (${str(name)}, ${hz}, ${num(v.q)}, ${db})${o.notch ? `.notch (${nums(o.notch)})` : ''}`);
    if (point) {
      // "maximum" is the upper end of the control; "full effect" the end that is not flat.
      const turned = o.natural ? this.control(v.control).min : fixed ? null : this.control(o.gainBy || v.control).max;
      const f = [].concat(point.atHz), e = [].concat(point.expectDb);
      const flip = fixed && v.db[0] < 0 ? -1 : 1;                    // the list gives the size of a fixed cut
      f.forEach((x, k) => {
        const set = []; if (!fixed) set.push([this.index(o.gainBy || v.control), turned]);
        if (v.freqControl) set.push([this.index(v.freqControl), k === 0 ? v.f[0] : v.f[1]]);
        const pts = [[x, flip * e[k]]];
        if (point.octaveBelowDb !== undefined) pts.unshift([x / 2, flip * point.octaveBelowDb]);
        if (point.octaveAboveDb !== undefined) pts.push([2 * x, flip * point.octaveAboveDb]);
        // A swept band is listed at its centre only: an octave beside it by the analogue section.
        if (pts.length === 1 && v.type === 'peak' && Math.abs(size('peak', x, x, v.q, hi) - e[k]) < 0.01) pts.unshift([x / 2, size('peak', x / 2, x, v.q, hi)]), 2 * x <= 10000 && pts.push([2 * x, size('peak', 2 * x, x, v.q, hi)]);
        this.checks.filters.push({ name, set, pts });
      });
    }
    // What the list has no points for: worked out here with the analogue section.
    else {
      const steps = Array.isArray(v.f) && !v.freqControl ? v.f : [v.f];
      steps.forEach((f, k) => { if (!f) return; const set = [[this.index(o.gainBy || v.control), o.stepped ? k : this.control(o.gainBy || v.control).max]]; if (!o.stepped && steps.length > 1) set.push([this.index(at), k]);
        this.checks.filters.push({ name, set, pts: [f / 2, f, 2 * f].map(x => [x, size(v.type, x, f, v.q, hi)]) }); });
    }
    return this;
  }
  // A shelf that the specification only has in words: so many decibels above f, by a switch.
  shelf(name, id, f, db) {
    const q = 0.707, corner = shelfCorner('highshelf', f, q, Math.max(...db.map(Math.abs)));
    const i = this.index(id);
    this.row(`highShelf (${str(name)}, at (${num(corner)}), ${num(q)}, steps (${i}, ${this.list(db)}))`);
    db.forEach((x, k) => { if (x) this.checks.filters.push({ name, set: [[i, k]], pts: [[f / 2, size('highshelf', f / 2, corner, q, x)], [f, 0.9 * x], [2 * f, size('highshelf', 2 * f, corner, q, x)]] }); });
    return this;
  }
  switched(name, id, db) { if (this.b.values.some(v => v.name === name && !this.used.has(v))) this.el(name); db.forEach((x, k) => this.level(name, [[id, k]], x)); return this.row(`gain (${str(name)}, steps (${this.index(id)}, ${this.list(db)}))`); }
  // What a curve has to do: gain at the ends of its control, limits in volts.
  limit(name, o) { this.checks.clips.push({ name, param: -1, lo: 0, hi: 0, gain: [0, 0], up: 0, down: 0, span: 0, hz: 1000, ...o }); return this; }
  rails(name, knee, bend, suffix = '') {
    const v = this.el(name), g = v.gainDb || 0;
    this.limit(name, { gain: [g, g], up: v.volts, down: v.volts });
    return this.row(`clip (${str(name)}, at (${num(g)}), ${nums([v.volts, v.volts, knee, bend])})${suffix}`);
  }
  power(knee, bend, step = null) {
    const v = this.b.values.find(x => x.element === 'power'); this.used.add(v);
    this.limit(v.name, { gain: [v.gainDb, v.gainDb], up: v.railVolts, down: v.railVolts, watts: this.b.checks.find(c => c.what === 'clipping levels').points.find(p => p.element === v.name).sinePowerWatt, load: v.loadOhm });
    return this.row(`power (${str(v.name)}, ${nums([v.gainDb, v.railVolts, v.loadOhm, knee, bend, ...(step || [])])})`);
  }
  transformer(name, dbu, hz, ratio, after) {
    const v = this.el(name), m = /at \+(\d+) dBu, (\d+) Hz/.exec(v.saturationNote);
    if (!m || +m[1] !== dbu || +m[2] !== hz) throw Error(this.b.id + ': ' + v.saturationNote);
    if (after) this.row(`gain ("", at (${num(-20 * Math.log10(ratio))}))`);
    this.row(`transformer (${str(name)}, ${nums([v.lowCorner, v.highCorner, flux(v.lowCorner, dbu, hz)])})`);
    if (!after) this.row(`gain ("", at (${num(20 * Math.log10(ratio))}))`);
    this.checks.transformers.push({ name, dbu, hz, low: v.lowCorner, high: v.highCorner });
    return this;
  }
  // Threshold in dB above 1 V peak at both ends of the control.
  compressor(name, id, from, to, makeup, level, suffix = '') {
    const v = this.el(name), c = this.control(id), most = v.maxReductionDb || 40;
    this.checks.dynamics.push({ name, param: this.index(id), value: c.unit === 'decibel' ? (c.min + c.max) / 2 : c.max, threshold: c.unit === 'decibel' ? (from + to) / 2 : to, ratio: v.ratio, attack: v.attackMs, release: v.releaseMs, most, gate: suffix ? this.index('limiter') : -1 });
    return this.row(`compressor (${str(name)}, turn (${this.index(id)}, ${nums([from, to])}), ${nums([v.ratio, v.attackMs, v.releaseMs, most, makeup, level])})${suffix}`);
  }
}
const swing = v => /\+(\d+) \/ -(\d+) V/.exec(v.volts).slice(1).map(Number);

// Supplies, operating points, places of the volume controls and the like: ours.
const PATHS = {
  'amp.lift-and-shape': p => p.gain('Boost').filter('Character, upper lift').filter('Character, air').filter('Bass').filter('Mid').filter('Treble')
    .rails('Output stage', 0.95, 2),

  'amp.valve-di': p => {
    const v = p.el('First triode'), [up, down] = swing(v), w = p.el('Second triode as output driver');
    p.row(`triode ("First triode", at (${num(v.gainDb)}), ${nums([up, down, v.biasVolts])})`).limit('First triode', { gain: [v.gainDb, v.gainDb], up: down, down: up });
    p.filter('Bass boost').filter('Treble boost').volume('Output level', 'output');
    p.row(`triode ("Second triode as output driver", at (${num(w.gainDb)}), 75.0, 135.0, -1.8).flip()`).limit('Second triode as output driver', { gain: [w.gainDb, w.gainDb], up: 75, down: 135 });
    p.transformer('Output transformer', 16, 40, 10, true);
    const c = p.el('Low cut');
    p.row(`highpass ("Low cut", at (${num(c.f)}), ${c.order}).when (${p.index('lowcut')}, 2)`).corner('Low cut', [['lowcut', 1]], 'highpass', c.order, c.f).level('Low cut', [['lowcut', 0]], 0);
    p.note = ['The output control sits between the tone controls and the second tube, so that it also drives the transformer.'];
  },

  'amp.rack-rigid': p => { p.gain('Volume').filter('Contour').filter('Bass').filter('Low mid').filter('High mid').filter('Treble')
    .rails('Boost stage', 0.7, 2).volume('Master', 'master').power(0.95, 2);
    p.note = ['The boost stage adds 15 dB behind the tone controls: from a gain of about 3 on it clips by itself, so the gain starts at 2.']; },

  'amp.little-four-band': p => {
    p.gain('Gain').filter('Modern filter');
    const v = p.el('Vintage filter');
    p.row(`lowpass ("Vintage filter", octaves (${p.index(v.control)}, ${nums(v.f)}), ${v.order})`);
    for (const x of [0, 0.5, 1]) p.corner('Vintage filter', [[v.control, 10 * x]], 'lowpass', v.order, v.f[0] * (v.f[1] / v.f[0]) ** x);
    p.filter('Low').filter('Mid low').filter('Mid high').filter('High').rails('Preamp', 0.95, 2).volume('Master', 'master').power(0.95, 2);
  },

  'amp.definition-650': p => {
    p.gain('Gain').filter('Character, low').filter('Character, middle').filter('Character, high');
    p.compressor('Compressor / limiter', 'comp', dBu(10), dBu(10) - 36, 0, 0); // the peak lamp lights at +10 dBu; all 24 dB are used there
    p.filter('Bass').filter('Middle', { notch: [-18, 10] }).filter('Treble').filter('Bright');
    const v = p.el('Drive'), i = p.index('drive'), mode = p.index('mode');
    if (!/below 350 Hz stays clean/.test(v.note)) throw Error('drive');
    p.row(`split ("Drive", 350.0, 1)`).row(`pour (1, turn (${p.index('boost')}, 0.0, 1.0))`).row(`gain ("Drive", turn (${i}, ${nums(v.gainDb)}))`)
      .row(`triode ("Drive", at (0.0), 60.0, 110.0, -1.4, 10.0).when (${mode}, 2)`).row(`clip ("Drive", at (0.0), 8.0, 8.0, 0.6, 2.0).when (${mode}, 1)`).row('pour (1)');
    p.limit('Drive', { param: i, lo: 0, hi: 34, gain: v.gainDb, up: 10, down: 10 * 60 / 110, with: [[mode, 1]] }).limit('Drive', { param: i, lo: 0, hi: 34, gain: v.gainDb, up: 8, down: 8, with: [[mode, 0]] });
    p.volume('Volume', 'volume').power(0.95, 2);
    p.note = ['The drive ends at 10 V with the tube and at 8 V without. Lows below 350 Hz leave through a fourth-order split.'];
  },

  'amp.brick-tube-750': p => {
    const v = p.el('First triode'), [up, down] = swing(v);
    p.row(`triode ("First triode", at (${num(v.gainDb)}), ${nums([up, down])}, -1.8)`).limit('First triode', { gain: [v.gainDb, v.gainDb], up: down, down: up });
    p.gain('Gain');
    const c = p.el('Overdrive cascade'), i = p.index('overdrive'), m = /(\d+) nF coupling, (\d+)k grid leak/.exec(c.kind), only = `.when (${p.index('channel')}, 2)`;
    p.row(`triode ("Overdrive cascade", pot (${i}, ${num(c.gainDb[0] - 12)}, ${num(c.gainDb[1] - 12)}), 60.0, 120.0, -1.5, 24.0).flip().direct()${only}`)
      .row(`triode ("Overdrive cascade", at (12.0), 50.0, 130.0, -1.8, 13.0).coupled (${num(m[1] * 1e-9)}, ${num(m[2] * 1e3)})${only}`);
    p.limit('Overdrive cascade', { param: i, lo: 0, hi: 10, gain: c.gainDb, up: 13, down: 5, with: [[p.index('channel'), 1]] });
    const t = p.el('Passive network');
    p.row(`ladder ("Passive network", ${p.index('treble')}, ${p.index('bass')}, ${p.index('passivemid')}, ${nums([ohm(t.rs), farad(t.ct), farad(t.cb), farad(t.cm), ohm(t.t), ohm(t.b), ohm(t.m)])})`);
    const parts = { rs: ohm(t.rs), ct: farad(t.ct), cb: farad(t.cb), cm: farad(t.cm), t: ohm(t.t), b: ohm(t.b), m: ohm(t.m) };
    for (const [a, b, c] of [[5, 5, 5], [10, 0, 0], [0, 10, 0], [0, 0, 10], [10, 10, 10], [2, 7, 3]]) for (const f of [[50, 200, 600], [1200, 3000, 8000]])
      p.expect('Passive network', [['treble', a], ['bass', b], ['passivemid', c]], f.map(x => [x, network(parts, a / 10, b / 10, c / 10, x)]));
    p.filter('Active mid').volume('Volume', 'volume').power(0.8, 3);
    p.oversampling = 8;                                              // 40 dB more in two tubes
    p.note = ['The overdrive ends at 13 V whatever the gain control says, so it keeps its own level; its second tube is biased towards cut-off by loud notes through the 22 nF capacitor.'];
  },

  'amp.blue-line-360': p => {
    p.volume('Gain', 'gain');
    const v = p.el('Input transistors');
    p.row(`bipolar ("Input transistors", at (${num(v.gainDb / 2)}), ${num(v.volts)}, 1.3, 3.0)`).row(`bipolar ("Input transistors", at (${num(v.gainDb / 2)}), ${num(v.volts)}, 1.3, 3.0).flip()`);
    p.limit('Input transistors', { gain: [v.gainDb, v.gainDb], up: v.volts / 1.3, down: v.volts });
    p.filter('Bright').filter('Bass').filter('Treble').filter('Stepped middle filter', { gainBy: 'effect', by: 'variamp' }).volume('Master', 'master').power(0.95, 2, [0.05, 0.25]);
    p.note = ['The gain control sits ahead of the first transistor. Bass and treble are flat at 7 and 5. The two halves of the power amplifier take over from each other with a step of 50 mV.'];
  },

  'amp.dark-seven': p => {
    p.add({ id: 'lomidfreq', name: 'Low mid frequency', unit: 'choice', min: 0, max: 1, def: 0, choices: ['500 Hz', '1 kHz'] }).add({ id: 'himidfreq', name: 'High mid frequency', unit: 'choice', min: 0, max: 1, def: 0, choices: ['1.5 kHz', '3 kHz'] });
    p.row('keep (1)');
    const j = p.el('JFET booster');
    // J201: 0.6 mA, pinch-off -0.8 V.
    p.row(`jfet ("JFET booster", ${nums([j.gainDb, j.volts, 4, ohm(j.sourceResistor), farad(j.sourceCap), 0.6e-3, -0.8])})`).limit('JFET booster', { gain: [j.gainDb, j.gainDb], span: j.volts });
    p.filter('Pre-shape');
    const d = p.el('Drive stage'), m = /(\d+)k \/ \(([\d.]+)k/.exec(d.gainFormula), roll = 1 / (2 * Math.PI * m[1] * 1e3 * 220e-12);
    if (!/220 pF across 220k: 3.3 kHz/.test(d.highCut) || Math.abs(roll - 3300) > 50) throw Error('drive stage');
    p.row(`gain ("Drive stage", feedback (${p.index('drive')}, ${num(m[1] * 1e3)}, ${num(m[2] * 1e3)}), ${num(roll)})`);
    p.checks.gains = [{ name: 'Drive stage', param: p.index('drive'), lo: 0, hi: 10, db: d.db, hz: 100, corner: roll }];
    if (!/boost 8 dB above 2.5 kHz/.test(p.el('Attack').positions)) throw Error('attack');
    p.shelf('Attack', 'attack', 2500, [-8, 0, 8]);
    const g = p.el('Grunt').positions.match(/[\d.]+ nF/g).map(farad), c = p.el('CMOS clipper'), k = /(\d+)k and (\d+) pF feedback, ([\d.]+)k input/.exec(c.kind);
    p.row(`inverter ("CMOS clipper", steps (${p.index('grunt')}, ${p.list(g)}), ${nums([9, 4.7, k[3] * 1e3, k[1] * 1e3, k[2] * 1e-12])})`);
    p.limit('CMOS clipper', { gain: [c.gainDb, c.gainDb], span: 9, inverter: { rin: k[3] * 1e3, rf: k[1] * 1e3, cf: k[2] * 1e-12, cin: g, param: p.index('grunt') } });
    const l = p.el('Post filters');
    p.row(`lowpass ("Post filters", at (${num(l.f)}), ${l.order})`).corner('Post filters', [], 'lowpass', l.order, l.f).volume('Level', 'level');
    const b = p.el('Blend');
    p.row(`blend ("Blend", 1, turn (${p.index(b.control)}, 0.0, 1.0))`);
    p.filter('Low').filter('Low mid', { by: 'lomidfreq' }).filter('High mid', { by: 'himidfreq' }).filter('High');
    // Speaker voicing: only a parameter in the specification. The height of the bump is ours.
    if (!/fourth-order low-pass at 4.5 kHz and a 90 Hz bump/.test(p.control('cab').note)) throw Error('cab');
    p.row(`peak ("Speaker voicing", at (90.0), 1.0, steps (${p.index('cab')}, ${p.list([0, 4])}))`).row(`lowpass ("Speaker voicing", at (4500.0), 4).when (${p.index('cab')}, 2)`);
    p.expect('Speaker voicing', [['cab', 1]], [90, 1000, 9000].map(x => [x, size('peak', x, 90, 1, 4) + butterworth(4, x / 4500)])).level('Speaker voicing', [['cab', 0]], 0);
    p.note = ['The middle bands have two frequencies each, as published, chosen by a switch of their own. The bump of the speaker voicing is 4 dB. The treble switch cuts as much as it boosts.'];
  },

  'amp.gain-hammer': p => {
    p.gain('Gain').filter('Bass').filter('Mid').filter('Treble');
    const v = p.el('Adaptive gain shaping'), i = p.index('gain'), only = `.when (${p.index('ags')}, 2)`;
    if (!/pre-emphasis at 800 Hz, soft clip, treble cut from 6 kHz down to 2.5 kHz/.test(v.kind)) throw Error('ags');
    const lift = 6, rest = v.gainDb[1] - size('peak', 1000, 800, 0.7, lift) + 10 * Math.log10(1 + (1000 / 2500) ** 2);
    p.row(`gain ("Adaptive gain shaping", turn (${i}, 0.0, ${num(rest)}))${only}`).row(`peak ("Adaptive gain shaping", at (800.0), 0.7, turn (${i}, 0.0, ${num(lift)}))${only}`)
      .row(`clip ("Adaptive gain shaping", at (0.0), ${nums([v.volts, v.volts, 0.3, 3])})${only}`).row(`lowpass ("Adaptive gain shaping", octaves (${i}, 6000.0, 2500.0), 1)${only}`);
    p.limit('Adaptive gain shaping', { param: i, lo: 0, hi: 10, gain: v.gainDb, up: v.volts, down: v.volts, with: [[p.index('ags'), 1]], hz: 100 });
    p.volume('Master', 'master').rails('Output stage', 0.95, 2);
    p.note = ['The adaptive circuit follows the gain control in proportion: 0 to 24 dB at 1 kHz, a lift of up to 6 dB at 800 Hz among them.'];
  },

  'amp.carbine-900': p => {
    p.add({ id: 'comp', name: 'Compressor', unit: 'none', min: 0, max: 10, def: 0, taper: 'B' });
    const v = p.el('Triode'), [up, down] = swing(v);
    p.row(`triode ("Triode", at (${num(v.gainDb)}), ${nums([up, down])}, -1.8)`).limit('Triode', { gain: [v.gainDb, v.gainDb], up: down, down: up });
    p.gain('Gain');
    const m = /from (\d+) to (\d+) Hz/.exec(p.el('Deep').positions);
    p.filter('Bass', { moves: { by: 'deep', to: +m[2] } }).filter('Passive mid', { natural: true }).filter('Voice', { stepped: true }).filter('High mid').filter('Treble');
    p.compressor('Compressor', 'comp', dBu(24), dBu(-12), 0.6, dBu(12));
    p.volume('Master', 'master').power(0.8, 3);
    p.note = ['The compressor has the one control its element asks for; its thresholds are ours, and the control gives back 60 % of what a playing level loses.'];
  },

  'amp.graphic-300': p => {
    p.gain('Gain');
    const m = /\+(\d+) dB shelf above (\d+) kHz/.exec(p.el('Bright').positions);
    p.shelf('Bright', 'bright', m[2] * 1000, [0, +m[1]]).filter('Contour').filter('Bass').filter('Treble');
    for (const v of p.b.values.filter(x => /^band/.test(x.control || ''))) p.filter(v.name);
    p.compressor('Compressor', 'comp', dBu(21), dBu(-15), 0.6, dBu(9)).rails('Preamp', 0.95, 2).volume('Master', 'master').power(0.97, 2);
    p.note = ['Thresholds of the compressor are ours; its control gives back 60 % of what a playing level loses.'];
  },

  'amp.two-channel-rack': p => {
    if (p.control('pad').note !== '-10 dB') throw Error('pad');
    p.switched('Input pad', 'pad', [0, -10]).row('keep (1)').gain('Drive one');
    const v = p.el('Drive two'), i = p.index('drive2');
    p.row(`diodes ("Drive two", pot (${i}, ${nums(v.gainDb)}), ${num(v.volts)}, 100.0).on (1)`).limit('Drive two', { param: i, lo: 0, hi: 10, gain: v.gainDb, up: v.volts, down: v.volts, with: [[p.index('channel'), 1]], at: 100 });
    // Six decibels behind the diodes bring channel two to the level of channel one.
    p.row('gain ("", at (6.0)).on (1)').row(`channels (1, ${p.index('channel')})`);
    p.filter('Bass').filter('Mid').filter('Treble');
    const boost = +/\+(\d+) dB/.exec(p.b.values.find(x => x.name === 'Boost').positions)[1];
    p.switched('Boost', 'boost', [0, boost]);
    const top = 20 * Math.log10(p.b.values.find(x => x.name === 'Output').volts);
    p.compressor('Limiter', 'threshold', top - 30, top, 0, 0, `.when (${p.index('limiter')}, 2)`);
    p.volume('Master', 'master').rails('Output', 0.95, 2);
    p.note = ['0 dB of the limiter is the ceiling of the output stage. Channel two has 6 dB of gain behind its diodes.'];
  },

  'amp.neutral-bass': p => {
    p.gain('Gain');
    if (!/cubic knee, threshold at -6 dB/.test(p.b.values.find(x => x.name === 'Soft stage').kind)) throw Error('knee');
    p.rails('Soft stage', 0.5, 3).filter('Bass').filter('Middle').filter('Treble');
    const m = /\+(\d+) dB shelf above (\d+) kHz/.exec(p.el('Bright').positions);
    p.shelf('Bright', 'bright', m[2] * 1000, [0, +m[1]]).volume('Level', 'level').power(0.9, 2);
  },

  'amp.flat-bass': p => {
    p.gain('Gain').filter('Bass').filter('Middle').filter('Treble');
    const v = p.el('Output');
    p.row(`corner ("Output", at (0.0), ${num(v.volts)})`).limit('Output', { up: v.volts, down: v.volts }).volume('Level', 'level');
    p.oversampling = 8;
    p.note = ['Level sits behind the ceiling.'];
  },

  'amp.upright-bass': p => {
    const v = p.el('Rumble filter');
    p.row(`highpass ("Rumble filter", at (${num(v.f)}), ${v.order})`).corner('Rumble filter', [], 'highpass', v.order, v.f).filter('Piezo softening').filter('Body').gain('Gain').filter('Bass').filter('Middle').filter('Treble').rails('Output', 0.75, 4).volume('Level', 'level');
    p.note = ['Level sits behind the output stage.'];
  },

  'amp.clear-bass-drive': p => {
    const x = p.el('Crossover'), l = p.el('Low band'), m = p.el('Middle band'), h = p.el('High band'), f = p.el('High band filter'), i = p.index('gain');
    if (x.order !== 4) throw Error('crossover');
    p.row(`split ("Crossover", ${nums(x.f)}, 1)`);
    // Alone it leaves the top band: two Linkwitz-Riley high-passes, 6 dB down at the corner of each.
    p.expect('Crossover', [], [450, 900, 1800].map(f => [f, x.f.reduce((sum, c) => sum + 2 * butterworth(2, c / f), 0)]));
    p.row(`clip ("Low band", pot (${i}, ${nums(l.gainDb)}), 2.0, 2.0, 0.2, 3.0).on (1)`).limit('Low band', { param: i, lo: 0, hi: 10, gain: l.gainDb, up: 2, down: 2 });
    p.row(`triode ("Middle band", pot (${i}, ${num(m.gainDb[0] - 14)}, ${num(m.gainDb[1] - 14)}), 60.0, 110.0, -1.4, 1.6).on (2)`).row(`triode ("Middle band", at (14.0), 60.0, 110.0, -1.4, ${num(m.volts)}).flip().on (2)`)
      .limit('Middle band', { param: i, lo: 0, hi: 10, gain: m.gainDb, up: m.volts * 60 / 110, down: m.volts });
    p.row(`diodes ("High band", pot (${i}, ${nums(h.gainDb)}), ${num(h.volts)}, 30.0)`).limit('High band', { param: i, lo: 0, hi: 10, gain: h.gainDb, up: h.volts, down: h.volts, at: 30 });
    p.corner('High band filter', [], 'lowpass', f.order, f.f);
    p.row(`lowpass ("High band filter", at (${num(f.f)}), ${f.order})`).row('pour (1)').row('pour (2)');
    p.filter('Bass').filter('Middle').filter('Treble').shelf('Bright', 'bright', 2500, [0, 6]).volume('Level', 'level');
    p.note = ['The low band ends at 2 V. The bright switch lifts 6 dB above 2.5 kHz.'];
  },

  'amp.tube-mic-channel': p => {
    const v = p.b.values.find(x => x.name === 'Input transformer'), ratio = +/1:(\d+)/.exec(v.ratio)[1];
    p.transformer('Input transformer', 4, 30, ratio, false);
    p.el('Polarity'); p.row(`factor ("Polarity", ${p.index('polarity')}, ${p.list([1, -1])})`);
    p.switched('Sensitivity', 'sensitivity', [-20, 0]);
    const a = p.el('First triode'), b = p.el('Second triode with feedback'), feedback = +/(\d+) dB of local feedback/.exec(b.kind)[1], g = p.el('Gain');
    p.row(`triode ("First triode", at (${num(a.gainDb)}), 50.0, 130.0, -1.36)`).limit('First triode', { gain: [a.gainDb, a.gainDb], up: 130, down: 50, harmonics: 30 });
    if (g.db[1] !== 0) throw Error('gain');
    p.row(`gain ("Gain", turn (${p.index('gain')}, -60.0, 0.0))`);
    p.row(`triode ("Second triode with feedback", at (${num(b.gainDb)}), 60.0, 110.0, -1.4, 0.0, ${num(feedback)}).flip()`).limit('Second triode with feedback', { gain: [b.gainDb, b.gainDb], up: 60, down: 110, feedback });
    const o = p.control('level');
    p.row(`gain ("Output level", turn (${p.index('level')}, ${nums([o.min, o.max])}))`);
    // Such a ratio that the gain control says what the channel does at high sensitivity.
    p.transformer('Output transformer', 22, 30, 10 ** ((20 * Math.log10(ratio) + a.gainDb + b.gainDb - 60) / 20), true);
    const lo = p.el('Low cut'), hi = p.el('High cut');
    p.row(`highpass ("Low cut", turn (${p.index('lowcut')}, ${nums(lo.f)}), ${lo.order})`).row(`lowpass ("High cut", turn (${p.index('highcut')}, ${nums(hi.f)}), ${hi.order})`);
    for (const x of [0, 0.5, 1]) p.corner('Low cut', [['lowcut', lo.f[0] + x * (lo.f[1] - lo.f[0])]], 'highpass', lo.order, lo.f[0] + x * (lo.f[1] - lo.f[0])).corner('High cut', [['highcut', hi.f[0] + x * (hi.f[1] - hi.f[0])]], 'lowpass', hi.order, hi.f[0] + x * (hi.f[1] - hi.f[0]));
    for (const [id, name, from, to] of [['gain', 'Gain', -60, 0], ['level', 'Output level', o.min, o.max]]) for (const x of [0, 0.5, 1]) p.level(name, [[id, p.control(id).min + x * (p.control(id).max - p.control(id).min)]], from + x * (to - from));
    p.note = ['The gain control moves the channel by the decibels it shows. The output level sits ahead of the output transformer.'];
  },
};

// Controls every amplifier has, see engine.commonParams.
const EXTRA = {
  powerAmp: { id: 'powerAmp', name: 'Power Amp', unit: 'onOff', min: 0, max: 1, def: 1 },
  hum: { id: 'hum', name: 'Hum', unit: 'none', min: 0, max: 10, def: 0 },
  level: { id: 'level', name: 'Level', unit: 'decibel', min: -60, max: 20, def: 0 },
};
// Defaults that differ from the specification, with the reason.
const DEFAULTS = {
  // At the listed 5 the boost stage gets 28 dB and clips at any playing level: 18 % of harmonics at -15 dBFS.
  'amp.rack-rigid': { gain: 2 },
};

const UNITS = { none: 'none', decibel: 'decibel', hertz: 'hertz', percent: 'percent', choice: 'choice', onOff: 'onOff' };
const lines = [], entries = [], tests = { filters: [], clips: [], gains: [], dynamics: [], transformers: [], plates: [] };
const setting = s => '{ ' + s.map(([i, x]) => `{ ${i}, ${num(x)}f }`).join(', ') + ' }';
for (const b of spec.blocks) {
  if (b.netlist) continue;
  const p = new Path(b);
  if (!PATHS[b.id]) throw Error('no path for ' + b.id);
  for (const [id, x] of Object.entries(DEFAULTS[b.id] || {})) p.control(id).def = x;
  PATHS[b.id](p);
  for (const v of b.values) if (!p.used.has(v)) throw Error(b.id + ': element left out: ' + v.name);
  const extra = {};
  for (const e of b.extraParams) {
    if (e === 'powerAmp' && !b.values.some(v => v.element === 'power')) continue;   // nothing there to switch off
    const c = { ...EXTRA[e] };
    if (p.controls.some(x => x.id === c.id)) { c.id += 'Trim'; c.name += ' Trim'; }
    extra[e] = p.controls.length; p.add(c);
  }
  const t = trims[b.id] || {};
  const note = [b.note, ...(p.note || [])];
  lines.push(`// ${b.name}`, ...p.arrays, `const Control ${p.name}Controls[] = {`,
    ...p.controls.map(c => `    { ${str(c.id)}, ${str(c.name)}, Unit::${UNITS[c.unit]}, ${[c.min, c.max, c.def].map(x => num(x) + 'f').join(', ')}${c.choices ? ', ' + str(c.choices.join('|')) : ''} },`),
    '};', `const Part ${p.name}Parts[] = {`, ...p.rows, '};', '');
  const at = e => extra[e] === undefined ? -1 : extra[e];
  entries.push(`    make (${str(b.id)}, ${str(b.name)}, ${str(b.reference)},\n          ${str(note.join(' '))},\n          ${p.name}Controls, ${p.name}Parts, ${p.oversampling || 4}, ${num(t.power || 0)}, ${num(t.preamp || 0)}, ${at('hum')}, ${at('level')}, ${at('powerAmp')}),`);

  const id = str(b.id), three = (l, k) => { const a = l.map(x => x[k]); while (a.length < 3) a.push(0); return nums(a); };
  for (const c of p.checks.filters) tests.filters.push(`{ ${id}, ${str(c.name)}, ${setting(c.set)}, { ${three(c.pts, 0)} }, { ${three(c.pts.map(x => [x[0], +x[1].toFixed(3)]), 1)} } },`);
  for (const c of p.checks.clips) tests.clips.push(`{ ${id}, ${str(c.name)}, ${setting(c.with || [])}, ${c.param}, { ${nums([c.lo, c.hi])} }, { ${nums(c.gain)} }, ${nums([c.up, c.down, c.span, c.hz, c.at || 0, c.harmonics || 0, c.feedback || 0, c.watts || 0, c.load || 0])} },`);
  for (const c of p.checks.gains || []) tests.gains.push(`{ ${id}, ${str(c.name)}, ${c.param}, { ${nums([c.lo, c.hi])} }, { ${nums(c.db)} }, ${nums([c.hz, c.corner])} },`);
  // Every triode of the block: its curve at some inputs.
  for (const r of p.rows.filter(x => /^ *triode/.test(x))) {
    const m = /triode \("([^"]*)", (?:at|pot|turn) \([^)]*\), ([^)]*)\)/.exec(r), v = m[2].split(',').map(Number), f = plate(v[0], v[1], v[2], v[4] || 0);
    const x = [-3 * v[0], -0.5 * v[0], 0.05 * v[1], 0.6 * v[1], 1.5 * v[1]];
    tests.plates.push(`{ ${id}, ${str(m[1])}, ${nums([v[0], v[1], v[2], v[4] || 0])}, { ${nums(x)} }, { ${nums(x.map(q => +f(q).toFixed(5)))} } },`);
  }
  for (const c of p.checks.dynamics) tests.dynamics.push(`{ ${id}, ${str(c.name)}, ${c.param}, ${num(c.value)}f, ${c.gate}, ${nums([c.threshold, c.ratio, c.attack, c.release, c.most])} },`);
  for (const c of p.checks.transformers) tests.transformers.push(`{ ${id}, ${str(c.name)}, ${nums([c.dbu, c.hz, c.low, c.high])} },`);
}

const write = (file, text) => { fs.writeFileSync(path.join(root, file), text); console.log(file, (text.length / 1024).toFixed(0) + ' KB'); };
write('Source/dsp/effects/amp/PathTables.cpp', `// ${head}
#include "Path.h"

namespace mr::amp::path
{
namespace
{
${lines.join('\n')}
template <int NumControls, int NumParts>
constexpr PathData make (const char* id, const char* name, const char* reference, const char* note, const Control (&controls)[NumControls], const Part (&parts)[NumParts],
                         int oversampling, double trimDb, double preampTrimDb, int hum, int level, int powerAmp)
{
    return { id, name, reference, note, controls, NumControls, parts, NumParts, oversampling, trimDb, preampTrimDb, (signed char) hum, (signed char) level, (signed char) powerAmp };
}

const PathData kBlocks[] = {
${entries.join('\n')}
};
} // namespace

PathTable pathTable() { return { kBlocks, (int) (sizeof kBlocks / sizeof kBlocks[0]) }; }
} // namespace mr::amp::path
`);
write('Tests/AmpTestPathData.h', `#pragma once
// ${head}
#include "AmpTestPathTools.h"

namespace pathtest
{
${Object.entries({ filters: 'FilterPoint', clips: 'ClipPoint', gains: 'GainPoint', dynamics: 'DynamicsPoint', transformers: 'TransformerPoint', plates: 'PlatePoint' }).map(([k, type]) => `inline const ${type} ${k}[] = {\n${tests[k].map(x => '    ' + x).join('\n')}\n};`).join('\n')}
} // namespace pathtest
`);
