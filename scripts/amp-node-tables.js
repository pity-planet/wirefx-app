// Writes what the tests compare the amplifiers with beyond amp-tables.js: every node of the
// drawing, every control at both ends, clipping, idle dissipation, supply ripple, and what
// tells a block from its relatives.
//
//   node scripts/amp-node-tables.js <project> <first> <last> <letter>
//       writes Tests/AmpTestMore<letter>Data.h
//   node scripts/amp-node-tables.js <project> <first> <last> <letter> <part>
//       writes Tests/AmpTestMore<letter>Driven<part>.h: the same amplifiers driven into
//       distortion, solved in time by amp-waveform.js. Takes some ten seconds per block.
//
// Numbers count from 1 as in research/specs/amp.json.
'use strict';
const fs = require('fs'), path = require('path');
const [, , root, first, last, letter, part] = process.argv;
const { reference } = require('./amp-reference.js');
const { partsOf, spec } = require('./amp-tables.js');

const HZ = [82, 250, 700, 2000, 5000];
const str = s => JSON.stringify(String(s));
const num = x => { if (!isFinite(x)) throw Error('not a number: ' + x); const s = String(x); return /[.e]/.test(s) ? s : s + '.0'; };
const out = { gains: [], runs: [], clips: [], stages: [], relatives: [] };

// Settings that turn everything at once. The same for all blocks, by position of the control.
const MIXED = [[7, 3, 8, 2, 6, 9, 3, 7], [3, 8, 1, 9, 4, 0, 10, 2]];

const blocks = spec.blocks.slice(+first - 1, +last);
const settings = (b, o) => Object.entries(o).map(([k, x]) => { const i = b.params.findIndex(p => p.id === k), p = b.params[i]; return `{ ${i}, ${num(p.choices ? p.choices.indexOf(x) : x)}f }`; }).join(', ');

if (part) {
  const { Waveform, harmonics, RATE } = require('./amp-waveform.js'), HERTZ = 200, driven = [];
  for (const b of blocks) {
    const rows = partsOf(b), supplies = new Set(rows.filter(v => v.type === 'supply' || /^PS\./.test(v.ref)).flatMap(v => v.nodes));
    const nodes = [...new Set([...rows.filter(v => v.type === 'triode' && !supplies.has(v.nodes[0])).map(v => v.nodes[0]), b.taps.preampOut, 'spk'])];
    // A soft and a loud guitar, a hot one into full gain, and one that lets the output stage clip first.
    const cases = [[{}, 0.05], [{}, 0.4], [{ gain: 10 }, 0.4], [{ gain: 2.5, master: 10 }, 1.0]];
    for (const p of b.params) if (p.choices) p.choices.forEach((c, i) => { if (i !== p.def) cases.push([{ [p.id]: c }, 0.4]); });
    for (const [o, volts] of cases) {
      const { out, base } = new Waveform(b, spec.tubes, o, rows).play(volts, HERTZ, 0.045, nodes);
      nodes.forEach((n, k) => {
        const late = out[k].slice(Math.round(0.03 * RATE)).sort(), end = x => num(+(base[k] + late[Math.round(x * late.length)]).toFixed(3)), h = harmonics(out[k], RATE, HERTZ, 8, 3).map(([x, y]) => 20 * Math.log10(Math.hypot(x, y) + 1e-9));
        driven.push(`{ ${str(b.id)}, ${str(n)}, { ${settings(b, o)} }, ${num(volts)}, ${end(0.02)}, ${end(0.98)}, { ${h.map(x => num(+x.toFixed(2))).join(', ')} } },`);
      });
    }
    console.log(b.id, driven.length);
  }
  const text = `#pragma once
// Written by scripts/amp-node-tables.js with scripts/amp-waveform.js from research/specs/amp.json: change those, not this file.
// Blocks ${first} to ${last} of the specification, driven with a sine of ${HERTZ} Hz.
#include "AmpTestMore${letter}.h"

namespace amptest::more${letter}
{
inline constexpr double kDrivenHz = ${num(HERTZ)};
inline const Driven driven[] = {
${driven.map(s => '    ' + s).join('\n')}
};
} // namespace amptest::more${letter}
`;
  const file = path.join(root, `Tests/AmpTestMore${letter}Driven${part}.h`);
  fs.writeFileSync(file, text);
  console.log(path.relative(root, file), (text.length / 1024).toFixed(0) + ' KB');
  return;
}

