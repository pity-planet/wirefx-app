// Writes the parts lists of the amplifiers and the numbers their tests compare with.
//
//   node scripts/amp-tables.js <project>
//
// From research/specs/amp.json and scripts/amp-trims.json:
//   Source/dsp/effects/amp/TubeTable.cpp    constants of the tube types
//   Source/dsp/effects/amp/Tables<n>.cpp    the blocks, a third of the specification per file
//   Tests/AmpTestData<n>.h                  what the specification expects of them
//
// The blocks after number 110 have no netlist: scripts/amp-path-tables.js writes those.
// Docs/amp-engine.md says how a block is added.
const fs = require('fs'), path = require('path');
const root = process.argv[2];
const { reference } = require('./amp-reference.js');
const spec = JSON.parse(fs.readFileSync(path.join(root, 'research/specs/amp.json'), 'utf8'));
const trimFile = path.join(root, 'scripts/amp-trims.json');
const trims = fs.existsSync(trimFile) ? JSON.parse(fs.readFileSync(trimFile, 'utf8')) : {};
const source = path.join(root, 'Source/dsp/effects/amp'), tests = path.join(root, 'Tests');

const str = s => {
  if (/[^\x20-\x7e]/.test(s)) throw Error('not plain ASCII: ' + s);
  return JSON.stringify(s);
};
const num = x => {
  if (typeof x !== 'number' || !isFinite(x)) throw Error('not a number: ' + x);
  const s = String(x);
  return /[.e]/.test(s) ? s : s + '.0';
};
const flt = x => num(x) + 'f';
const write = (file, text) => { fs.writeFileSync(file, text); console.log(path.relative(root, file), (text.length / 1024).toFixed(0) + ' KB'); };
const head = 'Written by scripts/amp-tables.js from research/specs/amp.json: change those, not this file.';

// --- thirds of the specification, by position ----------------------------------------
const THIRDS = [[1, 43], [44, 85], [86, 110]];

// --- what the specification says in words ----------------------------------------------
const LAWS = { A: 'audio15', B: 'linear', C: 'reverse15', A5: 'audio5', A10: 'audio10', A15: 'audio15', A20: 'audio20', A30: 'audio30' };
const BASS = b => /bass/i.test(b.reference + b.id) || /Ampeg|SWR|Gallien|AD200|Terror Bass|DB751/.test(b.reference);

// Source resistance of the high-voltage supply: rectifier (engine.supply.sourceOhm) and winding.
function rectifierOhm(name) {
  if (/GZ34 pair/.test(name)) return 37.5;
  if (/GZ34|5AR4/.test(name)) return 75;
  if (/EZ81/.test(name)) return 120;
  if (/5Y3/.test(name)) return 400;
  if (/2 x 5U4/.test(name)) return 100;
  if (/5U4/.test(name)) return 200;
  if (/multiplier/.test(name)) return 200;               // each half is charged once a period: typical for 40 uF
  if (/silicon/.test(name)) return 2;
  throw Error('rectifier: ' + name);
}
// 150 ohm up to 15 W, 80 ohm at 40 W, 40 ohm at 100 W; above that in proportion to the load.
const windingOhm = w => w <= 15 ? 150 : w <= 40 ? 150 * Math.pow(80 / 150, Math.log(w / 15) / Math.log(40 / 15)) : w <= 100 ? 80 * Math.pow(0.5, Math.log(w / 40) / Math.log(2.5)) : 4000 / w;

// The part or tube behind which the added master control sits, where it is not the
// input capacitor of the phase inverter. `part@node`: at another node than the preamp output.
// In front of the capacitor to an output grid it needs a driver of little resistance: the
// engine cuts the amplifier at this control, and when the grid conducts, the two halves chase
// each other. Behind 270k, as in the single six, that howled near 48 kHz.
const BEHIND_MASTER = {
  'amp.pocket-tweed': 'OUT.C1', 'amp.wide-tweed': 'V2A', 'amp.black-panel-12': 'C4', 'amp.pictorial-80': 'V2A',
  'amp.stadium-300': 'P1', 'amp.flip-top-30': 'V3A',
  'amp.small-terror-500': 'PM.A', 'amp.single-six-10': 'OUT.V1@OUT.d1', 'amp.catalogue-60': 'C12', 'amp.charlie-18': 'V4A@g2',
  'amp.transistor-chorus-120': 'C22', 'amp.pentode-tweed-15': 'V3A@g2', 'amp.stadium-anniversary': 'P1', 'amp.modern-tweed-15': 'V2A',
};
// Rated watts where the list of published figures has none in one number.
const RATED = {
  'amp.transistor-chorus-120': 60,                        // of each of the two power amplifiers
  'amp.rock-solid-800': 300, 'amp.twin-voice-15': 15,
};
// Where the graphic equaliser sits: the node before it and the part after it.
const EQUALISER = { 'amp.cascade-two': ['mw', 'V5.Ci'], 'amp.cascade-four': ['ow', 'V5.Ci'], 'amp.twelve-pack-bass': ['fx', 'MV'] };
// Controls at which the maker printed signal levels, 0 to 10 or a choice.
const LEVEL_SETTINGS = {
  'amp.striped-100': { gain: 2, treble: 5, middle: 5, bass: 5, master: 5, presence: 5 },
  'amp.stadium-classic': { gain: 10, drive: 5, bass: 5, middle: 5, treble: 5 },
  'amp.touring-1200': { gain: 10, bass: 5, middle: 5, treble: 5 },
  'amp.silver-panel-100': { volume: 10, treble: 10, bass: 10, master: 10, channel: 'Bass' },
  'amp.transistor-chorus-120': { volume: 10, distortion: 0 },
  'amp.rock-solid-800': { volume: 10, treble: 10, himid: 10, lomid: 10, bass: 10, boost: 10, master: 10 },
};
// Names for the knobs of blocks whose original prints the same word twice.
const NAMES_OF = {
  'amp.transistor-chorus-120': { dist: 'Distortion Switch' }, 'amp.rock-solid-800': { boostsw: 'Boost Switch' },
};

