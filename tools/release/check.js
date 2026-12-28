// Looks through a tree that is about to be published and fails when it holds something private.
//   node tools/release/check.js                 the working folder, as export.js --worktree would write it
//   node tools/release/check.js <folder>        every file in that folder
//   node tools/release/check.js --everything    the working folder without the rules of export.attributes: what they hide
//   node tools/release/check.js --self-test     proves that each rule still finds its case
// Options: --name <word>   a name that must not appear (may be repeated); also RELEASE_NAMES=a,b
//          --json <file>   writes the findings there
//          --all           prints every finding instead of the first ones of each rule
// Ends with 0 when the tree is clean, 1 with findings, 2 when it could not look.
// Give names on the command line, never in a file of the tree. Keys are never printed in full.
'use strict';
const fs = require ('fs');
const os = require ('os');
const path = require ('path');

const maxBytes = 5 * 1024 * 1024;
const recordings = /\.(wav|wave|aiff?|flac|mp3|ogg|opus|m4a|aac|caf|w64|rf64|bwf|wma)$/i;
const captures = /\.(nam|namb|aidax|syx|ir|kipr|tsr|hlx|hsp|tsl|mrig|sf2|sfz|rom)$/i;
const products = /\.(exe|dll|lib|obj|o|a|pdb|ilk|vst3|component|dylib|so|zip|7z|rar|msi|dmg|pkg|p12|pfx|keystore)$/i;