for (const b of blocks) {
  const rows = partsOf(b), known = new Set(['0', 'in']);
  for (const v of rows) if (v.type === 'supply') known.add(v.nodes[0]); else if (/^PS\./.test(v.ref)) v.nodes.forEach(n => known.add(n));
  const knob = id => b.params.findIndex(p => p.id === id);
  const row = (o, nodes) => {
    const r = reference(b, spec.tubes, o, rows), set = settings(b, o);
    const there = nodes.filter(n => r.names.has(n));
    out.runs.push(`{ ${str(b.id)}, { ${set} }, ${out.gains.length}, ${there.length} },`);
    for (const n of there) out.gains.push(`{ ${str(n)}, { ${HZ.map(f => num(+r.gainDb(n, f).toFixed(2))).join(', ')} } },`);
  };
  const here = o => { const r = reference(b, spec.tubes, o, rows); return [...r.names.keys()].filter(n => !known.has(n)); };
  const taps = [...new Set([b.taps.preampOut, 'spk'])];

  row({}, here({}));
  MIXED.forEach((x, k) => {
    const o = {};
    b.params.forEach((p, i) => { o[p.id] = p.choices ? p.choices[(k + 1) % p.choices.length] : p.unit === 'onOff' ? (k + 1) % 2 : x[i % x.length]; });
    row(o, here(o));
  });
  // Each control at its ends; with the switches in every position where that is more than one.
  const plain = b.params.filter(p => !p.choices), switches = b.params.filter(p => p.choices);
  const positions = switches.reduce((all, p) => all.flatMap(o => p.choices.map((c, i) => i === p.def ? o : { ...o, [p.id]: c })), [{}]);
  for (const s of positions) {
    if (Object.keys(s).length) row(s, taps);
    for (const p of plain) for (const x of [0, 10]) row({ ...s, [p.id]: x }, taps);
  }
  // A control that sweeps the other one's frequency needs both.
  if (knob('premid') >= 0) for (const f of [0, 10]) for (const x of [0, 10]) row({ premid: x, premidfc: f }, taps);

  // --- what the specification says about each stage
  const find = w => b.checks.find(c => c.what.startsWith(w)), st = find('stage operating'), os = find('output stage'), rp = find('supply ripple').expect, fb = find('global');
  const r = reference(b, spec.tubes, {}, rows);
  // Parts that amp-tables.js adds can move an operating point: then these numbers are worked
  // out again, the lowest plate voltage where load line and curve at zero grid voltage meet.
  const lowest = (type, supply, ohm, cathode) => {
    const t = spec.tubes[type], amps = v => { const e = v / t.kp * Math.log1p(Math.exp(t.kp / t.mu)); return 2 * Math.pow(e, t.ex) / t.kg1; };
    let lo = 0, hi = supply - cathode;
    for (let i = 0; i < 60; i++) { const v = 0.5 * (lo + hi); if (cathode + v + ohm * amps(v) < supply) lo = v; else hi = v; }
    return cathode + lo;
  };
  for (const given of st.stages) {
    const s = { ...given };
    const tube = rows.find(v => v.ref === s.ref), [p, , k] = tube.nodes, load = rows.find(v => v.type === 'resistor' && v.nodes.includes(p) && known.has(v.nodes.find(n => n !== p)));
    if (load && s.swingUpV && Math.abs(r.volts(p) / s.plateV - 1) > 0.002) {
      const feed = r.volts(load.nodes.find(n => n !== p));
      Object.assign(s, { plateV: +r.volts(p).toFixed(1), cathodeV: +r.volts(k).toFixed(3), swingUpV: +(feed - r.volts(p)).toFixed(1), swingDownV: +(r.volts(p) - lowest(tube.value, feed, load.value, r.volts(k))).toFixed(1) });
      console.log(b.id, s.ref, 'swing up', given.swingUpV, '->', s.swingUpV, 'down', given.swingDownV, '->', s.swingDownV);
    }
    out.stages.push(`{ ${str(b.id)}, ${str(s.ref)}, ${str(p)}, ${str(k)}, ${num(s.plateV)}, ${num(s.cathodeV)}, ${num(s.gm)}, ${num(s.rpOhm)}, ${num(s.unloadedGainDb || 0)}, ${num(s.swingUpV || 0)}, ${num(s.swingDownV || 0)}, ${load ? num(load.value) : '0.0'}, ${num(load ? +r.volts(load.nodes.find(n => n !== p)).toFixed(3) : 0)} },`);
  }
  const ot = rows.find(v => v.ref === 'OT'), rl = rows.find(v => v.ref === 'RL').value, tubes = +/^(\d+) x/.exec(os.tubes)[1];
  const watts = b.published.find(p => /rated|aimed/.test(p.what)).value, reservoir = rows.find(v => v.ref === 'PS.C0').value;
  out.clips.push(`{ ${str(b.id)}, ${str(/x (\S+)/.exec(os.tubes)[1])}, ${tubes}, ${/cathode/.test(os.class)}, ${num(os.idlePlateWattPerTube)}, ${num(os.ratedPlateWatt)}, ${num(os.idleScreenMilliampPerTube)}, ${num(os.plateSwingAtGridCurrentV)}, ${num(os.powerAtGridCurrentWatt)}, ${num(os.speakerVoltAtThatPower)}, ${num(os.loadOhm)}, ${num(rl)}, ${num(watts)}, ${num(rp.idleMilliamp)}, ${num(rp.peakToPeakVoltAt60HzMains)}, ${num(rp.peakToPeakVoltAt50HzMains)}, ${num(reservoir)}, ${str(b.supply.rect)} },`);
  if (Math.abs(0.5 * Math.sqrt(os.loadOhm / rl) / ot.turnsHalfPrimaryToSecondary - 1) > 0.01) throw Error(b.id + ': ratio of the transformer');

  // --- relatives
  for (const d of b.distinctFrom) {
    const t = d.difference, g = /gain at 1 kHz (?:([\d.]+) dB (higher|lower)|equal)/.exec(t), e = /relative to 1 kHz ([\d.]+) dB (more|less) at (\d+) Hz/.exec(t), f = /feedback ([\d.]+) dB against ([\d.]+) dB/.exec(t);
    const other = spec.blocks.find(q => q.id === d.relative), tubesOf = /(\d+ x \S+) against (\d+ x \S+?)(?:;|$)/.exec(t), supply = /supply (.+?) against (.+?)(?:;|$)/.exec(t), cold = /cold stages (\S+) against (\S+?)(?:;|$)/.exec(t);
    if (!g || !e || !other) throw Error(b.id + ': ' + t);
    const known = [g[0], e[0], f && f[0], tubesOf && tubesOf[0], supply && 'supply ' + supply[1] + ' against ' + supply[2], cold && cold[0]].filter(Boolean).map(s => s.replace(/;$/, '')).sort().join('|');
    if (t.split('; ').map(s => s.trim()).sort().join('|') !== known) throw Error(b.id + ', not understood: ' + t);
    out.relatives.push(`{ ${str(b.id)}, ${str(d.relative)}, ${num(g[1] ? (g[2] === 'higher' ? 1 : -1) * g[1] : 0)}, ${num(+e[3])}, ${num((e[2] === 'more' ? 1 : -1) * e[1])}, ${f ? num(+f[1]) : '-1.0'}, ${f ? num(+f[2]) : '-1.0'}, ${str(tubesOf ? tubesOf[1] : '')}, ${str(tubesOf ? tubesOf[2] : '')}, ${str(supply ? supply[1] : '')}, ${str(supply ? supply[2] : '')}, ${str(cold ? cold[1] : '')}, ${str(cold ? cold[2] : '')} },`);
  }
}

const type = { runs: 'Run', gains: 'Gains', stages: 'Bench', clips: 'Clip', relatives: 'Relative' };
const text = `#pragma once
// Written by scripts/amp-node-tables.js from research/specs/amp.json: change those, not this file.
// Blocks ${first} to ${last} of the specification.
#include "AmpTestMore${letter}.h"

namespace amptest::more${letter}
{
inline constexpr double kHz[5] { ${HZ.map(num).join(', ')} };
${Object.keys(type).map(k => `inline const ${type[k]} ${k}[] = {\n${out[k].map(s => '    ' + s).join('\n')}\n};`).join('\n')}
} // namespace amptest::more${letter}
`;
const file = path.join(root, `Tests/AmpTestMore${letter}Data.h`);
fs.writeFileSync(file, text);
console.log(path.relative(root, file), (text.length / 1024).toFixed(0) + ' KB,', Object.keys(type).map(k => out[k].length + ' ' + k).join(', '));