// Transistor outputs end in a corner. With the settings of the specification a guitar at
// the level of the bench sits at the rails for up to half of the time, so these start lower.
const DEFAULTS = {
  'amp.small-terror-500': { volume: 3 }, 'amp.transistor-chorus-120': { volume: 1, distortion: 0, jack: 1 },
  'amp.studio-hybrid-400': { gain: 3, master: 2 }, 'amp.studio-hybrid-900': { gain: 3, master: 3 },
  'amp.rock-solid-800': { volume: 2, master: 3 }, 'amp.fet-tower-750': { gain: 4, master: 3 },
  // Where players set them, for a guitar at -18 dBFS: clean ones clean and full, those that are
  // loved for the edge at that edge, so that the pick decides, and tight ones with less bass.
  'amp.wide-tweed': { volumeb: 5 }, 'amp.four-ten-tweed': { volumeb: 4.5, middle: 6 },
  'amp.black-panel-22': { volume: 3.6 }, 'amp.black-panel-85': { volume: 3, bass: 4.5 }, 'amp.black-panel-40': { volume: 3.2 },
  'amp.black-panel-pro': { volume: 3.2 }, 'amp.black-panel-12': { volume: 3.6 },
  'amp.london-45': { volumeb: 5, middle: 6 }, 'amp.london-50-early': { volumeb: 6, middle: 6, bass: 3.5, presence: 5 },
  'amp.london-100': { volumeb: 7, middle: 7, bass: 3.5, presence: 5 },
  'amp.pentode-15': { volume: 4 }, 'amp.pentode-30': { volumeb: 4.5 },
  'amp.top-boost-30': { volume: 2.6, treble: 6, bass: 4.5 }, 'amp.top-boost-modern': { volume: 2.6, treble: 6 },
  'amp.high-headroom-100': { volumeb: 4, presence: 5 }, 'amp.valve-200': { gain: 2.5 }, 'amp.class-a-30': { volumeb: 3.2, volumen: 3.2 },
  'amp.touch-express': { volume: 2.8, presence: 4 },
  'amp.twin-rectifier-100': { gain: 6, treble: 6, bass: 3, presence: 5.5 }, 'amp.saturation-100': { bass: 4 },
  'amp.wide-open-100': { gain: 3.5 }, 'amp.monolith-150': { bass: 4, treble: 6, presence: 5 },
  'amp.stadium-300': { volume: 1.6, middle: 6 }, 'amp.stadium-anniversary': { volume: 2.6, middle: 6 },
  'amp.silver-panel-bass': { volume: 4 }, 'amp.silver-panel-100': { volume: 5.5 },
  'amp.master-lead-100': { gain: 6.5, presence: 5 }, 'amp.master-lead-50': { gain: 6.5, presence: 5 }, 'amp.hot-british-100': { gain: 6 },
  'amp.block-letter-120': { gain: 6 }, 'amp.cascade-two': { volume: 7 }, 'amp.anniversary-lead': { lead: 6 }, 'amp.pictorial-80': { volume: 6 }, 'amp.plate-75': { volume: 6 },
  'amp.two-era-20': { volume: 4 }, 'amp.glass-clean': { gain: 3.5 }, 'amp.even-clean': { gain: 4 },
};

// Slips in the specification that its frequency-domain numbers cannot show.
const CORRECTIONS = {
  // The feedback enters the driven grid of the phase inverter, so the secondary has to be
  // turned round. As listed the feedback is positive (its own check says -8.4 dB) and the
  // amplifier howls.
  'amp.silver-panel-bass': rows => { const n = rows.find(v => v.ref === 'OT').nodes; [n[0], n[2]] = [n[2], n[0]]; },
  // The grid of V5 has the same name in both voices, but the tube before it drives it in one
  // and the tube before that in the other. The engine divides the amplifier once for all
  // switch positions and lost 0.5 dB at 5 kHz there: two names for two places.
  'amp.three-in-one-lead': rows => { for (const v of rows) if ((v.when || {}).voice === 'Crunch') v.nodes = v.nodes.map(n => n === 'g4' ? 'g4c' : n); },
};

