// Splits the researched model lists into families and gives every source entry a
// stable key, so that coverage can be checked by script: node partition-inventory.js <project>
const fs = require('fs'), path = require('path');
const root = process.argv[2], dir = path.join(root, 'research'), out = path.join(dir, 'families');
const files = ['anagram', 'boss-gx', 'boss-gt', 'hx-effects', 'hx-amps-cabs'];

const rules = [ // first match on "category | name" wins
  ['cab',       /cabinet|^cab-|speaker sim|sp type|microphone|mic type/i],
  ['amp-bass',  /bass-amp|amp-bass|preamp-bass|aird bass|^bass preamp|^preamp \|/i],
  ['amp',       /amp-guitar|preamp-guitar|preamp-mic|guitar-amp|aird preamp|cosm preamp/i],
  ['fuzz',      /fuzz/i],
  ['drive',     /distortion|overdrive|booster|metal/i],
  ['dynamics',  /comp|dynamics|limiter|noise supp|mastering|slow gear|feedbacker/i],
  ['delay',     /delay|echo \||twist|warp|tera/i],
  ['reverb',    /reverb/i],
  ['pitch',     /pitch|synth|octav|harmonist|overtone|sitar|defretter|s-bend|bend|tune down/i],
  ['filter',    /filter|wah|^eq|equalizer|humanizer|tone modify|acoustic|ac guitar|ac resonance|guitar sim|fx: bass|fx: sim|bass sim|enhancer|ac bass/i],
  ['modulation',/mod|chorus|flang|phas|vibe|vibrato|rotary|trem|pan|slicer|ring/i],
  ['utility',   /./],
];

const all = {}, seen = new Set(); let total = 0;
for (const f of files) {
  const j = JSON.parse(fs.readFileSync(path.join(dir, f + '.json'), 'utf8'));
  for (const e of j.entries) {
    const key = f + '#' + e.id;
    if (seen.has(key)) throw new Error('duplicate key ' + key);
    seen.add(key); total++;
    const family = rules.find(([, r]) => r.test(e.category + ' | ' + e.name))[0];
    (all[family] ??= []).push({ key, ...e });
  }
}
fs.mkdirSync(out, { recursive: true });
// Work may be going on against the present files: entries may be added or improved, never moved or lost.
const next = {}; for (const [k, v] of Object.entries(all)) for (const e of v) next[e.key] = k;
const moved = [];
for (const f of fs.readdirSync(out)) for (const e of JSON.parse(fs.readFileSync(path.join(out, f), "utf8")))
  if (next[e.key] !== f.replace(".json", "")) moved.push(e.key + ": " + f + " -> " + next[e.key]);
if (moved.length) { console.log("NOT WRITTEN, entries would move or vanish:\n" + moved.join("\n")); process.exit(1); }
for (const [k, v] of Object.entries(all)) { // write beside, then rename, so that a reader never sees half a file
  const p = path.join(out, k + ".json"); fs.writeFileSync(p + ".tmp", JSON.stringify(v, null, 1)); fs.renameSync(p + ".tmp", p);
}
console.log('total', total, Object.entries(all).map(([k, v]) => k + ':' + v.length).join('  '));
if (process.argv[3]) for (const k of process.argv[3].split(',')) console.log('\n' + k + ': ' + all[k].map(e => e.name + ' [' + e.category + ']').join('; '));
