// Writes Tests/AmpTestMoreBData.h: what blocks 61 to 77 of research/specs/amp.json have to do
// beyond the numbers that amp-tables.js gives the other tests.
//
//   node scripts/amp-more-b.js <project>
//
//   responses  gain to every node with every switch and with everything turned, and to both
//              ends of the amplifier with each control at 0, 2, 8 and 10 (amp-reference.js)
//   rests      voltages at every tube in every position of the switches (amp-reference.js)
//   driven     harmonics and extremes of a sine that makes the stages clip, from the parts
//              list solved undivided in the time domain (amp-waveform.js)
//   stages     what the specification says about each tube and AmpTestTwoRest leaves out
//   outputs    the output stage on its load line, the supply
//   claims     what tells a block from its nearest relatives
'use strict';
const fs = require('fs'), path = require('path'), { Worker, isMainThread, parentPort, workerData } = require('worker_threads');
const root = process.argv[2] = isMainThread ? process.argv[2] : workerData;
const { reference } = require('./amp-reference.js'), { partsOf, spec } = require('./amp-tables.js'), { Waveform, harmonics, RATE } = require('./amp-waveform.js');
const FROM = 61, TO = 77, HZ = [41, 150, 1000, 3500, 10000]; // others than the specification has
const str = s => JSON.stringify(String(s));
const num = (x, digits = 5) => { if (typeof x !== 'number' || !isFinite(x)) throw Error('not a number: ' + x); const s = String(+x.toPrecision(digits)); return /[.e]/.test(s) ? s : s + '.0'; };
const GAINS = ['gain', 'gain2', 'volumeb', 'volumen', 'volume'], MASTERS = ['master', 'level', 'volume'];

