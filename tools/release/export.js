// Writes the public source tree into a new folder and looks through it. Publishes nothing.
//   node tools/release/export.js <folder>              the last commit, through git archive
//   node tools/release/export.js <folder> --ref v1.0   another commit or tag
//   node tools/release/export.js <folder> --worktree   the working folder with changes not committed yet
// Anything after -- goes to check.js, for example: -- --name "First Last"
// What is left out stands in export.attributes. The folder must be new or empty and outside
// the project. Ends with the result of check.js; the tree stays there for you to look at.
'use strict';
const { spawnSync } = require ('child_process');
const fs = require ('fs');
const path = require ('path');
const { root, git, worktreeFiles, untar } = require ('./tree.js');

function main (argv)
{
    const split = argv.indexOf ('--'), own = split < 0 ? argv : argv.slice (0, split), rest = split < 0 ? [] : argv.slice (split + 1);
    let folder = null, ref = 'HEAD', worktree = false;
    for (let i = 0; i < own.length; ++i)
    {
        if (own[i] === '--ref') ref = own[++i];
        else if (own[i] === '--worktree') worktree = true;
        else if (own[i].startsWith ('--')) throw new Error (`unknown option ${own[i]}`);
        else folder = path.resolve (own[i]);
    }
    if (! folder) throw new Error ('name the folder to write to');
    const inside = path.relative (root, folder);
    if (! inside.startsWith ('..') && ! path.isAbsolute (inside)) throw new Error ('the folder has to lie outside the project');
    if (fs.existsSync (folder) && fs.readdirSync (folder).length) throw new Error (`${folder} is not empty. Choose a new folder.`);

    let files;
    if (worktree)
    {
        const { kept, left } = worktreeFiles();
        files = kept.map (name => ({ name, body: fs.readFileSync (path.join (root, name)) }));
        console.log (`Working folder: ${kept.length} files, ${left.length} left out by export.attributes`);
    }
    else
    {
        if (! /^[\w][\w./^~-]*$/.test (ref)) throw new Error (`${ref} is not a commit or tag`);
        files = untar (git (['archive', '--format=tar', ref]));
        console.log (`${ref} (${git (['rev-parse', '--short', ref + '^{commit}']).toString().trim()}): ${files.length} files`);
    }
    if (files.length === 0) throw new Error ('nothing to write');

    // Written beside the target first, so a half-written tree never looks finished.
    const partial = folder + '.partial';
    fs.rmSync (partial, { recursive: true, force: true });
    for (const f of files)
    {
        const to = path.resolve (partial, f.name);
        if (! to.startsWith (partial + path.sep)) throw new Error (`${f.name} points outside the tree`);
        fs.mkdirSync (path.dirname (to), { recursive: true });
        fs.writeFileSync (to, f.body);
    }
    if (fs.existsSync (folder)) fs.rmdirSync (folder);
    fs.renameSync (partial, folder);
    console.log (`Written to ${folder}, ${(files.reduce ((n, f) => n + f.body.length, 0) / 1048576).toFixed (1)} MB\n`);

    const missing = ['LICENSE', 'THIRD_PARTY.md', 'BUILDING.md', 'README.md', 'scripts/deps.txt', 'tools/release/check.js'].filter (f => ! fs.existsSync (path.join (folder, f)));
    if (missing.length) console.log (`MISSING: ${missing.join (', ')}\n`);
    const status = spawnSync (process.execPath, [path.join (__dirname, 'check.js'), folder, ...rest], { stdio: 'inherit' }).status;
    return status || (missing.length ? 1 : 0);
}

try { process.exitCode = main (process.argv.slice (2)); } catch (e) { console.error ('export.js: ' + e.message); process.exitCode = 2; }
