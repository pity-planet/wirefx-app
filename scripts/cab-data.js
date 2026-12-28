// Carries the numbers of research/specs/cab.json into the cabinet family, so that none
// of them is typed by hand. Run with Node from anywhere:
//
//   node scripts/cab-data.js tables     writes Drivers.cpp and Microphones.cpp
//   node scripts/cab-data.js tests      writes Tests/CabTestData.h
//   node scripts/cab-data.js blocks     writes Tests/CabTestBlocks.h
//   node scripts/cab-data.js rows cab.even-412 cab.doom-412 ...
//                                       prints the table rows of these cabinets
//
// The rows still need a hand: product names in a note have to go, because they may only
// appear in the reference, and Level has to be measured. See Docs/cab-engine.md.
'use strict';
const fs = require('fs'), path = require('path');
const root = path.join(__dirname, '..');
const spec = JSON.parse(fs.readFileSync(path.join(root, 'research/specs/cab.json'), 'utf8'));
const family = path.join(root, 'Source/dsp/effects/cab');

const num = x => { const t = String(x); return /[.e]/.test(t) ? t : t + '.0'; };
const flt = x => num(x) + 'f';
const raw = x => x === null || x === undefined ? '0' : String(x);
const str = x => JSON.stringify(x === null || x === undefined ? '' : x);
const list = a => a.length ? `{ ${a.map(raw).join(', ')} }` : '{}';
const wrap = (items, indent = '    ', width = 118) => {
  const lines = []; let line = indent;
  items.forEach((item, i) => {
    const t = item + (i < items.length - 1 ? ', ' : '');
    if ((line + t).trimEnd().length > width) { lines.push(line.trimEnd()); line = indent; }
    line += t;
  });
  return lines.concat(line.trimEnd()).join('\n');
};

// --- tables --------------------------------------------------------------------------
const words = { published: 'maker', secondary: 'shop, review or forum', 'read-from-graph': "maker's graph",
                calculated: 'calculated', 'nearest-relative': 'closest documented part', estimate: 'our estimate' };
const value = (d, name) => d.values.find(v => v.name.startsWith(name)) || {};

// How sure the numbers of a driver are; Origin in Data.h says what each word means.
function origin(d) {
  const q = value(d, 'electrical'), cone = value(d, 'cone modes');
  if (/own design/.test(d.name)) return 'own';
  if (/undocumented|made for one cabinet/.test(d.name) || (cone.confidence === 'estimate' && q.confidence === 'estimate')) return 'estimated';
  if (/scaled from|user-posted/.test(q.note || '')) return 'scaled';
  if ([q, value(d, 'compliance'), value(d, 'free-air'), value(d, 'mechanical')].some(v => v.confidence === 'estimate')
      || ['nearest-relative', 'estimate'].includes(cone.confidence)) return 'partly';
  return 'published';
}

function finder(kind) {
  return `
    std::fprintf (stderr, "cab: there is no ${kind} %.*s\\n", (int) key.size(), key.data());
    std::abort();
}
} // namespace mr::cab
`;
}

function driverTable() {
  let t = `// Data of the drivers. The keys are those of "drivers" in research/specs/cab.json,
// which names the source of every value. The remark says how sure the numbers are:
// T/S are resistance, resonance, Q and compliance; the cone is the break-up curve.
// Written by scripts/cab-data.js.
#include "Data.h"

#include <cstdio>
#include <cstdlib>
#include <iterator>

namespace mr::cab
{
namespace
{
`;
  const rows = [], order = ['estimate', 'nearest-relative', 'secondary', 'calculated', 'read-from-graph', 'published'];
  for (const [key, d] of Object.entries(spec.drivers)) {
    const v = d.numbers;
    const seen = ['free-air', 'DC res', 'mechanical', 'electrical', 'compliance'].map(n => value(d, n).confidence);
    const sure = [...new Set(order.filter(x => seen.includes(x)).map(x => words[x]))].join(' and ');
    t += `// ${key}: T/S ${sure}; cone ${words[value(d, 'cone modes').confidence]}\n`;
    t += `constexpr Mode m_${key}[] {\n${wrap(v.modes.map(m => `{ ${m.map(flt).join(', ')} }`))} };\n`;
    const numbers = [v.SdCm2, v.fsHz, v.ReOhm, v.Qms, v.Qes, v.VasL, v.coilMm, v.ZnomOhm, v.upperHz, v.order].map(num).join(', ');
    rows.push(`    { "${key}", ${numbers}, m_${key}, Origin::${origin(d)} }`);
  }
  return t + `
// key, cone area cm2, resonance Hz, resistance ohm, Qms, Qes, Vas l, coil mm, impedance ohm, upper limit Hz, order, modes, origin
constexpr Driver kDrivers[] {
${rows.join(',\n')}
};
} // namespace

std::span<const Driver> drivers() noexcept { return kDrivers; }

const Driver& driver (std::string_view key)
{
    for (const auto& d : kDrivers) if (key == d.key) return d;${finder('driver')}`;
}