// Things that the specification describes in words but leaves out of its parts list, and
// parts whose listed form cannot do what its role says. None of it changes the response to
// a small signal at the default settings. The text is added to the note of the block.
const OPEN = 1e7; // ohm: a control that must not load the circuit
// The steady voltage at the foot of the phase inverter drives a current through the feedback
// resistor into the grounded secondary, and through a depth control that sits in between: the
// control thumps when it is turned, and a preset with it at 0 begins with a thump. In designs
// of our own a capacitor stops that current. It reaches down to 0.2 Hz.
const stopFeedbackCurrent = rows => {
  const r = rows.find(v => v.ref === 'RFB');
  rows.push({ ref: 'CFB', type: 'capacitor', nodes: [r.nodes[0], 'fs'], value: 47e-6, ...(r.when ? { when: r.when } : {}) });
  r.nodes[0] = 'fs';
  return rows;
};
const ADDITIONS = {
  // The engine takes one ideal gain per node: the bypass is a contact instead of a second one.
  'amp.smooth-lead-100': {
    change: rows => {
      const on = rows.find(v => v.ref === 'FET' && v.when.fet === 'On'), off = rows.find(v => v.ref === 'FET' && v.when.fet === 'Off');
      on.nodes[1] = 'fx';
      Object.assign(off, { ref: 'FET.off', type: 'resistor', value: 1 });
      return [...rows, { ref: 'FET.on', type: 'resistor', nodes: ['fx', 'fi'], value: 1, when: { fet: 'On' } }];
    },
  },
  // As listed the control does nothing up to 8 and shorts the signal to ground at 10. Turned
  // up it now takes away the resistance that passes the lows around the 1 nF, and the
  // resistance to ground behind it ends at 220k: 0 is full bass, 10 cuts below 1 kHz.
  // Without a bass control nothing keeps the steady voltage of the follower away from the
  // treble and master controls, 116 V across the latter: each turn of it thumped in the
  // loudspeaker. 47 nF ahead of the master take it off and cost 0.01 dB at 82 Hz.
  'amp.high-pass-tweed': {
    change: rows => {
      rows.find(v => v.ref === 'HPB').control = 'hpf';
      rows.find(v => v.ref === 'HPR').nodes[1] = 'h0';
      rows.find(v => v.ref === 'P_master').nodes[2] = 'tc';
      return stopFeedbackCurrent([...rows, { ref: 'HPF', type: 'resistor', nodes: ['h0', '0'], value: 220000 }, { ref: 'CTM', type: 'capacitor', nodes: ['to', 'tc'], value: 47e-9 }]);
    },
  },
  'amp.open-loop-30': { change: stopFeedbackCurrent },
  // The second tube is biased so warm that its grid draws 65 nA at rest. Through the gain
  // control that is a voltage that changes with every turn, and three more stages make a
  // thump of it that is as loud as the guitar. Behind a capacitor the grid has its own leak.
  'amp.slow-burn': {
    change: rows => {
      rows.find(v => v.ref === 'V_5').nodes[1] = 'g5';
      return [...rows, { ref: 'C_4', type: 'capacitor', nodes: ['w_4', 'g5'], value: 100e-9 }, { ref: 'R_4', type: 'resistor', nodes: ['g5', '0'], value: 1e6 }];
    },
  },
  'amp.heavy-bottom': { change: stopFeedbackCurrent },
  // The listed frequency control is a resistor in series with a fixed coil: it changes the
  // depth and not the frequency. The role of the coil is a gyrator, so here is one, and the
  // control turns the resistor that sets its inductance: 0.4 to 10 H, 2.5 kHz to 500 Hz.
  'amp.modded-fifty': {
    note: 'The coil of the pre mid control is simulated with an amplifier; its range of 500 Hz to 2.5 kHz is chosen.',
    change: rows => [...rows.filter(v => !/^(PM1|PMF|PML|PMG)$/.test(v.ref)),
      { ref: 'PMG', type: 'rheostat', nodes: ['pm1', 'pm2'], value: 500000, taper: 'A', control: 'premid' },
      { ref: 'PM1', type: 'capacitor', nodes: ['pm2', 'pm3'], value: 10e-9 },
      { ref: 'PM2', type: 'resistor', nodes: ['pm3', 'pm5'], value: 1000 },
      { ref: 'PM3', type: 'capacitor', nodes: ['pm3', 'pm4'], value: 10e-9 },
      { ref: 'PMF', type: 'rheostat', nodes: ['pm4', 'pm6'], value: 1000000, taper: 'A', control: 'premidfc_inv' },
      { ref: 'PM4', type: 'resistor', nodes: ['pm6', '0'], value: 39000 },
      { ref: 'PMA', type: 'ideal gain', nodes: ['pm4', 'pm5'], value: 1 }],
  },
  // Class D module: a clean gain that ends at 44.7 V rms.
  'amp.small-terror-500': {
    note: 'The gain of the power module is not published; 26 dB is assumed.',
    change: rows => {
      // The filters of the supply are named like those of the other blocks.
      for (const v of rows) if (['R34', 'C26', 'R39', 'C11', 'R9', 'C1'].includes(v.ref)) v.ref = 'PS.' + v.ref;
      rows.push(
        { ref: 'PM.A', type: 'op-amp', nodes: ['po', 'pm', 'spk'], value: 'class D module', rails: [-63.2, 63.2] },
        { ref: 'PM.Rf', type: 'resistor', nodes: ['spk', 'pm'], value: 19000 }, { ref: 'PM.Rg', type: 'resistor', nodes: ['pm', '0'], value: 1000 },
        { ref: 'RL', type: 'resistor', nodes: ['spk', '0'], value: 4 });
      return rows;
    },
    taps: { speaker: 'spk' },
  },
  // Two forward diodes face each other and never conduct: the clamp needs their breakdown.
  'amp.extended-range-50': {
    note: 'The voltage of the clamp behind the master control is chosen: 16 V, two Zener diodes back to back.',
    change: rows => [...rows.filter(v => !['ZM1', 'ZM2', 'RZM2'].includes(v.ref)), { ref: 'ZM', type: 'clamp', nodes: ['w_21', 'zm2'], clampV: 16 }],
  },
  // The listed parts have 133 dB of gain from the jack to the loudspeaker, 30 dB more than
  // any other amplifier here: the hiss of the guitar alone would drive the output to its
  // limit. The return of the effects loop sits right after the listed send. Six stages still
  // share two filters, so the first one gets a filter of its own.
  'amp.tight-german-100': {
    note: 'The listed stages alone would have 30 dB more gain than any other amplifier here, so the return of the effects loop is assumed to attenuate by 27 dB. The first stage has a supply filter of its own.',
    change: rows => {
      rows.find(v => v.ref === 'V1A.Ra').nodes[0] = 'B5';
      rows.splice(rows.findIndex(v => v.ref === 'PS.CB4') + 1, 0, { ref: 'PS.RB5', type: 'resistor', nodes: ['B4', 'B5'], value: 2200 }, { ref: 'PS.CB5', type: 'capacitor', nodes: ['B5', '0'], value: 100e-6 });
      rows.find(v => v.ref === 'V3B').nodes[1] = 'rt';
      return [...rows, { ref: 'RT1', type: 'resistor', nodes: ['sn', 'rt'], value: 100000 }, { ref: 'RT2', type: 'resistor', nodes: ['rt', '0'], value: 4700 }];
    },
  },
  // Screens and preamplifier hang on a second supply of half the voltage. The supply solver
  // has one rectifier: the screen voltage follows the plate supply, and the filters of the
  // preamplifier get the same 372 V behind 4.7k from a divider across the plate supply.
  'amp.panel-bass-300': {
    note: 'The screen supply follows the plate supply; its own filter is not computed.',
    change: rows => {
      const drop = rows.findIndex(v => v.ref === 'PS.RBP'), b1 = rows.find(v => v.ref === 'HT').value, half = rows.find(v => v.ref === 'VSC').value, ohm = rows[drop].value;
      rows.splice(drop, 1, { ref: 'PS.RBP', type: 'resistor', nodes: ['B1', 'BP'], value: +(ohm * b1 / half).toPrecision(6) },
        { ref: 'PS.RBL', type: 'resistor', nodes: ['BP', '0'], value: +(ohm * b1 / (b1 - half)).toPrecision(6) });
      return rows;
    },
  },
  // Two controls that turn the value of a capacitor. A capacitor whose foot follows a share
  // of the voltage at its head acts like one that is smaller by that share.
  'amp.build-your-own': {
    note: 'Edge and Character change capacitors by moving their feet with a buffer.',
    change: rows => {
      const edge = rows.find(v => v.ref === 'CED');
      edge.value = 330e-12; edge.nodes[1] = 'ed.o';
      rows.push(
        { ref: 'ED.P', type: 'pot', nodes: ['n5', 'ed.w', '0'], value: OPEN, taper: 'A30', control: 'edge' },
        { ref: 'ED.A', type: 'ideal gain', nodes: ['ed.w', 'ed.o'], value: 1 });
      // 0.3 to 3 times the listed value, once at the middle of the travel.
      const top = OPEN / 9, half = 2 / 3, load = 1 / (1 / (0.5 * OPEN * (1 - half) / half - top) - 2 / OPEN);
      for (const [cap, tube] of [['CK1', 'V1'], ['CK2', 'V2']]) {
        const head = tube + '.k', foot = 'ch.' + tube;
        for (const v of rows) if (v.ref === cap) { v.value = +(3 * v.value).toPrecision(6); v.nodes[1] = foot + 'o'; }
        rows.push(
          { ref: 'CH.' + tube + 't', type: 'resistor', nodes: [head, foot + 't'], value: Math.round(top) },
          { ref: 'CH.' + tube + 'p', type: 'pot', nodes: ['0', foot + 'w', foot + 't'], value: OPEN, taper: 'B', control: 'character_inv' },
          { ref: 'CH.' + tube + 'l', type: 'resistor', nodes: [foot + 'w', foot + 't'], value: Math.round(load) },
          { ref: 'CH.' + tube + 'a', type: 'ideal gain', nodes: [foot + 'w', foot + 'o'], value: 1 });
      }
      return rows;
    },
  },
};

