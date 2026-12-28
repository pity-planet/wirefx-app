// Writes Tests/AmpTestMoreDData.h: what blocks 95 to 110 of research/specs/amp.json have to
// do beyond the numbers that the specification lists itself.
//
//   node scripts/amp-more-d.js <project>
//
//   nodes    response at every node of the amplifier, and at the outputs with each control
//            at its ends, from the solver in the frequency domain (amp-reference.js)
//   driven   harmonics and clipping levels under overdrive, from the same parts list solved
//            in time (amp-driven.js)
//   clips    each tube alone: plate voltage at cut-off and with the grid at the cathode
'use strict';
const fs = require('fs'), path = require('path'), root = process.argv[2];
const { reference } = require('./amp-reference.js'), { partsOf, spec } = require('./amp-tables.js'), { drive } = require('./amp-driven.js');
const FROM = 95, TO = 110;
const q = JSON.stringify, num = x => { if (!isFinite(x)) throw Error('not a number'); const s = String(+x.toFixed(4)); return /[.e]/.test(s) ? s : s + '.0'; };
const TONES = ['treble', 'middle', 'bass'], GAINS = ['gain', 'volume'];
const HZ = [41, 150, 800, 3000, 10000];
const out = { responses: [], driven: [], clips: [], claims: [] };