function work(number) {
  const b = spec.blocks[number - 1], rows = partsOf(b), out = { responses: [], rests: [], driven: [], stages: [], outputs: [], claims: [], gaps: [] };
  const known = new Set(['0', 'in', ...rows.filter(v => v.type === 'supply').map(v => v.nodes[0]), ...rows.filter(v => /^PS\./.test(v.ref)).flatMap(v => v.nodes)]);
  const at = id => b.params.findIndex(p => p.id === id), knobs = b.params.filter(p => !p.choices), switches = b.params.filter(p => p.choices);
  const set = o => Object.entries(o).map(([k, x]) => `{ ${at(k)}, ${num(x)}f }`).join(', ');
  const all = (ids, x) => Object.fromEntries(knobs.filter(p => ids.includes(p.id)).map(p => [p.id, x]));
  const others = switches.flatMap(p => p.choices.map((c, i) => [p, i]).filter(([, i]) => i !== p.def).map(([, i]) => ({ [p.id]: i })));

  // --- small signals
  const taps = [...new Set([b.taps.preampOut, 'spk'])], seen = new Set();
  const respond = (o, everywhere) => {
    const key = JSON.stringify(o) + everywhere;
    if (seen.has(key)) return;
    seen.add(key);
    const r = reference(b, spec.tubes, o, rows);
    // The screens of a push-pull pair stand still, 100 dB below the plates.
    for (const n of everywhere ? [...r.names.keys()].filter(n => !known.has(n) && !/^OUT\.s[12]$/.test(n)) : taps)
      out.responses.push(`{ ${str(b.id)}, ${str(n)}, { ${set(o)} }, { ${HZ.map(f => num(f)).join(', ')} }, { ${HZ.map(f => num(+r.gainDb(n, f).toFixed(2))).join(', ')} } },`);
  };
  respond({}, true);
  for (const mix of [[7, 3, 8, 2, 6, 9, 3, 7], [3, 8, 1, 9, 4, 0, 10, 2]]) respond(Object.fromEntries(b.params.slice(0, 8).map((p, i) => [p.id, p.choices ? (p.def + 1) % p.choices.length : mix[i]])), true);
  for (const o of others) respond(o, true);
  for (const o of [{}, ...others]) for (const p of knobs) for (const x of [0, 2, 8, 10]) if (x !== p.def && (x % 10 === 0 || !Object.keys(o).length)) respond({ ...o, [p.id]: x }, false);

  // --- at rest
  for (const o of others) {
    const r = reference(b, spec.tubes, o, rows);
    for (const v of r.rows) if (v.type === 'triode' || v.type === 'pentode') for (const n of new Set([v.nodes[0], v.nodes[2]])) if (!known.has(n)) out.rests.push(`{ ${str(b.id)}, ${str(n)}, 0.0, ${num(r.volts(n))}, { ${set(o)} } },`);
  }

  // --- clipping, from rest: 30 ms to get going, then ten periods and more
  const cases = [[{}, 0.1, 320], [{}, 1, 320], [{}, 0.75, 1000], [all(GAINS, 1.5), 1.5, 320], [all(GAINS, 10), 0.5, 320], [all(knobs.map(p => p.id), 10), 0.75, 320], ...others.map(o => [o, 0.5, 320])];
  if (Object.keys(all(MASTERS, 10)).length) cases.push([all(MASTERS, 10), 0.75, 1000], [{ ...all(GAINS, 10), ...all(MASTERS, 10) }, 0.75, 640]);
  for (const [o, volts, hz] of cases) {
    const w = new Waveform(b, spec.tubes, o, rows), nodes = [...new Set([...w.rest.rows.filter(v => v.type === 'triode').map(v => v.nodes[known.has(v.nodes[0]) ? 2 : 0]), ...taps])];
    const periods = Math.round(0.05 * hz), last = Math.round(0.05 * RATE);
    let y, base;
    try { ({ out: y, base } = w.play(volts, hz, 0.03 + 0.05, nodes)); }
    catch (e) { out.gaps.push(`${JSON.stringify(o)}, ${volts} V, ${hz} Hz: ${e.message}`); continue; } // the time-domain solver found no way over an edge
    nodes.forEach((n, k) => {
      // Behind the edges of a wave that several stages clipped there are spikes of a few microseconds: the ends leave out half a percent of the time.
      const sorted = Float64Array.from(y[k].subarray(y[k].length - last)).sort(), part = Math.floor(last / 200);
      out.driven.push(`{ ${str(b.id)}, ${str(n)}, { ${set(o)} }, ${num(hz)}, ${num(volts)}, ${num(base[k] + sorted[part])}, ${num(base[k] + sorted[last - 1 - part])}, { ${harmonics(y[k], RATE, hz, 8, periods).flat().map(x => num(x)).join(', ')} } },`);
    });
  }

  // --- each tube and the output stage in the words of the specification
  const find = w => b.checks.find(c => c.what.startsWith(w)), rest = reference(b, spec.tubes, {}, rows), here = v => rest.rows.some(r => r.ref === v.ref && r.nodes.join() === v.nodes.join());
  for (const s of find('stage operating').stages) {
    const tube = rows.find(v => v.ref === s.ref), [p, , k] = tube.nodes, one = f => rows.filter(v => here(v) && f(v)), otherEnd = (v, n) => v.nodes.find(m => m !== n);
    const load = one(v => v.type === 'resistor' && v.nodes.includes(p) && known.has(otherEnd(v, p)) && otherEnd(v, p) !== '0')[0], foot = one(v => v.type === 'resistor' && v.nodes.includes(k) && otherEnd(v, k) === '0')[0], bypass = one(v => v.type === 'capacitor' && v.nodes.includes(k) && otherEnd(v, k) === '0')[0];
    out.stages.push(`{ ${str(b.id)}, ${str(s.ref)}, ${str(p)}, ${str(k)}, ${[s.plateV, s.cathodeV, s.gm, s.rpOhm, s.unloadedGainDb || 0, s.swingUpV || 0, s.swingDownV || 0, s.bypassZeroHz || 0, s.bypassPoleHz || 0, s.bypassLiftDb || 0, s.gainWithCathodeFeedbackDb || 0, load ? load.value : 0, load ? rest.volts(otherEnd(load, p)) : 0, foot ? foot.value : 0, bypass ? bypass.value : 0].map(x => num(x)).join(', ')} },`);
  }
  const os = find('output stage'), rp = find('supply ripple').expect, rated = (b.published.find(p => /rated|aimed/.test(p.what) && typeof p.value === 'number') || {}).value;
  out.outputs.push(`{ ${str(b.id)}, ${str(/x (\S+)/.exec(os.tubes)[1])}, ${+/^(\d+) x/.exec(os.tubes)[1]}, ${/cathode/.test(os.class)}, ${[os.idlePlateWattPerTube, os.ratedPlateWatt, os.idleScreenMilliampPerTube, os.plateSwingAtGridCurrentV, os.powerAtGridCurrentWatt, os.speakerVoltAtThatPower, os.loadOhm, os.speakerOhm, rated, rp.idleMilliamp, rp.peakToPeakVoltAt60HzMains].map(x => num(x)).join(', ')} },`);

  // --- relatives
  for (const d of b.distinctFrom) {
    const t = d.difference, g = /gain at 1 kHz ([\d.]+) dB (higher|lower)/.exec(t), e = /relative to 1 kHz ([\d.]+) dB (more|less) at (\d+) Hz/.exec(t), f = /feedback ([\d.]+) dB against ([\d.]+) dB/.exec(t);
    if (!g || !e || !spec.blocks.some(q => q.id === d.relative)) throw Error(b.id + ': ' + t);
    out.claims.push(`{ ${str(b.id)}, ${str(d.relative)}, ${num((g[2] === 'higher' ? 1 : -1) * g[1])}, ${num(+e[3])}, ${num((e[2] === 'more' ? 1 : -1) * e[1])}, ${f ? num(+f[1]) : '-1.0'}, ${f ? num(+f[2]) : '-1.0'} },`);
  }
  return out;
}