// Grids beside which a network hangs that touches nothing but grids. The engine cuts the
// amplifier at the grids and would solve such a network apart from what drives it, which
// costs accuracy: a wire of 1 ohm to the tube keeps the node on the side of its driver.
const GRID_WIRES = {
  'amp.stadium-classic': ['g4'], 'amp.twin-voice-15': ['OUT.d1', 'OUT.d2'], 'amp.modded-fifty': ['pm1'], 'amp.full-range-clean': ['qo2'], 'amp.fet-tower-750': ['qt'], 'amp.build-your-own': ['n5'],
};

// Stages that have to be solved together. The engine cuts the amplifier at the grids and
// predicts what the next stage will draw. A plate that swings a hundred volts within one step
// and drives a grid directly makes that prediction miss, and what is missing comes one step
// late: a loud steady note then turned into noise. A resistor of 1 Tohm between the plates (or
// cathodes) of two stages changes nothing but where the cuts are. AmpTestMoreBSteady finds
// the blocks that need it. No longer needed once the engine repeats such a step.
const TOGETHER = {
  'amp.modern-tweed-15': [['V2A.p', 'q1']], 'amp.two-era-20': [['V1.p', 'V2.p'], ['V3.p', 'PI.b']],
  'amp.block-letter-modern': [['V_8.p', 'V_15.p'], ['V_21.p', 'V_28.p']], 'amp.aggression-120': [['V2.p', 'V4.p']],
  'amp.four-voice-100': [['V3.p', 'V4.p'], ['F_20.k', 'PI.b']], 'amp.map-maker': [['V_1.p', 'V_8.p'], ['F_21.k', 'PI.b']],
  'amp.glass-clean': [['V2.p', 'PI.b']], 'amp.chime-open': [['PI.b', 'OUT.k']],
  'amp.fast-attack': [['V_8.p', 'V3.p'], ['F_20.k', 'PI.b']], 'amp.deep-saturation': [['V5.p', 'PI.b']],
};

// Three stages with a lot of gain on one filter feed back through its remaining resistance
// and howl below 100 Hz, some of them already at their default settings. The filters of
// these behavioural blocks are our own choice, so they are larger here than in the
// specification: 100 uF instead of 22 uF. The blocks where that happened with all controls
// at 10, and their close relatives.
const LARGE_FILTERS = new Set(['tight-german-100', 'smooth-lead-100', 'full-low-100', 'block-letter-modern', 'aggression-120', 'four-voice-100', 'extended-range-50', 'map-maker', 'granite-feedback', 'fast-attack', 'deep-saturation',
  'power-grid', 'slow-burn', 'long-note', 'hard-stop', 'heavy-bottom', 'full-range-clean', 'big-cab-crunch', 'vintage-plus', 'wall-of-iron', 'string-clear-crunch', 'wide-gain', 'core-gain',
  'dense-mid-gain', 'mix-ready-gain', 'hard-edge-gain', 'straight-drive', 'levelled-lead', 'build-your-own', 'valve-200', 'bass-guitar-drive', 'bass-guitar-metal'].map(s => 'amp.' + s));

// Followers drive the output grids here and nothing charges up: the control would do nothing.
const NO_BIAS_SHIFT = new Set(['amp.stadium-anniversary']);

// Diodes in series that conduct together: far above their saturation currents they act
// like one diode whose emission coefficients add up. [first node, last node, refs].
const DIODE_STRINGS = { 'amp.anniversary-lead': [['L', '0', ['LED1', 'D1', 'D2']], ['0', 'L', ['D3', 'LED2']]] };

// Stereo combos: everything from this part on is there twice, the second one behind a
// chorus (SecondSide.h). Controls of the chorus come after those of the drawing.
const STEREO = {
  'amp.transistor-chorus-120': {
    from: 'C22',
    knobs: [
      { id: 'chorus', name: 'Vibrato / Chorus', unit: 'choice', def: 1, choices: ['Vibrato', 'Off', 'Chorus'] },
      { id: 'chorusSpeed', name: 'Speed', def: 5 },
      { id: 'chorusDepth', name: 'Depth', def: 5 },
    ],
    note: 'Chorus and vibrato follow the published behaviour: a 1024-stage bucket-brigade delay in front of the second power amplifier, fixed speed and depth for the chorus, knobs for the vibrato, which plays on both sides. Their speeds, depths, delay time and filters are chosen, the delay adds no noise.',
  },
};

// --- one block ------------------------------------------------------------------------------
const EXTRA = {
  powerAmp: { id: 'powerAmp', name: 'Power Amp', unit: 'onOff', def: 1 },
  masterVolume: { id: 'masterVolume', name: 'Master', def: 10 },
  sag: { id: 'sag', name: 'Sag', def: 5 },
  ripple: { id: 'ripple', name: 'Ripple', def: 5 },
  hum: { id: 'hum', name: 'Hum', def: 0 },
  bias: { id: 'bias', name: 'Bias', def: 5 },
  biasShift: { id: 'biasShift', name: 'Bias Shift', def: 5 },
  level: { id: 'level', name: 'Level', unit: 'decibel', def: 0 },
};