function microphoneTable() {
  let t = `// Data of the microphones, in the order of the choice list, which must not change:
// presets store the index. The keys are those of "microphones" in research/specs/cab.json,
// which names the source of every value. The curves are third-octave readings of the
// makers' published graphs. Written by scripts/cab-data.js.
#include "Data.h"

#include <cstdio>
#include <cstdlib>
#include <iterator>

namespace mr::cab
{
namespace
{
`;
  const rows = [];
  for (const m of spec.microphones) {
    const v = m.numbers;
    if (m.key === 'flat') { rows.push(`    { "flat", "${m.name}", 1.0, 1.0, 0.0, 0.0, 0.0, 1.0, 1.0, {} }`); continue; } // ideal at every frequency
    t += `constexpr Point c_${m.key}[] {\n${wrap(v.curve.map(p => `{ ${p.map(flt).join(', ')} }`))} };\n`;
    const numbers = [v.pressureShare, v.publishedAtM, v.depthM, v.diaphragmMm || 0, v.ribbonMm || 0, v.body, v.proximity].map(num).join(', ');
    rows.push(`    { "${m.key}", "${m.name}", ${numbers}, c_${m.key} }`);
  }
  return t + `
// key, name, pressure share, curve at m, depth m, diaphragm mm, ribbon mm, body, proximity
constexpr Microphone kMicrophones[] {
${rows.join(',\n')}
};
} // namespace

std::span<const Microphone> microphones() noexcept { return kMicrophones; }

int microphone (std::string_view key)
{
    for (size_t i = 0; i < std::size (kMicrophones); ++i) if (key == kMicrophones[i].key) return (int) i;${finder('microphone')}`;
}

// --- rows of cabinets --------------------------------------------------------------------
function row(id) {
  const b = spec.blocks.find(x => x.id === id);
  if (!b || b.engine.kind !== 'cabinet') throw new Error(`${id} is no cabinet of the specification`);
  const e = b.engine, own = e.driverOverrides || {}, lines = [];
  const option = (b.controls.insertedAfterBlend || []).find(c => c.id !== 'horn');
  const put = (...parts) => { const p = parts.filter(Boolean); if (p.length) lines.push(p.join(', ')); };
  const note = b.note.replace('Calculated from driver, box and microphone data, not captured from a cabinet.', '').trim();
  put(`.id = ${str(b.id)}, .name = ${str(b.name)}, .reference = ${str(b.reference)}`);
  if (note) put(`.note = ${str(note)}`);
  put(`.box = Box::${e.type === 'horn' ? 'folded' : e.type}, .driver = ${str(e.driver)}`,
      own.fs && `.resonance = ${num(own.fs)}`, own.fu && `.upper = ${num(own.fu)}`, own.Vas && `.compliance = ${num(own.Vas)}`,
      e.cols > 1 && `.columns = ${e.cols}`, e.rows > 1 && `.rows = ${e.rows}`, e.frameMm !== 309 && `.frame = ${num(e.frameMm)}`);
  put(`.width = ${num(e.boxMm[0])}, .height = ${num(e.boxMm[1])}, .depth = ${num(e.boxMm[2])}`, e.chassisMm && `.chassis = ${num(e.chassisMm)}`,
      `.litres = ${num(e.volumeL)}`, e.sections && `.sections = ${e.sections}`, e.fbHz && `.tuning = ${num(e.fbHz)}`, e.openness && `.openness = ${num(e.openness)}`);
  put(e.portRear && '.rearPort = true', e.lined && '.lined = true', e.panelMm !== 18 && `.panel = ${num(e.panelMm)}`, e.board === 'particle' && '.particleBoard = true',
      e.brace && '.brace = true', e.mount === 'front' && '.frontLoaded = true', e.z0m !== 0.03 && `.grille = ${num(e.z0m)}`);
  if (e.horn) put(`.hornFrom = ${num(e.horn.fxHz)}, .hornAt = ${num(e.horn.distM)}, .hornSign = ${num(e.horn.polarity)}`);
  if (e.foldedHorn) put(`.pathLength = ${num(e.foldedHorn.pathM)}, .pathFrom = ${num(e.foldedHorn.cutoffHz)}, .pathTo = ${num(e.foldedHorn.upperHz)}`);
  if (option) {
    const other = option.id === 'speaker' && e.variants.find(v => v[1] !== e.driver && v[1] !== 'mix')[1];
    put(other && `.otherDriver = ${str(other)}`, `.option = { ${str(e.variants[0][0])}, ${str(e.variants[1][0])} }`,
        option.default && `.optionDefault = ${option.default}`, option.id === 'front' && '.angledFront = true');
  }
  put(e.defaultMic !== 'm57' && `.microphone = ${str(e.defaultMic)}`, b.controls.defaults.distance !== 5 && `.distance = ${num(b.controls.defaults.distance)}`);
  return `    {\n        ${lines.join(',\n        ')} },`;
}