// Accounts that belong to nobody: placeholders and the ones on GitHub's build machines.
const nobody = /^(runner|runneradmin|user|username|you|your[-_ ]?name|name|me|public|default|shared|\$.*|%.*|<.*|\{.*|\.\.\.)$/i;
const harmlessMail = /@(localhost|example\.(com|org|net)|users\.noreply\.github\.com|noreply\.github\.com)$|^(git@git(hub|lab)\.com|noreply@.*)$/i;

const keys = [
    ['private key',      new RegExp ('-----BEGIN ' + '[A-Z ]*PRIVATE KEY', 'g')],
    ['GitHub token',     /\b(gh[pousr]_[A-Za-z0-9]{30,}|github_pat_[A-Za-z0-9_]{40,})/g],
    ['AWS key',          /\b(AKIA|ASIA)[A-Z0-9]{16}\b/g],
    ['Google key',       /\bAIza[A-Za-z0-9_-]{35}\b/g],
    ['service key',      /\bsk-[A-Za-z0-9_-]{24,}/g],
    ['Slack token',      /\bxox[abprs]-[A-Za-z0-9-]{12,}/g],
    ['signed web token', /\beyJ[A-Za-z0-9_-]{12,}\.eyJ[A-Za-z0-9_-]{12,}\.[A-Za-z0-9_-]{12,}/g],
    ['password in text', /\b(password|passwd|secret|api[_-]?key|access[_-]?token)\b["']?\s*[:=]\s*["'][^"'\s$<{]{12,}["']/gi]
];

function look (tree, names)                                    // tree: [{ name, size, read() }]
{
    const found = [];
    const add = (rule, file, line, what) => found.push ({ rule, file, line, what: String (what).slice (0, 160) });
    const wanted = names.map (n => [n, new RegExp ('(?<![\\p{L}\\p{N}_])' + n.replace (/[.*+?^${}()|[\]\\]/g, '\\$&') + '(?![\\p{L}\\p{N}_])', 'giu')]);

    for (const f of tree)
    {
        if (/^(Kit)(\/|$)/i.test (f.name))    { add ('kit-folder', f.name, 0, 'the Kit folder'); continue; }
        if (f.link)                           { add ('link', f.name, 0, 'a link to another place'); continue; }
        if (f.size > maxBytes)                  add ('too-large', f.name, 0, (f.size / 1048576).toFixed (1) + ' MB');
        if (recordings.test (f.name))         { add ('recording', f.name, 0, path.extname (f.name)); continue; }
        if (captures.test (f.name))           { add ('capture', f.name, 0, path.extname (f.name)); continue; }
        if (products.test (f.name))           { add ('build-product', f.name, 0, path.extname (f.name)); continue; }
        for (const [n, r] of wanted) if (new RegExp (r.source, 'iu').test (f.name)) add ('user-name', f.name, 0, `"${n}" in the file name`);

        const raw = f.read();
        const magic = raw.subarray (0, 12).toString ('latin1');
        if (/^(RIFF|RF64)....WAVE|^FORM....AIF|^fLaC|^ID3|^OggS/s.test (magic)) { add ('recording', f.name, 0, 'sound data under another name'); continue; }

        const wide = raw[0] === 0xff && raw[1] === 0xfe;
        const binary = ! wide && raw.subarray (0, 8000).includes (0) || /^(%PDF|.PNG)/.test (magic);
        const text = wide ? raw.toString ('utf16le') : raw.toString (binary ? 'latin1' : 'utf8');
        if (/\.json$/i.test (f.name) && /"architecture"\s*:/.test (text) && /"weights"\s*:\s*\[/.test (text)) { add ('capture', f.name, 0, 'an amplifier capture as JSON'); continue; }

        let starts = null;
        const line = at =>
        {
            if (binary) return 0;
            if (! starts) { starts = [0]; for (let i = text.indexOf ('\n'); i >= 0; i = text.indexOf ('\n', i + 1)) starts.push (i + 1); }
            let lo = 0, hi = starts.length; while (hi - lo > 1) { const mid = (lo + hi) >> 1; if (starts[mid] <= at) lo = mid; else hi = mid; }
            return lo + 1;
        };
        const each = (rule, r, what) => { for (const m of text.matchAll (r)) { const w = what (m); if (w) add (rule, f.name, line (m.index), w); } };

        each ('personal-path', /(?<![A-Za-z])[A-Za-z]:(?:\\\\|[\\/])+Users(?:\\\\|[\\/])+([^\\/\s"'<>|:*?]+)/gi, m => nobody.test (m[1]) ? '' : m[0]);
        each ('personal-path', /(?<![\w.:$}])\/(?:c\/)?(?:Users|home)\/([^\/\s"'<>|:*?`)]+)\//g, m => nobody.test (m[1]) ? '' : m[0]);
        if (! binary)
        {
            each ('personal-path', new RegExp ('scratch' + '-workspaces|Temp[\\\\/]+claude', 'g'), m => m[0]);
            each ('e-mail', /[A-Za-z0-9][A-Za-z0-9._%+-]*@(?:localhost|[A-Za-z0-9-]+(?:\.[A-Za-z0-9-]+)*\.[A-Za-z]{2,})\b/g, m => harmlessMail.test (m[0]) ? '' : m[0]);
            for (const [n, r] of wanted) each ('user-name', r, () => `"${n}"`);
        }
        else if (magic.startsWith ('%PDF')) each ('user-name', /\/Author\s*\(([^)]{1,80})\)/g, m => /^(\s*|\.wirefx)$/.test (m[1]) ? '' : 'PDF author: ' + m[1]);
        for (const [kind, r] of keys) each ('key', r, m => `${kind}: ${m[0].slice (0, 8)}... (${m[0].length} characters)`);
    }
    return found;
}

function folderTree (folder)
{
    const tree = [];
    (function walk (at)
    {
        for (const e of fs.readdirSync (path.join (folder, at), { withFileTypes: true }))
        {
            const name = at ? at + '/' + e.name : e.name, full = path.join (folder, name);
            if (e.isSymbolicLink()) tree.push ({ name, link: true, size: 0 });
            else if (e.isDirectory()) { if (name !== '.git') walk (name); }
            else tree.push ({ name, size: fs.statSync (full).size, read: () => fs.readFileSync (full) });
        }
    }) ('');
    return tree;
}

function print (found, count, all)
{
    const rules = new Map();
    for (const f of found) { if (! rules.has (f.rule)) rules.set (f.rule, []); rules.get (f.rule).push (f); }
    for (const [rule, list] of [...rules].sort())
    {
        console.log (`\n${rule}: ${list.length} in ${new Set (list.map (f => f.file)).size} files`);
        for (const f of all ? list : list.slice (0, 12)) console.log (`  ${f.file}${f.line ? ':' + f.line : ''}  ${f.what}`);
        if (! all && list.length > 12) console.log (`  ... ${list.length - 12} more, see --all`);
    }
    console.log (found.length ? `\nNOT READY: ${found.length} findings in ${count} files.` : `CLEAN: ${count} files, nothing private found.`);
}

function selfTest()
{
    const mail = 'jane.doe' + '@' + 'mail.org', slash = '/';
    const cases = {
        'personal-path': { 'a.txt': 'C:' + slash + 'Users' + slash + 'jane' + slash + 'x', 'b.txt': 'D:\\\\' + 'Users\\\\' + 'jane\\\\x', 'c.txt': 'at ' + slash + 'home' + slash + 'jane' + slash + 'x', 'd.txt': Buffer.from ('\ufeffC:\\' + 'Users\\' + 'jane\\x', 'utf16le') },
        'e-mail':        { 'a.txt': mail },
        'user-name':     { 'a.txt': 'by Zanzibar, 2026', 'Zanzibar.txt': '' },
        'key':           { 'a.txt': 'ghp' + '_' + 'a1'.repeat (18), 'b.txt': '-----BEGIN ' + 'RSA PRIVATE KEY-----', 'c.txt': 'api_key' + ' = "' + 'q9'.repeat (10) + '"' },
        'kit-folder':    { 'Kit/a.txt': '' },
        'recording':     { 'a.wav': '', 'b.dat': 'RIFF0000WAVEfmt ' },
        'capture':       { 'a.nam': '', 'b.json': '{"architecture": "WaveNet", "weights": [0.1]}' },
        'build-product': { 'a.exe': '' },
        'too-large':     { 'a.txt': Buffer.alloc (maxBytes + 1, 32) }
    };
    const clean = { 'a.txt': 'C:' + slash + 'Users' + slash + '<you>' + slash + 'x, ' + slash + 'home' + slash + 'runner' + slash + 'x, a' + '@' + 'example.com, $HOME/x, Zanzibars', 'b.txt': Buffer.alloc (maxBytes, 32) };
    const tree = files => Object.entries (files).map (([name, body]) => { const b = Buffer.from (body); return { name, size: b.length, read: () => b }; });
    let bad = 0;
    for (const [rule, files] of Object.entries (cases))
        for (const [name, body] of Object.entries (files))
        {
            const got = look (tree ({ [name]: body }), ['Zanzibar']).map (f => f.rule);
            const ok = got.length > 0 && got.every (r => r === rule); if (! ok) bad++;
            console.log (`${ok ? 'ok    ' : 'FAILED'} ${rule}  ${name}  ${got.join (' ')}`);
        }
    const got = look (tree (clean), ['Zanzibar']); if (got.length) bad++;
    console.log (`${got.length ? 'FAILED' : 'ok    '} harmless text is left alone  ${got.map (f => f.rule + ' ' + f.what).join (', ')}`);
    return bad ? 1 : 0;
}

function main (argv)
{
    const names = (process.env.RELEASE_NAMES || '').split (',').map (s => s.trim()).filter (Boolean);
    let folder = null, json = null, all = false, everything = false;
    for (let i = 0; i < argv.length; ++i)
    {
        if (argv[i] === '--self-test') return selfTest();
        if (argv[i] === '--name') names.push (argv[++i]);
        else if (argv[i] === '--json') json = argv[++i];
        else if (argv[i] === '--all') all = true;
        else if (argv[i] === '--everything') everything = true;
        else if (argv[i].startsWith ('--')) throw new Error (`unknown option ${argv[i]}`);
        else folder = argv[i];
    }
    // Names this computer knows. One or two letters would match everywhere, so those are only found in paths.
    const { root, git, worktreeFiles } = require ('./tree.js');
    const known = [os.userInfo().username];
    for (const key of ['user.name', 'user.email']) try { known.push (git (['config', '--global', key]).toString().trim()); } catch {}
    for (const n of known) if (n && n.length > 2 && ! nobody.test (n) && ! harmlessMail.test (n) && ! names.includes (n)) names.push (n);

    const tree = folder ? folderTree (path.resolve (folder))
                        : (w => everything ? [...w.kept, ...w.left] : w.kept) (worktreeFiles()).map (name => { const full = path.join (root, name); return { name, size: fs.statSync (full).size, read: () => fs.readFileSync (full) }; });
    if (tree.length === 0) throw new Error ('there are no files to look at');
    const found = look (tree, names);
    if (json) fs.writeFileSync (json, JSON.stringify ({ files: tree.length, findings: found }, null, 1));
    print (found, tree.length, all);
    return found.length ? 1 : 0;
}

if (require.main === module) { try { process.exitCode = main (process.argv.slice (2)); } catch (e) { console.error ('check.js: ' + e.message); process.exitCode = 2; } }
module.exports = { look, folderTree };
