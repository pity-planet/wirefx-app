// Writes Tests/AmpTestMoreAData.h: what blocks 44 to 60 of research/specs/amp.json have to do
// beyond the numbers that amp-tables.js gives the other tests.
//
//   node scripts/amp-more-a.js <project>
//
//   runs, gains   gain to every node, with every switch and every control turned, from the
//                 solver in the frequency domain (amp-reference.js)
//   driven        harmonics and extremes while the amplifier clips, from the solver in the
//                 time domain (amp-waveform.js)
//   stages        what the specification says about each tube, the rest of it
//   outputs       the output stage on its load line, and the ripple of the supply
//   relatives     what tells a block from its nearest relatives
'use strict';
const fs = require('fs'), path = require('path'), { Worker, isMainThread, parentPort, workerData } = require('worker_threads');
const root = isMainThread ? process.argv[2] : workerData.root;
if (isMainThread) process.argv[2] = root; else process.argv[2] = root;
const { reference } = require('./amp-reference.js'), { partsOf, spec, DEFAULTS } = require('./amp-tables.js'), { Waveform, harmonics, RATE } = require('./amp-waveform.js');
const FROM = 44, TO = 60, HZ = [41, 82, 150, 330, 700, 1000, 2000, 3500, 6000, 10000];
const str = s => JSON.stringify(String(s));
const num = (x, digits = 5) => { if (typeof x !== 'number' || !isFinite(x)) throw Error('not a number: ' + x); const s = String(+x.toPrecision(digits)); return /[.e]/.test(s) ? s : s + '.0'; };

// Everything turned at once, by position of the control.
const MIXED = [[7, 3, 8, 2, 6, 9, 3, 7], [3, 8, 1, 9, 4, 2, 10, 5]];
const isKnob = p => !p.choices && p.unit !== 'onOff', GAINS = /^(gain|volume|volume1|volume2|distortion|boost|oddrive)$/;