// --- test data --------------------------------------------------------------------------------
function cabinetAnswer(b) {
  const e = b.engine, own = e.driverOverrides || {}, horn = e.horn || {}, fold = e.foldedHorn || {}, t = b.tests || {};
  const late = t.arrivalsMsAt30cm ? t.arrivalsMsAt30cm.values : {}, low = t.lowEnd || {};
  const option = ((b.controls || {}).insertedAfterBlend || []).find(c => c.id !== 'horn');
  const at = option ? option.choices.indexOf(t.responseDb.settings.match(/at "(.*)"/)[1]) : 0;
  const mic = b.controls ? spec.microphones.find(m => m.name === b.controls.defaults.mic).key : 'm421';
  return `    { ${str(b.id)}, ${str(b.name)}, ${str(b.reference)},
        ${str(e.type)}, ${str(e.driver)}, ${[own.fs, own.fu, own.Vas, e.cols, e.rows, e.frameMm, ...e.boxMm, e.chassisMm, e.volumeL, e.sections || 1, e.fbHz, e.openness, !!e.portRear, !!e.lined, e.panelMm, e.board === 'particle', !!e.brace, e.mount === 'front', e.z0m].map(raw).join(', ')},
        ${[horn.fxHz, horn.distM, horn.polarity || 1, fold.pathM, fold.cutoffHz, fold.upperHz].map(raw).join(', ')}, ${str(mic)}, ${b.controls ? raw(b.controls.defaults.distance) : 10}, ${str(option && option.id)}, ${at},
        ${[low.f3Hz, low.f10Hz, low.fcHz, low.Qtc].map(raw).join(', ')},
        ${list(t.responseDb ? t.responseDb.values : [])},
        ${[t.centreToRimDb && t.centreToRimDb.value, t.farToNearBassDb && t.farToNearBassDb.value, late['nearest other driver'], late['sound from the back'], late.floor, late['horn mouth']].map(raw).join(', ')}, ${str(t.nearestRelative && t.nearestRelative.block)}, ${raw(t.nearestRelative && t.nearestRelative.rmsDb)} }`;
}

