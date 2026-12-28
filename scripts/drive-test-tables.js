// Writes Tests/DriveTestTables.h: the numbers of research/specs/drive.json that the
// DriveTest programs compare with. They come from another solver than the plugin's.
//     node scripts/drive-test-tables.js
const fs = require("fs"), path = require("path");
const root = path.join(__dirname, "..");
const spec = JSON.parse(fs.readFileSync(path.join(root, "research/specs/drive.json"), "utf8"));

const num = x => x === null || x === undefined ? "kNone" : String(x);
const list = a => "{ " + [0, 1, 2, 3, 4].map(i => num(a && a[i])).join(", ") + " }";
const pins = { Q: ["collector", "base", "emitter"], J: ["drain", "gate", "source"], M: ["drain", "gate", "source"], T: ["plate", "grid", "cathode"], I: ["input", "output", "supply", "ground"] };

const gains = [], loud = [], points = [], settings = [];
for (const b of spec.blocks) {
    const c = b.checks || {};
    if (b.netlist) for (const p of b.controls) {
        const at = typeof p.default === "number" ? p.default : (p.choices || ["off", "on"]).indexOf(p.default);
        if (typeof p.default === "number" || at >= 0) settings.push(`    { "${b.id}", "${p.id}", ${at} },`);
    }
    for (const r of (c.smallSignalGainDb || {}).rows || [])
        gains.push(`    { "${b.id}", "${r.setting}", ${list(r.idealOpAmps)}, ${list(r.realOpAmps || r.idealOpAmps)} },`);
    for (const r of (c.largeSignal || {}).rows || [])
        loud.push(`    { "${b.id}", ${r.inputPeakV}, ${r.outputRmsV}, { ${r.harmonicsDbc.join(", ")} } },`);
    for (const [part, volts] of Object.entries(c.operatingPointVolts || {})) {
        const line = b.netlist.map(l => l.replace(/^\[[^\]]*\]\s*/, "").split(/\s+/)).find(w => w[1] === part);
        if (!line) throw new Error(b.id + ": no part " + part);
        // The base of a Darlington is written down for its second transistor.
        const inner = line[0] === "Q" && (spec.deviceModels.bjts[line[5]] || {}).darlington;
        pins[line[0]].forEach((pin, i) => { const node = inner && pin === "base" ? part + "_middle" : line[2 + i]; if (node !== "0" && volts[pin] !== undefined) points.push(`    { "${b.id}", "${part} ${pin}", "${node}", ${volts[pin]} },`); });
    }
}
const text = `#pragma once
// Written by scripts/drive-test-tables.js from research/specs/drive.json. Do not edit.
// Calculated there with a solver that shares no code with this project's.
#include <limits>

namespace drivetest
{
constexpr double kNone = std::numeric_limits<double>::infinity();
constexpr double kTableHz[5] { 60.0, 250.0, 1000.0, 4000.0, 10000.0 };

// The control positions the numbers below were calculated for, except where a row says otherwise.
struct Setting { const char* block; const char* control; double value; };
inline constexpr Setting kSettings[]
{
${settings.join("\n")}
};

// Small-signal gain in dB, output against input. "real" has op-amps of finite bandwidth.
struct GainRow { const char* block; const char* setting; double ideal[5], real[5]; };
inline constexpr GainRow kGains[]
{
${gains.join("\n")}
};

// A 240 Hz sine at the default controls; harmonics 2 to 5 against the fundamental.
struct LoudRow { const char* block; double inputPeakVolts, outputRmsVolts, harmonicsDb[4]; };
inline constexpr LoudRow kLoud[]
{
${loud.join("\n")}
};

// Voltages at rest.
struct RestPoint { const char* block; const char* what; const char* node; double volts; };
inline constexpr RestPoint kRest[]
{
${points.join("\n")}
};
} // namespace drivetest
`;
fs.writeFileSync(path.join(root, "Tests/DriveTestTables.h"), text);
console.log(`${gains.length} gain rows, ${loud.length} loud rows, ${points.length} rest points`);
