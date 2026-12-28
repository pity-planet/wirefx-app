// Shared by check.js and export.js: which files the public tree has, by git's own rules.
// Only reads the repository; nothing is added, committed or sent.
'use strict';
const { execFileSync } = require ('child_process');
const fs = require ('fs');
const path = require ('path');

const root = path.resolve (__dirname, '..', '..');
const rules = path.join (__dirname, 'export.attributes').replace (/\\/g, '/');

function git (args, input)
{
    return execFileSync ('git', ['-c', 'core.quotepath=false', '-c', `core.attributesFile=${rules}`, ...args],
                         { cwd: root, input, maxBuffer: 1 << 30, stdio: ['pipe', 'pipe', 'pipe'] });
}

// The working folder as it is now: tracked and new files, without what .gitignore
// and export.attributes leave out.
function worktreeFiles()
{
    const all = [...new Set (git (['ls-files', '-z', '--cached', '--others', '--exclude-standard']).toString ('utf8').split ('\0'))]
        .filter (f => f && fs.existsSync (path.join (root, f)));
    const said = git (['check-attr', '-z', '--stdin', 'export-ignore'], all.join ('\0') + '\0').toString ('utf8').split ('\0');
    const out = new Set();
    for (let i = 0; i + 2 < said.length; i += 3) if (said[i + 2] === 'set') out.add (said[i]);
    return { kept: all.filter (f => ! out.has (f)).sort(), left: all.filter (f => out.has (f)).sort() };
}

// Reads the tar that git archive writes. A reader of our own keeps Korean file names
// whole on Windows, whichever tar is on the path.
function untar (tar)
{
    const files = [];
    const text = (at, n) => { const b = tar.subarray (at, at + n), e = b.indexOf (0); return b.subarray (0, e < 0 ? n : e).toString ('utf8'); };
    let long = null;
    for (let at = 0; at + 512 <= tar.length && tar[at] !== 0;)
    {
        const size = parseInt (text (at + 124, 12).trim() || '0', 8), type = String.fromCharCode (tar[at + 156]);
        const prefix = text (at + 345, 155), body = tar.subarray (at + 512, at + 512 + size);
        if (type === 'x')
        {
            for (let p = 0; p < body.length;)
            {
                const space = body.indexOf (32, p), n = parseInt (body.subarray (p, space).toString(), 10);
                const line = body.subarray (space + 1, p + n - 1).toString ('utf8');
                if (line.startsWith ('path=')) long = line.slice (5);
                p += n;
            }
        }
        else if (type !== 'g')
        {
            const name = long ?? (prefix ? prefix + '/' : '') + text (at, 100);
            if (type === '0' || type === '\0') files.push ({ name, body });
            else if (type === '2') throw new Error (`${name} is a link. The public tree has plain files only.`);
            long = null;
        }
        at += 512 + Math.ceil (size / 512) * 512;
    }
    return files;
}

module.exports = { root, git, worktreeFiles, untar };