function testData() {
  const drivers = Object.entries(spec.drivers).map(([k, d]) => { const v = d.numbers;
    return `    { ${str(k)}, ${[v.SdCm2, v.fsHz, v.ReOhm, v.Qms, v.Qes, v.VasL, v.coilMm, v.ZnomOhm, v.upperHz, v.order].map(raw).join(', ')},\n        { ${v.modes.map(list).join(', ')} } }`; });
  const mics = spec.microphones.map(m => { const v = m.numbers;
    return `    { ${str(m.key)}, ${str(m.name)}, ${[v.pressureShare, v.publishedAtM, v.depthM, v.diaphragmMm, v.ribbonMm, v.body, v.proximity].map(raw).join(', ')},\n        { ${v.curve.map(list).join(', ')} } }`; });
  const blocks = kind => spec.blocks.filter(b => b.engine.kind === kind);
  const answers = blocks('microphone').filter(b => b.engine.mic !== 'flat').map(b => `    { ${str(b.engine.mic)}, ${list(b.tests.responseDb.values)}, ${b.tests.proximityDbAt100Hz.value}, ${b.tests.offAxisDb45At8k.value} }`);
  const voices = blocks('voices').flatMap(b => b.engine.items.map(v => `    { ${str(b.id)}, ${str(v.label)}, ${str(v.box)}, ${str(v.mic)}, ${v.pos}, ${v.dist}, ${str(v.mic2)}, ${raw(v.pos2)}, ${raw(v.dist2)}, ${raw(v.blend)}, ${v.refl}, { ${v.eq.map(list).join(', ')} }, ${raw(v.highCut)},\n        ${list(b.tests.responseDb.values[v.label])} }`));
  const extra = spec.extraCabinets.map(b => cabinetAnswer({ ...b, name: '', reference: '' }));
  const array = (type, name, items) => `inline const std::vector<${type}> ${name} {\n${items.join(',\n')}\n};\n`;
  return `#pragma once
// Numbers and expected answers of research/specs/cab.json, for the CabTest programs.
// Written by scripts/cab-data.js; correct the specification, not this file.
// Nothing in here comes from Source/dsp/effects/cab.

#include <vector>

namespace cabtest
{
struct P2 { double hz, db; };
struct P3 { double hz, q, db; };
struct SpecDriver { const char* key; double area, resonance, resistance, qms, qes, vas, coil, impedance, upper, order; std::vector<P3> modes; };
struct SpecMic { const char* key; const char* name; double pressure, curveAt, depth, diaphragm, ribbon, body, proximity; std::vector<P2> curve; };

struct SpecCabinet
{
    const char* id; const char* name; const char* reference;
    const char* type;               // open, closed, vented, horn
    const char* driver;
    double resonance, upper, vas;   // instead of the driver's own; 0 keeps it
    int columns, rows;
    double frame, width, height, depth, chassis, litres; int sections; double tuning, openness;
    bool rearPort, lined; double panel; bool particle, brace, front; double grille;
    double hornFrom, hornAt, hornSign, path, pathFrom, pathTo;
    const char* mic; double distance;
    const char* option; int optionIndex; // control and setting the answers below belong to
    // Expected.
    double f3, f10, fc, qtc;
    double table[23];
    double centreToRim, farToNear;
    double toDriver, toBack, toFloor, toMouth; // arrivals in ms at 30 cm, 0 where there is none
    const char* relative; double relativeDb;
};

inline const double kHz[23] ${list(spec.testFrequencies)};

${array('SpecDriver', 'kSpecDrivers', drivers)}
${array('SpecMic', 'kSpecMics', mics)}
${array('SpecCabinet', 'kSpecCabinets', blocks('cabinet').map(cabinetAnswer))}
// Blocks that are a microphone only: 10 cm, straight on.
struct SpecMicAnswer { const char* key; double table[23]; double proximity100, side45at8k; };
${array('SpecMicAnswer', 'kSpecMicAnswers', answers)}
// A box that is no block of its own, only heard in one voice.
${array('SpecCabinet', 'kSpecOtherBoxes', extra)}
// Voices of the blocks with stored settings: cabinet, microphones, tone correction, answer.
struct SpecVoice
{
    const char* block; const char* voice; const char* cabinet; const char* mic; double position, distance;
    const char* mic2; double position2, distance2, blend; double reflections;
    std::vector<P3> tone; double highCut; double table[23];
};
${array('SpecVoice', 'kSpecVoices', voices)}} // namespace cabtest
`;
}

// Every block with its controls, and what only the microphones and the matching cabinet have.
function controlsOf(b) {
  if (Array.isArray(b.controls)) return b.controls;
  const list = spec.controlSets[b.controls.set].map(c => ({ ...c })), after = list.findIndex(c => c.id === 'blend') + 1;
  const at = n => typeof n === 'string' ? Math.max(0, spec.microphones.findIndex(m => m.name === n)) : n; // "as in the chosen cabinet" is the first one
  for (const c of list) if (c.id in b.controls.defaults) c.default = c.id === 'mic' ? at(b.controls.defaults.mic) : (Number(b.controls.defaults[c.id]) || c.default);
  list.splice(after, 0, ...(b.controls.insertedAfterBlend || []));
  return [...(b.controls.insertedFirst || []), ...list];
}