function work(i) {
  const b = spec.blocks[i - 1], rows = partsOf(b), out = { runs: [], driven: [], stages: [], outputs: [], relatives: [] };
  const spk = rows.some(v => v.nodes.includes('spk')) ? 'spk' : b.taps.speaker, taps = [...new Set([b.taps.preampOut, spk])];
  const known = new Set(['0', 'in', ...rows.filter(v => v.type === 'supply').map(v => v.nodes[0]), ...rows.filter(v => /^PS\./.test(v.ref)).flatMap(v => v.nodes)]);
  // Settings in the units of the parameter, always all of them: the defaults of the block may
  // differ from those of the specification.
  const preset = Object.fromEntries(b.params.map(p => [p.id, p.def])), own = { ...preset, ...DEFAULTS[b.id] };
  const settings = o => b.params.map(p => num(o[p.id])).join('f, ') + 'f';

  // --- small signals
  const seen = new Set(), measure = (over, everywhere) => {
    const o = { ...preset, ...over }, key = settings(o) + everywhere;
    if (seen.has(key)) return;
    seen.add(key);
    const r = reference(b, spec.tubes, o, rows);
    out.runs.push({ set: settings(o), gains: (everywhere ? [...r.names.keys()].filter(n => !known.has(n)) : taps).map(n => `{ ${str(n)}, { ${HZ.map(f => num(+r.gainDb(n, f).toFixed(2))).join(', ')} } },`) });
  };
  measure({}, true); measure(own, true);
  MIXED.forEach((x, k) => measure(Object.fromEntries(b.params.map((p, j) => [p.id, isKnob(p) ? x[j % x.length] : p.choices ? (k + 1) % p.choices.length : (k + 1) % 2])), true));
  const switches = b.params.filter(p => !isKnob(p)), choices = p => p.choices ? p.choices.length : 2;
  const here = [{}];
  for (const p of switches) for (let c = 0; c < choices(p); c++) if (c !== p.def) { measure({ [p.id]: c }, true); here.push({ [p.id]: c }); }
  for (const s of here) for (const p of b.params.filter(isKnob)) for (const x of Object.keys(s).length ? [0, 10] : [0, 2.5, 7.5, 10]) measure({ ...s, [p.id]: x }, false);

  // --- clipping. 250 Hz, or 100 Hz for a bass amplifier, from rest: 30 ms to get going, then 20 or 40 ms.
  const hz = /bass/i.test(b.reference + b.id) || /Ampeg|SWR|Gallien|Terror Bass/.test(b.reference) ? 100 : 250, periods = hz === 100 ? 3 : 6;
  const up = { ...own }; for (const p of b.params) if (GAINS.test(p.id)) up[p.id] = 10;
  const low = { ...own }; for (const p of b.params) if (GAINS.test(p.id)) low[p.id] = Math.min(own[p.id], 2);
  const cases = [[own, 0.05], [own, 0.3], [own, 1.5], [low, 1.5], [up, 0.3]];
  for (const p of switches) for (let c = 0; c < choices(p); c++) if (c !== own[p.id]) cases.push([{ ...own, [p.id]: c }, 0.3]);
  // Plates, outputs of the op-amps, drains, and the ends of preamplifier and amplifier.
  for (const [o, volts] of cases) {
    const w = new Waveform(b, spec.tubes, o, rows);
    const nodes = [...new Set([...rows.flatMap(v => v.type === 'triode' || v.type === 'jfet' ? [v.nodes[0]] : v.type === 'op-amp' ? [v.nodes[2]] : []), ...taps])].filter(n => w.rest.names.has(n) && !known.has(n));
    const { out: y, base } = w.play(volts, hz, 0.03 + periods / hz, nodes), last = Math.round(periods * RATE / hz);
    nodes.forEach((n, k) => {
      // What it is beyond for half a percent of the time at either end: spikes behind steep
      // edges are shorter than a step.
      const tail = Float64Array.from(y[k].subarray(y[k].length - last)).sort(), part = Math.floor(last / 200);
      out.driven.push(`{ ${str(b.id)}, ${str(n)}, { ${settings(o)} }, ${num(volts)}, ${num(hz)}, ${num(base[k] + tail[part], 7)}, ${num(base[k] + tail[last - 1 - part], 7)}, { ${harmonics(y[k], RATE, hz, 8, periods).flat().map(x => num(x)).join(', ')} } },`);
    });
  }

  // --- what the specification says about each tube
  const find = w => b.checks.find(c => c.what.startsWith(w)), st = find('stage operating'), os = find('output stage'), rp = find('supply ripple'), fb = find('global');
  const rest = reference(b, spec.tubes, {}, rows);
  for (const s of st ? st.stages : []) {
    const tube = rows.find(v => v.ref === s.ref), [p, , k] = tube.nodes, load = rows.find(v => v.type === 'resistor' && v.nodes.includes(p) && known.has(v.nodes.find(n => n !== p)));
    // A stage that amp-tables.js hangs on another filter has more or less room upwards.
    const listed = load && b.values.find(v => v.ref === load.ref), moved = listed && listed.nodes.join() !== load.nodes.join();
    const up = moved ? rest.volts(load.nodes.find(n => n !== p)) - rest.volts(p) : s.swingUpV || 0;
    out.stages.push(`{ ${str(b.id)}, ${str(s.ref)}, ${str(p)}, ${str(k)}, ${num(s.plateV)}, ${num(s.cathodeV)}, ${num(s.gm)}, ${num(s.rpOhm)}, ${num(up)}, ${num(s.swingDownV || 0)}, ${load ? num(load.value) : '0.0'}, ${load ? num(rest.volts(load.nodes.find(n => n !== p))) : '0.0'} },`);
  }
  if (os) {
    const reservoir = rows.find(v => v.ref === 'PS.C0');
    out.outputs.push(`{ ${str(b.id)}, ${num(+/^(\d+) x/.exec(os.tubes)[1])}, ${num(os.idlePlateWattPerTube)}, ${num(os.idleScreenMilliampPerTube)}, ${num(os.plateSwingAtGridCurrentV)}, ${num(os.powerAtGridCurrentWatt)}, ${num(os.speakerVoltAtThatPower)}, ${num(os.loadOhm)}, ${num(os.speakerOhm)}, ${rp ? num(rp.expect.idleMilliamp) : '0.0'}, ${rp ? num(rp.expect.peakToPeakVoltAt60HzMains) : '0.0'}, ${reservoir ? num(reservoir.value) : '0.0'} },`);
  }

  // --- relatives, at the settings of the specification for both
  for (const d of b.distinctFrom) {
    const t = d.difference, g = /gain at 1 kHz ([\d.]+) dB (higher|lower)/.exec(t), e = /relative to 1 kHz ([\d.]+) dB (more|less) at (\d+) Hz/.exec(t), f = /feedback ([\d.]+) dB against ([\d.]+) dB/.exec(t);
    const other = spec.blocks.find(q => q.id === d.relative);
    if (!g || !e || !other) throw Error(b.id + ': ' + t);
    const all = q => q.params.map(p => num(p.def)).join('f, ') + 'f', loop = q => q.values.filter(v => /^(RFB|RNF)/.test(v.ref) && v.type === 'resistor' && /feedback/.test(v.role || '')).map(v => v.ref).filter((x, k, a) => a.indexOf(x) === k).join(',');
    out.relatives.push(`{ ${str(b.id)}, ${str(d.relative)}, { ${all(b)} }, { ${all(other)} }, ${str(b.taps.speaker)}, ${str(other.taps.speaker)}, ${num((g[2] === 'higher' ? 1 : -1) * g[1])}, ${num(+e[3])}, ${num((e[2] === 'more' ? 1 : -1) * e[1])}, ${f ? num(+f[1]) : '-1.0'}, ${f ? num(+f[2]) : '-1.0'}, ${str(loop(b))}, ${str(loop(other))} },`);
  }
  return out;
}

