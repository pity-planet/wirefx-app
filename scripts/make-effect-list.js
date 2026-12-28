// Writes Docs/이펙터_목록.md from the block catalogue.
//   node scripts/make-effect-list.js path/to/catalog.json
// Names follow nameOf() in Source/plugin/PluginEditor.cpp, families follow Source/plugin/Theme.h.
const fs = require('fs'), path = require('path');
const root = path.join(__dirname, '..');
const read = f => fs.readFileSync(path.join(root, f), 'utf8');
if (!process.argv[2]) { console.error('usage: node scripts/make-effect-list.js catalog.json'); process.exit(1); }
const raw = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));
const blocks = Array.isArray(raw) ? raw : raw.blocks;

const sources = new Map([...read('Source/plugin/SourceNames.cpp').matchAll(/\{\s*"([^"]+)",\s*"((?:[^"\\]|\\.)*)"\s*\}/g)].map(m => [m[1], m[2].replace(/\\(.)/g, '$1')]));

// Families in the order and with the names of the program.
const table = read('Source/plugin/Theme.h').split('families()')[1].split('return list')[0];
const families = [...table.matchAll(/\{\s*"([^"]+)",\s*"([^"]+)",\s*Colour/g)].map(m => ({ id: m[1], name: m[2] }));
const about = {
  drive: '소리를 거칠게 하거나 음량을 밀어 올립니다.',
  fuzz: '소리를 크게 찌그러뜨려 두껍고 거친 질감을 냅니다.',
  amp: '악기 소리에 앰프의 게인, 음색, 반응을 더합니다.',
  cab: '스피커와 마이크를 거친 소리로 바꿉니다. 보통 앰프 뒤에 놓습니다.',
  file: '가지고 있는 NAM 캡처나 IR 파일을 불러옵니다.',
  dynamics: '크고 작은 소리의 차이를 다듬고, 연주하지 않을 때의 잡음을 줄입니다.',
  filter: '특정 높이의 소리를 키우거나 줄이고, 와우처럼 움직이게도 합니다.',
  modulation: '소리를 주기적으로 흔들어 넓이와 움직임을 만듭니다.',
  delay: '소리를 조금 뒤에 되풀이합니다.',
  reverb: '방이나 홀, 스프링 같은 울림을 더합니다.',
  pitch: '음높이를 바꾸거나, 연주를 따라가는 신스 소리를 만듭니다.',
  vocal: '마이크로 들어온 목소리를 다듬거나 바꿉니다.',
  utility: '음량, 좌우 위치, 신호 정리처럼 연결에 필요한 일을 합니다.',
};
const methods = ['회로 모델', '동작 모델', '유틸리티'];

// Same steps as nameOf(). Only the part before a stop is used, and only if a maker and a model are left.
const makers = [...read('Source/plugin/PluginEditor.cpp').match(/for \(const char\* two : \{([^}]*)\}/)[1].matchAll(/"([^"]+)"/g)].map(m => m[1]);
const stops = [...read('Source/plugin/PluginEditor.cpp').match(/for \(const char\* stop : \{([^}]*)\}/)[1].matchAll(/"([^"]+)"/g)].map(m => m[1]);
const cut = t => { const i = t.indexOf(' '); return i < 0 ? ['', t] : [t.slice(0, i), t.slice(i + 1)]; };
function nameOf(b) {
  if (b.reference) {
    let t = b.reference.replaceAll('Boss ', 'BOSS ');
    for (const s of stops) { const i = t.indexOf(s), short = (i < 0 ? t : t.slice(0, i)).trim(); if (short.includes(' ')) t = short; }
    for (const m of makers) if (t.toLowerCase().startsWith(m.toLowerCase())) return [t.slice(0, m.length - 1), t.slice(m.length)];
    if (t !== 'BOSS GX' && t !== 'BOSS GT') return cut(t);
  }
  const first = (sources.get(b.id) || '').split('|')[0];
  return first ? cut(first) : ['.wirefx', b.name];
}

const familyOf = b => { const f = b.id.split('.')[0]; return families.some(e => e.id === f) ? f : families.at(-1).id; };
const cell = s => (String(s).replace(/\s+/g, ' ').trim().replaceAll('\\', '\\\\').replaceAll('|', '\\|')) || '-';
const on = (b, unit) => (sources.get(b.id) || '').split('|').filter(n => n.startsWith(unit + ' ')).map(n => n.slice(unit.length + 1)).join(', ');
const compare = (a, b) => a.toLowerCase() < b.toLowerCase() ? -1 : a.toLowerCase() > b.toLowerCase() ? 1 : 0;

const groups = families.map(f => ({ ...f, blocks: blocks.filter(b => familyOf(b) === f.id).map(b => ({ b, n: nameOf(b) }))
  .sort((x, y) => compare(x.n[0], y.n[0]) || x.n[1].localeCompare(y.n[1], 'en', { numeric: true }) || compare(x.b.id, y.b.id)) })).filter(g => g.blocks.length);

const out = [];
out.push('# 이펙터 목록', '', `.wirefx에 들어 있는 블록 ${blocks.length}개입니다. 이 파일은 \`scripts/make-effect-list.js\`가 만듭니다. 직접 고치지 마세요.`, '');
out.push('## 차례', '', '| 종류 | 개수 |', '|---|---:|', ...groups.map((g, i) => `| [${cell(g.name)}](#f${i + 1}) | ${g.blocks.length} |`), `| 합계 | ${blocks.length} |`, '');
out.push('## 표 읽는 법', '');
out.push('**회로 모델**은 공개된 회로 자료의 부품값으로 회로의 움직임을 계산하며, 일부는 단순하게 줄였습니다. **동작 모델**은 내부 회로 대신 알려진 조작 방법과 소리의 특성에 맞춰 만들었습니다.', '');
out.push('**유틸리티**는 특정 기기를 본뜨지 않은 도구입니다. "원본"은 어떤 기기를 참고했는지 알리는 이름이며, 소리가 같다는 뜻이 아닙니다. 참고한 기기가 없으면 다른 멀티이펙터에서 쓰는 이름이나 .wirefx의 이름이 나옵니다. 프로그램의 찾기 창에는 원본 이름과 HX, BOSS, Anagram 이름, 우리 이름을 모두 넣을 수 있습니다.', '');
out.push('제품명과 회사명은 각 소유자의 상표입니다. 비교할 기기를 알리려고만 적었으며, .wirefx는 이 회사들과 제휴하거나 승인을 받은 관계가 아닙니다.', '');
let rows = 0;
groups.forEach((g, i) => {
  out.push(`<a id="f${i + 1}"></a>`, '', `## ${g.name} (${g.blocks.length}개)`, '', about[g.id] || '이 종류의 블록입니다.', '');
  out.push('| 원본 | HX | BOSS | Anagram | 우리 이름 | 방식 | 주요 조절 |', '|---|---|---|---|---|---|---|');
  for (const { b, n } of g.blocks) {
    out.push('| ' + [n.join(' ').trim(), on(b, 'HX'), on(b, 'BOSS'), on(b, 'Anagram'), b.name, methods[b.method] || '-', b.params.slice(0, 6).map(p => p.name).join(', ')].map(cell).join(' | ') + ' |');
    rows++;
  }
  out.push('');
});
const written = out.filter(l => l.startsWith('| ')).length - 2 * 1 - groups.length - groups.length; // minus contents head, total, contents rows, table heads
if (rows !== blocks.length || written !== blocks.length || new Set(blocks.map(b => b.id)).size !== blocks.length) { console.error(`rows ${rows}/${written}, blocks ${blocks.length}: they must be equal and ids unique`); process.exit(1); }
fs.writeFileSync(path.join(root, 'Docs/이펙터_목록.md'), out.join('\n').trimEnd() + '\n');
console.log(`${rows} blocks`); for (const g of groups) console.log(`${g.id}\t${g.name}\t${g.blocks.length}`);
for (const b of blocks) if (!families.some(f => f.id === b.id.split('.')[0])) console.log('no family of its own:', b.id);