function blockData() {
  const names = spec.microphones.map(m => m.name).map(str).join(', ');
  const words = c => c === undefined ? '{}' : c === '@microphones' ? 'kMicrophones' : c.includes('@microphones') ? 'kOffAndMicrophones' : `{ ${c.map(str).join(', ')} }`;
  const control = c => `{ ${str(c.id)}, ${str(c.name)}, ${str(c.unit)}, ${raw(c.min)}, ${raw(c.max)}, ${raw(c.default)}, ${/^skew/.test(c.taper) ? c.taper.slice(5) : 1}, ${words(c.choices)} }`;
  const blocks = spec.blocks.map(b => `    { ${[b.id, b.name, b.reference, b.category, b.method, b.engine.kind].map(str).join(', ')},\n      { ${controlsOf(b).map(control).join(',\n        ')} } }`);
  const mics = spec.blocks.filter(b => b.engine.kind === 'microphone' && b.engine.mic !== 'flat'), points = v => `{ ${v.map(list).join(', ')} }`;
  const switches = [], close = [];
  for (const b of mics) {
    for (const c of b.components.filter(c => c.name.startsWith('switch '))) {
      const control = b.controls.find(x => x.name === c.name.slice(7)), one = (at, v) => switches.push(`    { ${str(b.id)}, ${str(control.id)}, ${at}, ${points(v)} }`);
      if (Array.isArray(c.value)) one(1, c.value);
      else if (typeof c.value === 'object') for (const [k, v] of Object.entries(c.value)) one(control.choices.indexOf(k), v);
    }
    for (const c of b.tests.makersOwnProximityCurves || []) close.push(`    { ${str(b.id)}, ${str(b.engine.mic)}, ${c.distanceM}, ${points(c.publishedDb)}, ${points(c.modelDb)}, ${c.tolerance.match(/[\d.]+/)[0]} }`);
  }
  const near = mics.map(b => `    { ${str(b.id)}, ${str(b.engine.mic)}, ${str(b.tests.nearestRelative.microphone)}, ${b.tests.nearestRelative.rmsDb} }`);
  const pairs = spec.blocks.find(b => b.id === 'cab.matched').engine.items.map(x => `    { ${str(x.label)}, ${str(x.cabinet)} }`);
  const closest = spec.blocks.filter(b => b.engine.kind === 'voices').map(b => { const v = b.tests.voicesDiffer; return `    { ${str(b.id)}, ${v.closestPair.map(str).join(', ')}, ${v.rmsDb} }`; });
  const array = (type, name, items) => `inline const std::vector<${type}> ${name} {\n${items.join(',\n')}\n};\n`;
  return `#pragma once
// Every block of research/specs/cab.json with its controls, and the numbers that only the
// microphones and the matching cabinet have. For the CabTest programs. Written by
// scripts/cab-data.js; correct the specification, not this file.
// Nothing in here comes from Source/dsp/effects/cab.

#include "CabTestData.h"

namespace cabtest
{
inline const std::vector<const char*> kMicrophones { ${names} };
inline const std::vector<const char*> kOffAndMicrophones { "Off", ${names} };

struct SpecControl { const char* id; const char* name; const char* unit; double min, max, start, skew; std::vector<const char*> choices; };
struct SpecBlock { const char* id; const char* name; const char* reference; const char* category; const char* method; const char* kind; std::vector<SpecControl> controls; };

${array('SpecBlock', 'kSpecBlocks', blocks)}
// Switches of microphones that are given as a table; 0 dB above its last point.
struct SpecSwitch { const char* block; const char* control; int position; std::vector<P2> table; };
${array('SpecSwitch', 'kSpecSwitches', switches)}
// Curves the makers publish for a small distance, against 1 kHz, and what the formula gives.
struct SpecClose { const char* block; const char* mic; double metres; std::vector<P2> published, formula; double meanError; };
${array('SpecClose', 'kSpecClose', close)}
// The most similar microphone at 10 cm, RMS over the test frequencies.
struct SpecNeighbour { const char* block; const char* mic; const char* neighbour; double db; };
${array('SpecNeighbour', 'kSpecNeighbours', near)}
// The two most similar voices of a block, RMS over the test frequencies up to 6.3 kHz.
struct SpecTwins { const char* block; const char* one; const char* other; double db; };
${array('SpecTwins', 'kSpecTwins', closest)}
struct SpecPairing { const char* amplifier; const char* cabinet; };
${array('SpecPairing', 'kSpecPairings', pairs)}} // namespace cabtest
`;
}

const [what, ...ids] = process.argv.slice(2);
const save = (file, text) => { fs.writeFileSync(file, text); console.log(file); };
if (what === 'tables') { save(path.join(family, 'Drivers.cpp'), driverTable()); save(path.join(family, 'Microphones.cpp'), microphoneTable()); }
else if (what === 'tests') save(path.join(root, 'Tests/CabTestData.h'), testData());
else if (what === 'blocks') save(path.join(root, 'Tests/CabTestBlocks.h'), blockData());
else if (what === 'rows' && ids.length) console.log(ids.map(row).join('\n'));
else { console.error('usage: cab-data.js tables | tests | blocks | rows <id> ...'); process.exit(2); }