// The parts list of a block as it is built: corrected, with diode strings joined and the
// graphic equaliser in place.
function partsOf(b) {
  let rows = b.values.map(v => ({ ...v, nodes: [...v.nodes] }));
  if (CORRECTIONS[b.id]) CORRECTIONS[b.id](rows);
  if (ADDITIONS[b.id]) rows = ADDITIONS[b.id].change(rows, b);
  for (const [from, to, refs] of DIODE_STRINGS[b.id] || []) {
    const parts = refs.map(r => rows.find(v => v.ref === r)), n = parts.reduce((s, v) => s + v.n, 0);
    const is = Math.exp(parts.reduce((s, v) => s + v.n * Math.log(v.is), 0) / n);
    rows = rows.filter(v => !refs.includes(v.ref));
    rows.push({ ref: refs.join('+'), type: 'diode', nodes: [from, to], is: +is.toPrecision(5), n: +n.toFixed(4) });
  }

  // Resistors at the grids and screens of parallel output tubes: one row per side with the
  // value printed at each tube. The row carries the current of all of them.
  for (const v of rows) if (v.perTubeOnOriginal > 1) v.value = +(v.value / v.perTubeOnOriginal).toPrecision(6);
  if (LARGE_FILTERS.has(b.id)) for (const v of rows) if (/^PS\.CB[P34]$/.test(v.ref)) v.value = 100e-6;
  for (const node of GRID_WIRES[b.id] || []) {
    for (const v of rows) if (/^(triode|pentode)$/.test(v.type) && v.nodes[1] === node) v.nodes[1] = node + '.g';
    rows.push({ ref: 'WIRE.' + node, type: 'resistor', nodes: [node, node + '.g'], value: 1 });
  }
  (TOGETHER[b.id] || []).forEach((nodes, i) => {
    for (const n of nodes) if (!rows.some(v => v.nodes.includes(n))) throw Error(b.id + ': no node ' + n);
    rows.push({ ref: 'TIE.' + (i + 1), type: 'resistor', nodes: [...nodes], value: 1e12 });
  });

  // Graphic equaliser: coil, capacitor and resistor from each slider to ground, the
  // slider between the two inputs of an ideal amplifier. A buffer feeds it.
  if (b.graphicEqualiser) {
    const [at, ref] = EQUALISER[b.id], next = rows.find(v => v.ref === ref);
    next.nodes[next.nodes.indexOf(at)] = 'eq.x';
    const on = { eqOn: 1 }, farad = s => parseFloat(s) * (/u/.test(s) ? 1e-6 : 1e-9);
    // One row of the specification gives two coils: 1.0 H for the Mark IV, 1.5 H for the IIC+.
    const henry = s => parseFloat(/IIC/.test(b.reference) && s.includes('/') ? s.split('/')[1] : s);
    rows.push({ ref: 'EQ.off', type: 'resistor', nodes: [at, 'eq.x'], value: 1, when: { eqOn: 0 } });
    rows.push({ ref: 'EQ.in', type: 'ideal gain', nodes: [at, 'eq.i'], value: 1, when: on });
    rows.push({ ref: 'EQ.Rs', type: 'resistor', nodes: ['eq.i', 'eq.p'], value: 3300, when: on });
    rows.push({ ref: 'EQ.Rf', type: 'resistor', nodes: ['eq.m', 'eq.o'], value: 3300, when: on });
    rows.push({ ref: 'EQ.A', type: 'op-amp', nodes: ['eq.p', 'eq.m', 'eq.o'], value: 'discrete', rails: [-150, 150], when: on });
    rows.push({ ref: 'EQ.on', type: 'resistor', nodes: ['eq.o', 'eq.x'], value: 1, when: on });
    b.graphicEqualiser.bands.forEach((band, i) => {
      const n = 'eq.' + (i + 1), slider = b.graphicEqualiser.sliderIds[i];
      rows.push({ ref: 'EQ.P' + (i + 1), type: 'pot', nodes: ['eq.m', n + 'w', 'eq.p'], value: 50000, taper: 'B', control: slider + '_inv', when: on });
      rows.push({ ref: 'EQ.R' + (i + 1), type: 'resistor', nodes: [n + 'w', n + 'r'], value: band.seriesOhm, when: on });
      rows.push({ ref: 'EQ.C' + (i + 1), type: 'capacitor', nodes: [n + 'r', n + 'c'], value: farad(band.capacitor), when: on });
      rows.push({ ref: 'EQ.L' + (i + 1), type: 'inductor', nodes: [n + 'c', '0'], value: henry(band.inductor), windingOhm: 100, when: on });
    });
  }

  return rows;
}