if (!isMainThread) { parentPort.on('message', i => parentPort.postMessage({ i, out: work(i) })); return; }

const results = {}, todo = Array.from({ length: TO - FROM + 1 }, (_, k) => FROM + k), start = Date.now();
let running = 0;
for (let k = 0; k < 3; k++) {
  const w = new Worker(__filename, { workerData: { root } });
  const next = () => { if (todo.length) { running++; w.postMessage(todo.shift()); } else { w.terminate(); if (!running) finish(); } };
  w.on('message', m => { running--; results[m.i] = m.out; console.log(m.i, spec.blocks[m.i - 1].id, m.out.runs.length, 'settings,', m.out.driven.length, 'driven nodes', ((Date.now() - start) / 1000).toFixed(0) + ' s'); next(); });
  w.on('error', e => { throw e; });
  next();
}
function finish() {
  const all = { runs: [], gains: [], driven: [], stages: [], outputs: [], relatives: [] };
  for (let i = FROM; i <= TO; i++) {
    for (const r of results[i].runs) { all.runs.push(`{ ${str(spec.blocks[i - 1].id)}, { ${r.set} }, ${all.gains.length}, ${r.gains.length} },`); all.gains.push(...r.gains); }
    for (const k of ['driven', 'stages', 'outputs', 'relatives']) all[k].push(...results[i][k]);
  }
  const types = { runs: 'Run', gains: 'Gains', driven: 'Driven', stages: 'Tube', outputs: 'LoadLine', relatives: 'Relative' };
  const text = `#pragma once\n// Written by scripts/amp-more-a.js from research/specs/amp.json: change those, not this file.\n#include "AmpTestMoreA.h"\n\nnamespace amptest::moreA\n{\ninline constexpr double kHz[kNumHz] { ${HZ.map(x => num(x)).join(', ')} };\n${Object.keys(types).map(k => `inline const ${types[k]} ${k}[] = {\n${all[k].map(x => '    ' + x).join('\n')}\n};`).join('\n')}\n} // namespace amptest::moreA\n`;
  const file = path.join(root, 'Tests/AmpTestMoreAData.h');
  fs.writeFileSync(file, text);
  console.log(path.relative(root, file), (text.length / 1024).toFixed(0) + ' KB,', Object.keys(types).map(k => all[k].length + ' ' + k).join(', '));
}
