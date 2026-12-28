# Building .wirefx

| System | Result | State |
|---|---|---|
| Windows 10 or 11, 64 bit | app, VST3 | built and tested here |
| macOS 11 or later | app, VST3, AU | built and used on Apple silicon, in Logic Pro as well; Intel untested |
| Linux | sound engine and its tests; app and VST3 | never built by us yet |

Builds on x86-64 need a processor with AVX2 (2013 or later). `-DMR_AVX2=OFF` builds without it; the numbers that some tests expect may then differ.

## Libraries, at fixed versions

| Folder | Version | Commit |
|---|---|---|
| JUCE | 9.0.7 | ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a |
| nam (NeuralAmpModelerCore) | 0.6.2 | c52bc01c510fefeb466b674a6f4441719f690177 |
| eigen | 5.0.1 | bc3b39870ecb690a623a3f49149a358b95c5781d |
| json | 3.12.0 | 55f93686c01528224f448c19128836e7df245f72 |

`scripts/deps.txt` is the list that counts. The scripts fetch exactly these commits with git, and CMake warns when a folder is at another one. The libraries stay outside the source folder. Set `MR_DEPS_DIR` to choose where.

## Tools

| Tool | Version |
|---|---|
| CMake | 3.25 or later |
| git | 2.25 or later |
| Windows | Visual Studio 2022 or its Build Tools, with "Desktop development with C++" (brings CMake and Ninja) |
| macOS | Xcode command line tools with Apple clang 15 or later |
| Linux | GCC or Clang with C++20; not tried yet |
| Node.js | 22, only for the scripts in `tools/release` |

## Windows

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build-windows.ps1 -Test
```

It finds the compiler, fetches the libraries, builds and runs the tests. Add `-Install` to copy the app and the VST3 into your own user folders. For the app alone, add `-Target ModularRig_Standalone` and leave out `-Test`. The results are in `%LOCALAPPDATA%\ModularRig\build\windows-release\ModularRig_artefacts\Release`.

Keep the build folder short (`-BuildDir C:\b`): Windows limits the length of a path.

## macOS

```bash
scripts/build-mac.sh --native --test
```

Without `--native` it builds one file for Apple silicon and Intel. It installs into your own Applications and Plug-Ins folders and needs no password. The result is not signed for other computers. `scripts/make-dmg.sh` (with `--native` after a native build) puts app, VST3 and AU into one installer, `Release/wirefx-<version>.dmg`.

## Linux

Start with the sound engine, which needs no JUCE and no window:

```bash
bash scripts/fetch-deps.sh
cmake -S . -B ~/mr-core -DCMAKE_BUILD_TYPE=Release -DMR_BUILD_PLUGIN=OFF
cmake --build ~/mr-core --parallel 2
ctest --test-dir ~/mr-core -LE 'bench|open' --output-on-failure
```

Then the app. JUCE needs the development packages for ALSA, FreeType, Fontconfig, X11 and OpenGL. On Debian and Ubuntu these are usually:

```bash
sudo apt install build-essential cmake git pkg-config libasound2-dev libfreetype-dev libfontconfig1-dev \
  libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev \
  libgl1-mesa-dev libegl1-mesa-dev
cmake -S . -B ~/mr-app -DCMAKE_BUILD_TYPE=Release -DMR_BUILD_TESTS=OFF
cmake --build ~/mr-app --target ModularRig_Standalone ModularRig_VST3 --parallel 2
```

If a header is missing, JUCE's own list for 9.0.7 decides: `docs/Linux Dependencies.md` in the JUCE repository.

## Tests

| Command | Runs |
|---|---|
| `ctest -LE "bench\|open"` | the checks with a known answer. They have to pass |
| `ctest -L open` | programs with checks that do not hold today. `Tests/open-items.txt` has the reason for each |
| `ctest -L window` | the pages of the window, which is never shown. Needs `-DMR_BUILD_APP_TEST=ON`; `build-windows.ps1 -Test` sets it |
| `ctest -R HostTest` | loads the finished VST3 as a DAW does, without showing its window (`HostTest <plug-in> window` shows it). Needs `-DMR_BUILD_HOST_TEST=ON` as well, or `-Test -HostTest` |
| `ctest -L bench` | processor time |

Checks of processor time inside the other programs only mean something on a machine that does nothing else. `-DMR_FAMILIES="drive;delay"` builds only some effects, which is much faster while you work on one.

## Passing on what you built

A program built from this tree contains JUCE under the AGPL. Whoever gets the program must be able to get exactly the source it was built from. Put the licence texts beside it:

```bash
node tools/release/notices.js <deps folder> THIRD_PARTY_NOTICES.txt
```
