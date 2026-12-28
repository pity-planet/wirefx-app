// node tools/effect-lists.js <names.tsv>: writes the lists of effects for people from what the app itself calls them.
// names.tsv has one line per effect: category, kind, maker, model, names on other units, method, our name, id, reference.
const fs=require('fs'),rows=fs.readFileSync(process.argv[2],'utf8').trim().split('\n').map(l=>l.split('\t'));
// Where the names on other units stood, the lists say when the original came out (Source/plugin/EffectFacts.inc).
const years={};for(const l of fs.readFileSync('Source/plugin/EffectFacts.inc','utf8').split(/\r?\n/)){const m=l.match(/^\{ "([^"]+)", "([^"]*)"/);if(m)years[m[1]]=m[2]}
for(const r of rows)r[4]=years[r[7]]||'';
const cats=[...new Set(rows.map(r=>r[0]))];const cell=s=>'"'+s.replace(/"/g,'""')+'"',md=s=>s.replace(/\|/g,'/');
fs.writeFileSync('이름표.csv','\ufeffCategory,Kind,Maker,Original model,Year,Method,Our name,ID\n'+rows.map(r=>r.slice(0,8).map(cell).join(',')).join('\n')+'\n');
const list=(title,intro,head,foot)=>`# ${title}\n\n${intro}\n\n`+cats.map(c=>{const mine=rows.filter(r=>r[0]===c);return `## ${c} (${mine.length})\n\n`+[...new Set(mine.map(r=>r[1]))].map(k=>`### ${k}\n\n${head}\n|---|---|---|---|\n`+mine.filter(r=>r[1]===k).map(r=>`| ${md((r[2]+' '+r[3]).trim())} | ${md(r[4])} | ${r[5]} | ${md(r[6])} |`).join('\n')+'\n').join('\n')}).join('\n')+`\n${foot}\n`;
const n=rows.length;
fs.writeFileSync('Docs/이펙터_목록.md',list('이펙터 목록',`모두 ${n}개입니다. 앱의 왼쪽 목록과 같은 순서입니다.\n\n- **Circuit model:** 공개된 회로의 부품값으로 계산합니다.\n- **Behavioral model:** 공개된 조작과 특성을 참고해 따로 설계했습니다. 원본과 똑같다는 뜻이 아닙니다.\n- **yhk.:** 특정 기기를 따르지 않고 직접 설계한 것입니다.`,'| 참고한 원본 | 출시년도 | 방식 | 앱 안의 이름 |','제품명과 회사명은 각 소유자의 상표입니다. 무엇을 참고했는지 알리려고만 적었으며, 해당 회사들과 제휴하거나 승인을 받은 관계가 아닙니다.'));
fs.writeFileSync('Docs/Effect_List.md',list('Effect list',`${n} effects, in the order of the list in the app.\n\n- **Circuit model:** computed from the published component values.\n- **Behavioral model:** our own design after the published controls and behavior. It does not mean identical to the original.\n- **yhk.:** follows no device; designed here.`,'| Modelled after | Year | Method | Our name |','Product and company names belong to their owners. They only say what was used as a reference; there is no affiliation and no endorsement.'));
console.log(n+' effects');