function block(b) {
  const ids = b.params.map(p => p.id);
  const knobs = b.params.map(p => ({ id: p.id, name: (NAMES_OF[b.id] || {})[p.id] || p.name, unit: p.choices ? 'choice' : p.unit, def: { ...{ [p.id]: p.def }, ...DEFAULTS[b.id] }[p.id], choices: p.choices }));
  if (STEREO[b.id]) knobs.push(...STEREO[b.id].knobs);
  const extraParams = b.extraParams.filter(e => e !== 'biasShift' || !NO_BIAS_SHIFT.has(b.id));
  for (const e of extraParams) {
    const k = { ...EXTRA[e] };
    if (ids.includes(k.id)) { k.id += 'Trim'; k.name += ' Trim'; } // the original has a control of that name
    knobs.push({ ...k, extra: e });
  }
  let rows = partsOf(b);
  const hasTransformer = rows.some(v => /^output transformer/.test(v.type));
  if (hasTransformer) knobs.push({ id: 'load', name: 'Load', unit: 'choice', def: 0, choices: ['Loudspeaker', 'Resistor'], extra: 'load' });
  const index = id => knobs.findIndex(k => k.id === id);

  // Coupling capacitors that the grid current of the output tubes charges. The tubes may
  // be driven by followers, then it is the grid current of the followers.
  const linear = v => v.type === 'resistor' || v.type === 'pot';
  const known = new Set(['0', 'in', ...rows.filter(v => v.type === 'supply').map(v => v.nodes[0]), ...rows.filter(v => /^PS\./.test(v.ref)).flatMap(v => v.nodes)]);
  const charges = {};
  const reach = grid => {
    const seen = new Set([grid]), queue = [grid];
    for (const n of queue) for (const v of rows) if (linear(v) && v.nodes.includes(n))
      for (const m of v.type === 'pot' ? v.nodes.slice(1) : v.nodes) if (v.nodes.slice(v.type === 'pot' ? 1 : 0).includes(n) && !known.has(m) && !seen.has(m)) { seen.add(m); queue.push(m); }
    return seen;
  };
  const mark = tube => {
    const near = reach(tube.nodes[1]);
    let found = false;
    for (const v of rows) {
      if (v.type !== 'capacitor' || /^PS/.test(v.ref)) continue;
      const [a, z] = v.nodes, driver = n => rows.some(q => q.type === 'triode' && (q.nodes[0] === n || q.nodes[2] === n));
      if (near.has(z) && !near.has(a) && driver(a)) { charges[v.ref] = [tube.ref, false]; found = true; }
      else if (near.has(a) && !near.has(z) && driver(z)) { charges[v.ref] = [tube.ref, true]; found = true; }
    }
    if (!found) for (const q of rows) if (q.type === 'triode' && near.has(q.nodes[2])) mark(q);
  };
  if (extraParams.includes('biasShift')) {
    for (const v of rows) if (v.type === 'pentode' && /^OUT\./.test(v.ref)) mark(v);
    if (!Object.keys(charges).length) throw Error(b.id + ': no coupling capacitor at the output grids');
  }

  // Added master control.
  const tap = b.taps.preampOut;
  if (b.extraParams.includes('masterVolume')) {
    const [ref, at = tap] = (BEHIND_MASTER[b.id] || '').split('@');
    const behind = ref ? rows.filter(v => v.ref === ref) : rows.filter(v => /\.Ci$/.test(v.ref) && v.nodes.includes(at));
    if (behind.length !== 1) throw Error(b.id + ': master control behind ' + behind.map(v => v.ref));
    const v = behind[0], slot = v.type === 'triode' || v.type === 'pentode' ? 1 : v.nodes.indexOf(at);
    if (v.nodes[slot] !== at) throw Error(b.id + ': master control');
    v.nodes[slot] = at + '~';
    rows.push({ ref: 'MASTER', type: 'master', nodes: [at, at + '~'] });
  }

  // Where the printed grid voltage and the tube constants do not suit each other, the
  // specification names the voltage that gives the usual idle current.
  const stageCheck = b.checks.find(c => c.what === 'output stage');
  if (stageCheck && stageCheck.modelGridBiasV) for (const v of rows) if (v.ref === 'OUT.VB') v.model = stageCheck.modelGridBiasV;

  const choice = (id, name) => { const k = knobs[index(id)]; if (k.unit === 'onOff') return +name; const i = k.choices.indexOf(name); if (i < 0) throw Error(b.id + ': ' + id + ' = ' + name); return i; };
  const part = v => {
    const n = v.nodes.map(str).join(', '), r = str(v.ref);
    let c;
    const turn = () => {
      const m = /^(.*?)(_inv|_x)?$/.exec(v.control), k = index(m[1]);
      if (k < 0) throw Error(b.id + ': no control ' + v.control);
      return `Law::${LAWS[v.taper]}, ${k}${m[2] === '_inv' ? ', true' : ''}`;
    };
    switch (v.type) {
      case 'resistor': c = `R (${r}, ${n}, ${num(v.value)})`; break;
      case 'capacitor': c = `C (${r}, ${n}, ${num(v.value)})`; break;
      case 'inductor': c = `L (${r}, ${n}, ${num(v.value)}, ${num(v.windingOhm || 0)})`; break;
      case 'supply': c = `V (${r}, ${str(v.nodes[0])}, ${num(v.value)}${v.model ? ', ' + num(v.model) : ''})`; break;
      case 'pot': c = `pot (${r}, ${n}, ${num(v.value)}, ${turn()})`; break;
      case 'rheostat': c = `rheostat (${r}, ${n}, ${num(v.value)}, ${turn()})`; break;
      case 'triode': case 'pentode': c = `${v.type} (${r}, ${str(v.value)}, ${n}${v.parallel > 1 ? ', ' + num(v.parallel) : ''})`; break;
      case 'jfet': c = `jfet (${r}, ${n}, ${num(v.idss)}, ${num(v.vp)})`; break;
      case 'diode': c = `diode (${r}, ${n}, ${num(v.is)}, ${num(v.n)})`; break;
      case 'clamp': c = `clamp (${r}, ${n}, ${num(v.clampV)})`; break;
      case 'op-amp': c = `opamp (${r}, ${n}, ${num(v.rails[0])}, ${num(v.rails[1])})`; break;
      case 'ideal gain': c = `gain (${r}, ${n}, ${num(v.value)})`; break;
      case 'master': c = `master (${r}, ${n})`; break;
      case 'output transformer, push-pull': c = `transformer (${r}, ${v.nodes.slice(0, 4).map(str).join(', ')}, ${num(v.turnsHalfPrimaryToSecondary)}, ${num(v.primaryHenry)}, ${num(v.leakageHenry)}, ${num(v.windingOhmPerSide)})`; break;
      case 'output transformer, single ended': c = `transformerSingle (${r}, ${v.nodes.slice(0, 3).map(str).join(', ')}, ${num(v.turnsHalfPrimaryToSecondary)}, ${num(v.primaryHenry)}, ${num(v.leakageHenry)}, ${num(v.windingOhmPerSide)})`; break;
      default: throw Error(b.id + ': part type ' + v.type);
    }
    for (const id of Object.keys(v.when || {})) {
      const names = Array.isArray(v.when[id]) ? v.when[id] : [v.when[id]];
      c += `.on (${index(id)}, ${names.reduce((m, x) => m | (1 << choice(id, x)), 0)})`;
    }
    if (charges[v.ref]) c += `.charges (${str(charges[v.ref][0])}, ${charges[v.ref][1]})`;
    if (/^(OUT\.VB|VBS|OUT\.Rk)$/.test(v.ref)) c += '.idle()';
    return '    ' + c + ',';
  };

  const rated = (b.published || []).find(p => /rated|aimed/.test(p.what) && typeof p.value === 'number');
  const load = rows.find(v => v.ref === 'RL');
  const watts = RATED[b.id] || rated ? RATED[b.id] || rated.value : b.supply && b.supply.idleVolts && load && !hasTransformer ? Math.round((b.supply.idleVolts * 0.95) ** 2 / 2 / load.value) : 0;
  if (!watts) throw Error(b.id + ': no rated power');
  const speaker = ((ADDITIONS[b.id] || {}).taps || b.taps).speaker, stage = b.extraParams.includes('sag');
  const cName = 'k' + b.name.replace(/[^A-Za-z0-9]/g, '');
  let supply = '{}';
  if (stage) {
    const ohm = name => +(rectifierOhm(name) + windingOhm(watts)).toFixed(1);
    supply = /switchable/.test(b.supply.rect) ? `{ ${str(b.supply.node)}, ${num(ohm('silicon'))}, ${num(ohm(b.supply.rect))}, ${index('rect')} }` : `{ ${str(b.supply.node)}, ${num(ohm(b.supply.rect))} }`;
  }
  const t = trims[b.id] || {};
  const note = [b.note];
  if (ADDITIONS[b.id] && ADDITIONS[b.id].note) note.push(ADDITIONS[b.id].note);
  if (b.graphicEqualiser) note.push('The graphic equaliser is an ideal amplifier with the listed coils, fed by a buffer.');
  if (stage) note.push('Supply sag, ripple, grid current and core saturation are computed; the resistances behind them and the loudspeaker impedance are typical values.');
  const unit = k => ({ none: 'Unit::none', choice: 'Unit::choice', onOff: 'Unit::onOff', decibel: 'Unit::decibel' })[k.unit || 'none'];
  // The second power section begins at the output of an amplifier, so it can stand alone.
  const extra = [];
  if (STEREO[b.id]) {
    note.push(STEREO[b.id].note);
    const at = rows.findIndex(v => v.ref === STEREO[b.id].from), power = rows.slice(at).filter(v => v.type !== 'master').map(v => ({ ...v, nodes: v.nodes.map(n => n === tap || n === tap + '~' ? 'in' : n) }));
    extra.push(`const Part ${cName}SecondParts[] = {`, ...power.map(part), '};',
      `const BlockData ${cName}Second = { ${str(b.id)}, "", "", "", Method::${b.method}, ${cName}Knobs, ${knobs.length}, ${cName}SecondParts, ${power.length}, {}, ${str(speaker)}, ${str(speaker)}, ${num(watts)} };`, '');
  }
  const lines = [
    `// ${b.name}`,
    `const Knob ${cName}Knobs[] = {`,
    ...knobs.map(k => `    { ${str(k.id)}, ${str(k.name)}, ${unit(k)}, ${flt(k.def)}${k.choices ? ', ' + str(k.choices.join('|')) : ''} },`),
    '};', `const Part ${cName}Parts[] = {`, ...rows.map(part), '};', ...extra, '',
  ];
  const entry = `    ${STEREO[b.id] ? 'stereo (' : ''}make (${str(b.id)}, ${str(b.name)}, ${str(b.reference)},\n          ${str(note.join(' '))},\n          Method::${b.method}, ${cName}Knobs, ${cName}Parts, ${supply}, ${str(speaker)}, ${str(tap)}, ${num(watts)}, ${BASS(b)}, ${t.oversampling || 4}, ${num(t.power || 0)}, ${num(t.preamp || 0)})${STEREO[b.id] ? `, ${cName}Second)` : ''},`;
  return { lines, entry, knobs, index, choice, hasTransformer, watts };
}

