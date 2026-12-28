// Is every researched model really in the program?
//   node check-coverage.js <project> [registered-ids.txt]
// The second file lists the block ids the built program registers, one per line.
// Exit code 1 as long as anything is missing.
const fs = require('fs'), path = require('path');
const root = process.argv[2];
const read = p => JSON.parse(fs.readFileSync(p, 'utf8'));
const families = path.join(root, 'research', 'families'), catalog = path.join(root, 'Docs', 'catalog');

const source = new Map(), mapped = new Map(), problems = [];
for (const f of fs.readdirSync(families).filter(f => f.endsWith('.json')))
  for (const e of read(path.join(families, f))) source.set(e.key, { family: f.replace('.json', ''), name: e.name, category: e.category });

if (fs.existsSync(catalog))
  for (const f of fs.readdirSync(catalog).filter(f => f.endsWith('.json')))
    for (const m of read(path.join(catalog, f))) {
      if (!source.has(m.key)) problems.push(`unknown key in ${f}: ${m.key}`);
      if (mapped.has(m.key)) problems.push(`mapped twice: ${m.key}`);
      mapped.set(m.key, m);
    }

const missing = {};
for (const [key, e] of source) if (!mapped.has(key)) (missing[e.family] ??= []).push(`${key}  ${e.name} [${e.category}]`);
for (const [family, list] of Object.entries(missing)) problems.push(`${family}: ${list.length} models without a block\n    ` + list.join('\n    '));

const blocks = new Set(), engine = new Set();
for (const m of mapped.values()) (String(m.block).startsWith('engine:') ? engine : blocks).add(m.block);
if (process.argv[3]) {
  const registered = new Set(fs.readFileSync(process.argv[3], 'utf8').split(/\r?\n/).map(s => s.trim()).filter(Boolean));
  for (const b of blocks) if (!registered.has(b)) problems.push(`mapped to a block that the program does not have: ${b}`);
  for (const b of registered) if (!blocks.has(b)) console.log(`note: registered without a source model: ${b}`);
}

console.log(`${source.size} source models, ${mapped.size} mapped to ${blocks.size} blocks and ${engine.size} engine functions`);
if (problems.length) { console.log(problems.join('\n')); process.exit(1); }
console.log('complete');
