// Collects the full licence texts of the libraries for a download of the app or the plug-in.
//   node tools/release/notices.js <deps folder> <file to write>
// The source tree needs only THIRD_PARTY.md; a program made from it has to carry these texts.
'use strict';
const fs = require ('fs');
const path = require ('path');
const [deps, out] = process.argv.slice (2);
if (! deps || ! out) { console.error ('notices.js <deps folder> <file to write>'); process.exit (2); }
const m = 'JUCE/modules/', vst = m + 'juce_audio_processors_headless/format_types/VST3_SDK/', codec = m + 'juce_audio_formats/codecs/', g = m + 'juce_graphics/';
const list = [
    ['JUCE', 'JUCE/LICENSE.md'], ['NeuralAmpModelerCore', 'nam/LICENSE'], ['JSON for Modern C++', 'json/LICENSE.MIT'],
    ['Eigen', 'eigen/COPYING.MPL2'], ['Eigen, parts under BSD', 'eigen/COPYING.BSD'], ['Eigen, parts under Apache-2.0', 'eigen/COPYING.APACHE'], ['Eigen, MINPACK', 'eigen/COPYING.MINPACK'],
    ['ASIO SDK (Windows)', m + 'juce_audio_devices/native/asio/LICENSE.txt'], ['VST3 SDK', vst + 'LICENSE.txt'],
    ['AudioUnitSDK (macOS)', m + 'juce_audio_plugin_client/AU/AudioUnitSDK/LICENSE.txt'],
    ['zlib', m + 'juce_core/zip/zlib/LICENSE'], ['HarfBuzz', g + 'fonts/harfbuzz/COPYING'], ['SheenBidi', g + 'unicode/sheenbidi/LICENSE'],
    ['LunaSVG', g + 'drawables/lunasvg/LICENSE'], ['PlutoVG', g + 'drawables/lunasvg/plutovg/LICENSE'], ['libpng', g + 'image_formats/pnglib/LICENSE'],
    ['jpeglib', g + 'image_formats/jpglib/README'], ['libwebp', g + 'image_formats/libwebp/COPYING'],
    ['FLAC', codec + 'flac/Flac Licence.txt'], ['libogg', codec + 'ogg/COPYING'], ['libvorbis', codec + 'vorbis/COPYING'],
    ['Opus', codec + 'opus/opus/COPYING'], ['opusfile', codec + 'opus/opusfile/COPYING'], ['libopusenc', codec + 'opus/libopusenc/COPYING']
];
const missing = [], parts = [];
for (const [name, file] of list)
{
    const full = path.join (deps, file);
    if (! fs.existsSync (full)) { missing.push (`${name}: ${file}`); continue; }
    parts.push (`${'='.repeat (78)}\n${name}\n${'='.repeat (78)}\n\n${fs.readFileSync (full, 'utf8').replace (/\r/g, '').trim()}\n`);
}
fs.writeFileSync (out + '.partial', parts.join ('\n')); fs.renameSync (out + '.partial', out);
console.log (`${parts.length} licence texts in ${out}`);
if (missing.length) { console.log ('NOT FOUND:\n  ' + missing.join ('\n  ')); process.exitCode = 1; }