// --- expected numbers ----------------------------------------------------------------------------
function expected(b, made) {
  const { knobs, index, choice } = made, id = b.id, out = [], rows = partsOf(b), solved = {};
  const recompute = !!CORRECTIONS[id] || !!ADDITIONS[id] || LARGE_FILTERS.has(id) || b.values.some(v => v.perTubeOnOriginal > 1);
  const gains = (o, node, hz) => { const key = JSON.stringify(o), r = solved[key] = solved[key] || reference(b, spec.tubes, o, rows); return hz.map(f => +r.gainDb(node, f).toFixed(2)); };
  const find = what => b.checks.find(c => c.what.startsWith(what));
  // A setting in the units of the parameter. The specification gives knobs as 0..1 here.
  const usual = Object.fromEntries(Object.keys(DEFAULTS[id] || {}).map(k => [k, b.params.find(p => p.id === k).def]));
  const set = o => Object.entries({ ...usual, ...o }).map(([k, x]) => `{ ${index(k)}, ${flt(typeof x === 'string' ? choice(k, x) : x)} }`).join(', ');
  const scaled = o => Object.fromEntries(Object.entries(o).map(([k, x]) => [k, typeof x === 'string' ? x : x * 10]));
  const tone = v => Object.fromEntries(['treble', 'middle', 'bass', 'tone', 'presence'].filter(k => b.params.some(p => p.id === k && !p.choices)).map(k => [k, v]));
  const dc = find('operating voltages'), st = find('stage operating'), os = find('output stage'), rp = find('supply ripple'), ac = find('small-signal'), sw = find('switch'), fb = find('global'), lv = find('signal levels');
  // The operating voltages were computed at the settings where the point exists.
  for (const p of dc ? dc.points : []) {
    const when = {};
    for (const v of b.values) if (v.nodes.includes(p.node) && v.when && !b.values.some(q => q.nodes.includes(p.node) && !q.when)) for (const k in v.when) if (when[k] === undefined) { const w = v.when[k], a = Array.isArray(w) ? w : [w], d = b.params.find(q => q.id === k); if (!a.includes(d.choices[d.def])) when[k] = a[0]; }
    out.push(['volts', `{ ${str(id)}, ${str(p.node)}, ${num(p.printed)}, ${num(p.computed)}, { ${set(when)} } },`]);
  }
  for (const s of st ? st.stages : []) out.push(['stages', `{ ${str(id)}, ${str(s.ref)}, ${num(s.plateV)}, ${num(s.cathodeV)}, ${num(s.gridToCathodeV)}, ${num(s.plateMilliamp)} },`]);
  // Bleeders of the supply chain are not part of the amplifier that loads it.
  const bleeder = b.values.filter(v => /^PS\./.test(v.ref) && v.type === 'resistor' && v.nodes.includes('0'));
  const wasted = bleeder.length ? bleeder.reduce((s, v) => s + 1000 * reference(b, spec.tubes, {}, rows).volts(v.nodes.find(n => n !== '0')) / v.value, 0) : 0;
  // The specification computed the idle currents with the resistor of one tube at each side.
  let idle = os ? os.idlePlateMilliampPerTube : 0, screen = os ? os.idleScreenMilliampPerTube : 0, more = 0;
  if (os && b.values.some(v => v.perTubeOnOriginal > 1)) {
    const currents = list => {
      const r = reference(b, spec.tubes, {}, list), ot = list.find(v => v.ref === 'OT'), rs = list.find(v => v.ref === 'OUT.Rsc1'), n = list.find(v => v.ref === 'OUT.V1').parallel;
      const through = (from, to, ohm) => 1000 * (r.volts(from) - r.volts(to)) / ohm / n;
      return [through(ot.nodes[1], ot.nodes[0], ot.windingOhmPerSide), through(...rs.nodes, rs.value), 2 * n];
    };
    const [p0, s0, tubes] = currents(b.values), [p1, s1] = currents(rows);
    idle = +(idle + p1 - p0).toFixed(2); screen = +(screen + s1 - s0).toFixed(2); more = tubes * (p1 - p0 + s1 - s0);
  }
  if (os) out.push(['outputs', `{ ${str(id)}, ${num(idle)}, ${num(os.gridToCathodeV)}, ${num(screen)}, ${num(os.powerAtGridCurrentWatt)}, ${num(made.watts)}, ${num(os.speakerOhm)}, ${num(rp ? +(rp.expect.idleMilliamp - wasted + more).toFixed(2) : 0)}, ${num(rp ? rp.expect.peakToPeakVoltAt60HzMains : 0)} },`]);
  for (const p of ac ? ac.points : []) {
    const o = { ...scaled(p.also || {}), ...(p.settings === 'default' ? {} : tone(+/(\d+)$/.exec(p.settings)[1])) };
    // The specification turned a switch named `tone` as if it were a knob: solved again here.
    const again = recompute || (p.settings !== 'default' && b.params.some(q => q.choices && ['treble', 'middle', 'bass', 'tone', 'presence'].includes(q.id)));
    const db = again ? gains(o, p.node, p.hz) : p.db;
    out.push(['responses', `{ ${str(id)}, ${str(p.node)}, { ${set(o)} }, { ${p.hz.map(num).join(', ')} }, { ${db.map(num).join(', ')} } },`]);
  }
  for (const p of sw ? sw.points : []) {
    const o = { ...(p.with || {}), [p.switch]: p.choice }, db = recompute ? gains(o, sw.node, sw.hz) : p.db;
    out.push(['responses', `{ ${str(id)}, ${str(sw.node)}, { ${set(o)} }, { ${sw.hz.map(num).join(', ')} }, { ${db.map(num).join(', ')} } },`]);
  }
  // The graphic equaliser is not in the specification's netlist: flat, and each slider at both ends.
  if (b.graphicEqualiser) {
    const ids = b.graphicEqualiser.sliderIds, hz = b.graphicEqualiser.bands.map(x => Math.round(x.centreHz)).slice(0, 5);
    for (const o of [{ eqOn: 1 }, ...ids.flatMap(i => [{ eqOn: 1, [i]: 10 }, { eqOn: 1, [i]: 0 }])])
      out.push(['responses', `{ ${str(id)}, "eq.x", { ${set(o)} }, { ${hz.map(num).join(', ')} }, { ${gains(o, 'eq.x', hz).map(num).join(', ')} } },`]);
  }
  if (fb) {
    const refs = b.values.filter(q => /^(RFB|RNF)/.test(q.ref) && q.type === 'resistor' && /feedback/.test(q.role || '')).map(q => q.ref);
    let db = fb.db;
    if (recompute) { const on = gains({}, 'spk', fb.hz), off = reference(b, spec.tubes, {}, rows.map(r => refs.includes(r.ref) ? { ...r, value: 1e9 } : r)); db = fb.hz.map((f, i) => +(off.gainDb('spk', f) - on[i]).toFixed(1)); }
    out.push(['feedbacks', `{ ${str(id)}, ${str([...new Set(refs)].join(','))}, { ${db.map(num).join(', ')} } },`]);
  }
  if (lv) for (const p of lv.points) {
    const o = { ...LEVEL_SETTINGS[id] };
    if (!LEVEL_SETTINGS[id]) throw Error(id + ': settings of the printed levels');
    if (/^(red|blue),/.test(p.label)) o.channel = p.label.startsWith('red') ? 'Red' : 'Blue';
    out.push(['levels', `{ ${str(id)}, ${str(p.node)}, { ${set(o)} }, ${num(p.hz)}, ${num(p.inputVolt)}, ${num(p.printedVolt)}, ${num(p.computedVolt)} },`]);
  }
  return out;
}