if (!isMainThread) { parentPort.on('message', i => parentPort.postMessage({ i, out: work(i) })); return; }

const results = {}, todo = Array.from({ length: TO - FROM + 1 }, (_, k) => FROM + k), start = Date.now();
let running = 0;
for (let k = 0; k < 3; k++) {
  const w = new Worker(__filename, { workerData: root });
  const next = () => { if (todo.length) { running++; w.postMessage(todo.shift()); } else { w.terminate(); if (!running) finish(); } };
  w.on('message', m => { running--; results[m.i] = m.out; console.log(m.i, spec.blocks[m.i - 1].id, m.out.responses.length, 'responses,', m.out.driven.length, 'driven nodes', ...m.out.gaps.map(g => 'left out: ' + g), ((Date.now() - start) / 1000).toFixed(0) + ' s'); next(); });
  w.on('error', e => { throw e; });
  next();
}
function finish() {
  const types = { responses: 'Response', rests: 'Volt', driven: 'Driven', stages: 'Bench', outputs: 'Clip', claims: 'Claim' };
  const all = Object.fromEntries(Object.keys(types).map(k => [k, Object.keys(results).sort().flatMap(i => results[i][k])]));
  const text = `#pragma once\n// Written by scripts/amp-more-b.js from research/specs/amp.json: change those, not this file.\n#include "AmpTestMoreB.h"\n\nnamespace amptest::moreB\n{\n${Object.keys(types).map(k => `inline const ${types[k]} ${k}[] = {\n${all[k].map(x => '    ' + x).join('\n')}\n};`).join('\n')}\n} // namespace amptest::moreB\n`;
  const file = path.join(root, 'Tests/AmpTestMoreBData.h');
  fs.writeFileSync(file, text);
  console.log(path.relative(root, file), (text.length / 1024).toFixed(0) + ' KB,', Object.keys(types).map(k => all[k].length + ' ' + k).join(', '));
}