for (let i = FROM; i <= TO; i++) {
  const b = spec.blocks[i - 1], rows = partsOf(b), knobs = b.params;
  // Everything in the units of the parameter, and complete: the defaults of a block may differ.
  const set = over => knobs.filter(p => over[p.id] !== undefined && over[p.id] !== p.def || !p.choices && /^(gain|volume|master)$/.test(p.id)).map(p => `{ ${knobs.indexOf(p)}, ${num(over[p.id] === undefined ? p.def : over[p.id])}f }`).join(', ');
  const has = id => knobs.some(p => p.id === id), all = (ids, v) => Object.fromEntries(ids.filter(has).map(id => [id, v]));
  const parallel = rows.filter(v => v.type === 'supply').map(v => v.nodes[0]);
  const chain = new Set(['0', 'in', ...parallel, ...rows.filter(v => /^PS\./.test(v.ref)).flatMap(v => v.nodes), ...rows.filter(v => v.ref === 'OUT.VB').flatMap(v => v.nodes)]);
  const nodesAt = (over, r) => [...r.names.keys()].filter(n => !chain.has(n) && !/^(OUT\.s[12]|OUT\.k)$/.test(n));
  const outputs = [...new Set([b.taps.toneOut || (rows.some(v => v.nodes.includes('TS.out')) ? 'TS.out' : i === 104 ? 'to' : 'qt'), b.taps.preampOut, 'spk'])];
  const respond = (over, everywhere) => {
    const r = reference(b, spec.tubes, over, rows);
    for (const n of everywhere ? nodesAt(over, r) : outputs) out.responses.push(`{ ${q(b.id)}, ${q(n)}, { ${set(over)} }, { ${HZ.map(num).join(', ')} }, { ${HZ.map(f => num(+r.gainDb(n, f).toFixed(2))).join(', ')} } },`);
  };

  respond({}, true);
  respond(all(knobs.filter(p => !p.choices).map(p => p.id).slice(0, 8), 10), true); // a row holds eight settings
  for (const p of knobs) {
    if (p.choices) { for (let c = 0; c < p.choices.length; c++) if (c !== p.def) respond({ [p.id]: c }, true); continue; }
    for (const v of GAINS.includes(p.id) || p.id === 'master' ? [1, 2.5, 7.5, 10] : [0, 10]) if (v !== p.def) respond({ [p.id]: v }, false);
  }
  respond(all(TONES, 0), false); respond(all(TONES, 10), false);
  if (b.id === 'amp.build-your-own') for (let c = 0; c < 7; c++) for (const id of ['bottom', 'edge', 'character', 'bass', 'middle', 'treble']) for (const v of [0, 10]) respond({ base: c, [id]: v }, false);
  if (b.id === 'amp.panel-bass-300') for (const id of ['gain', 'bass', 'middle', 'treble', 'master']) for (const v of [2.5, 10]) respond({ channel: 1, [id]: v }, false);
  if (b.id === 'amp.fet-tower-750') { respond({ deep: 1, bright: 1 }, false); for (const v of [0, 10]) respond({ deep: 1, bass: v }, false); }

  // --- with signal
  const bass = i >= 103, hz = bass ? 100 : 200, plates = rows.filter(v => v.type === 'triode' && !/^F_/.test(v.ref)).map(v => v.nodes[0]);
  const cases = [[{}, 0.03], [{}, 0.2], [all(GAINS, 10), 0.2], [{ ...all(GAINS, 8), ...all(['master'], 6) }, 0.6]];
  for (const p of knobs) if (p.choices) for (let c = 0; c < p.choices.length; c++) if (c !== p.def) cases.push([{ [p.id]: c }, 0.2]);
  // The power stage of 106 has rails, which the solver does not know.
  for (const [over, volts] of cases) {
    const r = reference(b, spec.tubes, over, rows), here = plates.filter(n => r.names.has(n));
    for (const o of drive(r, hz, volts, [...new Set([...here, b.taps.preampOut, ...(b.id === 'amp.fet-tower-750' ? [] : ['spk'])])], { periods: 4 }))
      out.driven.push(`{ ${q(b.id)}, ${q(o.node)}, { ${set(over)} }, ${num(hz)}, ${num(volts)}, ${num(+o.low.toFixed(3))}, ${num(+o.high.toFixed(3))}, { ${o.harmonics.map(h => num(+h.toFixed(2))).join(', ')} } },`);
  }
  console.log(i, b.id, out.responses.length, out.driven.length);

  const check = b.checks.find(c => c.what.startsWith('stage operating'));
  for (const s of check.stages) {
    const t = rows.find(v => v.ref === s.ref);
    out.clips.push(`{ ${q(b.id)}, ${q(s.ref)}, ${t.nodes.map(q).join(', ')}, ${q(((rows.find(v => v.type === 'resistor' && v.nodes[1] === t.nodes[0] && v.ref.startsWith(s.ref.replace(/^PI[AB]$/, 'PI') + '.R')) || {}).nodes || [t.nodes[0]])[0])}, ${num(s.plateV)}, ${num(s.cathodeV)}, ${num(s.swingUpV || 0)}, ${num(s.swingDownV || 0)} },`);
  }
  // The difference to its nearest relatives as the specification puts it.
  for (const d of b.distinctFrom) {
    const one = /gain at 1 kHz ([\d.]+) dB (higher|lower)/.exec(d.difference), shape = /relative to 1 kHz ([\d.]+) dB (more|less) at (\d+) Hz/.exec(d.difference);
    out.claims.push(`{ ${q(b.id)}, ${q(d.relative)}, ${num(one[2] === 'higher' ? +one[1] : -one[1])}, ${num(shape ? (shape[2] === 'more' ? +shape[1] : -shape[1]) : 0)}, ${num(shape ? +shape[3] : 0)} },`);
  }
}
const types = { responses: 'Response', driven: 'Driven', clips: 'Clip', claims: 'Claim' };
const text = `#pragma once\n// Written by scripts/amp-more-d.js from research/specs/amp.json: change those, not this file.\n#include "AmpTestMoreDTools.h"\n\nnamespace amptest::more\n{\n${Object.keys(types).map(k => `inline const ${types[k]} ${k}[] = {\n${out[k].map(x => '    ' + x).join('\n')}\n};`).join('\n')}\n} // namespace amptest::more\n`;
const file = path.join(root, 'Tests/AmpTestMoreDData.h');
fs.writeFileSync(file, text); console.log(path.relative(root, file), (text.length / 1024).toFixed(0) + ' KB');