if (require.main !== module) { module.exports = { partsOf, spec, DEFAULTS }; return; } // the parts lists as they are built

// --- files --------------------------------------------------------------------------------------------
{
  const t = spec.tubes;
  const rows = Object.keys(t).map(k => { const q = t[k]; return `    { ${str(k)}, ${q.type === 'pentode'}, ${[q.mu, q.ex, q.kg1, q.kp, q.kvb, q.kg2 || 0, q.cgk, q.cgp, q.cpk, q.pd || 0].map(num).join(', ')} }, // ${q.basis}`; });
  write(path.join(source, 'TubeTable.cpp'), `// ${head}\n#include "Tubes.h"\n\n#include <cstring>\n\nnamespace mr::amp\n{\nnamespace\n{\n// type, pentode, mu, ex, kg1, kp, kvb, kg2, cgk, cgp, cpk, plate watts\nconst TubeConstants kTubes[] = {\n${rows.join('\n')}\n};\n} // namespace\n\nconst TubeConstants* findTube (const char* type) noexcept\n{\n    for (const auto& t : kTubes) if (std::strcmp (t.type, type) == 0) return &t;\n    return nullptr;\n}\n} // namespace mr::amp\n`);
}
const NAMES = ['tableOne', 'tableTwo', 'tableThree'];
THIRDS.forEach(([from, to], third) => {
  const lines = [], entries = [], data = {};
  for (let i = from; i <= to; ++i) {
    const b = spec.blocks[i - 1];
    if (!b.netlist) throw Error(b.id + ': no netlist');
    const made = block(b);
    lines.push(...made.lines); entries.push(made.entry);
    for (const [k, line] of expected(b, made)) (data[k] = data[k] || []).push('    ' + line);
  }
  write(path.join(source, `Tables${third + 1}.cpp`), `// ${head}\n// Blocks ${from} to ${to} of the specification, in its order.\n#include "Model.h"\n\nnamespace mr::amp\n{\nnamespace\n{\n${lines.join('\n')}\ntemplate <int NumKnobs, int NumParts>\nconstexpr BlockData make (const char* id, const char* name, const char* reference, const char* note, Method method,\n                          const Knob (&knobs)[NumKnobs], const Part (&parts)[NumParts], Supply supply,\n                          const char* speaker, const char* preampOut, double watts, bool bass, int oversampling, double trimDb, double preampTrimDb)\n{\n    return { id, name, reference, note, method, knobs, NumKnobs, parts, NumParts, supply, speaker, preampOut, watts, bass, oversampling, trimDb, preampTrimDb };\n}\n\nconst BlockData kBlocks[] = {\n${entries.join('\n')}\n};\n} // namespace\n\nTable ${NAMES[third]}() { return { kBlocks, (int) (sizeof kBlocks / sizeof kBlocks[0]) }; }\n} // namespace mr::amp\n`);
  const types = { volts: 'Volt', stages: 'Stage', outputs: 'Output', responses: 'Response', feedbacks: 'Feedback', levels: 'Level' };
  write(path.join(tests, `AmpTestData${third + 1}.h`), `#pragma once\n// ${head}\n#include "AmpTestTools.h"\n\nnamespace amptest::part${third + 1}\n{\n${Object.keys(types).map(k => `inline const ${types[k]} ${k}[] = {\n${(data[k] || ['    {},']).join('\n')}\n};`).join('\n')}\n} // namespace amptest::part${third + 1}\n`);
});
