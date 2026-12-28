# Third-party software

Read from the licence files and from `JUCE.spdx.json` at the commits in `scripts/deps.txt`. The source tree holds none of these libraries; the scripts fetch them.

## Fetched

| Name | Version | Licence | Use |
|---|---|---|---|
| JUCE | 9.0.7 | AGPL-3.0-only (chosen) or commercial | window, audio and MIDI devices, files, VST3, AU and app |
| NeuralAmpModelerCore | 0.6.2 | MIT, (c) 2023 Steven Atkinson | plays NAM captures the user loads |
| Eigen | 5.0.1 | MPL-2.0; some files BSD, Apache-2.0, MINPACK | arithmetic inside NAM |
| JSON for Modern C++ | 3.12.0 | MIT, (c) 2013-2025 Niels Lohmann | reads captures inside NAM |

Eigen is used unchanged. Its source: https://gitlab.com/libeigen/eigen

## Inside JUCE and compiled into the app or plug-in

| Name | Version | Licence | Use |
|---|---|---|---|
| ASIO SDK | 2.3 | GPL-3.0-only (chosen) or Steinberg ASIO | audio devices, Windows |
| VST3 SDK | 3.8.0 | MIT | the plug-in |
| AudioUnitSDK | 1.1.0 | Apache-2.0 | the plug-in, macOS |
| zlib | 1.3.2 | Zlib | compression |
| HarfBuzz | 15.0.0 | MIT-Modern-Variant | text |
| SheenBidi | 2.9.0 | Apache-2.0 | text direction |
| LunaSVG, PlutoVG | 3.5.0, 1.3.2 | MIT | drawings |
| libpng | 1.6.58 | libpng-2.0 | pictures |
| jpeglib | 10.0 | IJG | pictures |
| libwebp | 1.6.0 | BSD-3-Clause | pictures |
| FLAC | 1.5.0 | BSD-3-Clause | sound files |
| libogg, libvorbis | 1.3.6, 1.3.7 | BSD-3-Clause | sound files |
| Opus, opusfile, libopusenc | 1.6.1, 0.12-59, 0.3 | BSD-3-Clause | sound files |

This software is based in part on the work of the Independent JPEG Group.

JUCE turns the sound and picture formats on by default, and this project leaves them on. The linker may drop what nothing calls; the table names them all to be safe.

## Inside JUCE and not used

LV2 with lilv, serd, sord and sratom (hosting is off), AAX SDK (not built), Oboe (Android), Box2D, CHOC, QuickJS, OpenGL headers and Chromium cubic_bezier (modules that are not linked), and the examples and Projucer.

## Full texts

A download of the app or plug-in has to carry the full licence texts. This writes them into one file:

```bash
node tools/release/notices.js <deps folder> THIRD_PARTY_NOTICES.txt
```

No fonts, recordings, impulse responses or captures of others are part of the project.

## Published figures with a condition

The part values of one block (`drive.cypress`, BOSS BD-2W) and some comparison figures in one test were read from a page that forbids commercial use without permission. What exactly, and what could take their place: [Docs/open-source/BD-2-SOURCES.md](Docs/open-source/BD-2-SOURCES.md). To be decided by the owner before anything is published.
