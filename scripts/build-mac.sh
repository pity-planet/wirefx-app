#!/bin/bash
# Builds .wirefx on a Mac and installs it for the current user.
#   scripts/build-mac.sh            universal: Apple silicon and Intel
#   scripts/build-mac.sh --native   only for this Mac, about twice as fast to build
#   scripts/build-mac.sh --test     also runs the checks before installing
#
# Nothing needs an administrator password. Everything it writes goes to
#   ~/Library/Caches/ModularRig                   libraries and build files
#   ~/Applications/wirefx.app                the app
#   ~/Library/Audio/Plug-Ins/VST3 and Components  the plug-ins
# Works with the bash 3.2 that macOS ships.
set -u

preset=macos-universal
test=no
for option in "$@"; do
    case "$option" in
        --native) preset=macos-release ;;
        --test)   test=yes ;;
        *)        echo "사용법: scripts/build-mac.sh [--native] [--test]"; exit 2 ;;
    esac
done

source="$(cd "$(dirname "$0")/.." && pwd)"
cache="$HOME/Library/Caches/ModularRig"
deps="${MR_DEPS_DIR:-$cache/deps}"
build="$cache/build/$preset"
log="$cache/build-$preset.log"

step() { echo; echo "== $1"; }
fail() { echo; echo "[실패] $1"; exit 1; }
# Runs a long command quietly; shows the interesting lines when it fails.
quietly()
{
    "$@" >>"$log" 2>&1 && return 0
    echo; echo "--- 오류 부분 ---"
    grep -n -i -E "error[: ]|fatal" "$log" | head -n 20
    echo "--- 기록의 끝 ---"
    tail -n 15 "$log"
    return 1
}

[ "$(uname -s)" = "Darwin" ] || fail "이 스크립트는 맥에서만 실행할 수 있습니다."
[ "$(id -u)" -ne 0 ] || fail "sudo 없이 실행하세요. 관리자 권한은 필요하지 않습니다."
[ -d "$source/Source/plugin" ] || fail "$source/Source/plugin 폴더가 없습니다. 프로젝트 폴더 전체를 맥으로 복사했는지 확인하세요."
mkdir -p "$cache" && : > "$log" || fail "$cache 폴더에 쓸 수 없습니다."

step "1/6 개발 도구 확인"
if ! xcode-select -p >/dev/null 2>&1 || ! xcrun --find clang++ >/dev/null 2>&1; then
    xcode-select --install >/dev/null 2>&1
    fail "Xcode 명령줄 도구가 없습니다. 방금 뜬 창에서 '설치'를 누르고, 설치가 끝나면 이 스크립트를 다시 실행하세요. 창이 없으면 터미널에 xcode-select --install 을 입력하세요."
fi
if ! xcrun clang++ --version >/dev/null 2>&1; then
    fail "Xcode 사용 동의가 필요합니다. 터미널에 sudo xcodebuild -license 를 입력해 동의한 뒤 다시 실행하세요."
fi
clang_major="$(xcrun clang++ -dumpversion | cut -d. -f1)"
[ "${clang_major:-0}" -ge 15 ] 2>/dev/null || fail "Xcode 도구가 너무 오래됐습니다. (지금 $clang_major, 필요 15 이상) 시스템 설정의 소프트웨어 업데이트에서 올리세요."
echo "  Apple clang $clang_major"

cmake=""
for candidate in "$(command -v cmake 2>/dev/null)" /opt/homebrew/bin/cmake /usr/local/bin/cmake /Applications/CMake.app/Contents/bin/cmake "$HOME/Applications/CMake.app/Contents/bin/cmake"; do
    if [ -n "$candidate" ] && [ -x "$candidate" ]; then cmake="$candidate"; break; fi
done
[ -n "$cmake" ] || fail "CMake가 없습니다. 둘 중 하나로 설치한 뒤 다시 실행하세요.
  1) Homebrew가 있으면 터미널에 brew install cmake
  2) https://cmake.org/download 에서 macOS용 .dmg를 받아 CMake를 '응용 프로그램' 폴더로 옮기기"
version="$("$cmake" --version | sed -n '1s/[^0-9]*\([0-9.]*\).*/\1/p')"
major="${version%%.*}"; minor="${version#*.}"; minor="${minor%%.*}"
if [ "$major" -lt 3 ] || { [ "$major" -eq 3 ] && [ "$minor" -lt 25 ]; }; then fail "CMake가 너무 오래됐습니다. (지금 $version, 필요 3.25 이상) 새 버전으로 바꾼 뒤 다시 실행하세요."; fi
echo "  CMake $version"

step "2/6 라이브러리 준비"
bash "$source/scripts/fetch-deps.sh" "$deps" || fail "라이브러리를 준비하지 못했습니다. 바로 위의 메시지를 확인하세요."

step "3/6 빌드 설정"
# The Intel half of a universal file has to run under Rosetta as well, and Rosetta
# knows AVX2 only since macOS 15. An Intel Mac says itself whether it has AVX2.
avx2=OFF
[ "$(uname -m)" = "x86_64" ] && [ "$(sysctl -n hw.optional.avx2_0 2>/dev/null)" = "1" ] && [ "$(sysctl -n sysctl.proc_translated 2>/dev/null)" != "1" ] && avx2=ON
jobs="$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"
export CMAKE_BUILD_PARALLEL_LEVEL="$jobs"
quietly "$cmake" --preset "$preset" -S "$source" -B "$build" "-DMR_DEPS_DIR=$deps" "-DMR_AVX2=$avx2" \
    || fail "빌드 설정에 실패했습니다. 전체 기록: $log"

step "4/6 컴파일 (처음에는 5분에서 20분쯤 걸립니다)"
targets="ModularRig_Standalone ModularRig_VST3 ModularRig_AU"
[ "$test" = yes ] && targets="all"
quietly "$cmake" --build "$build" --parallel "$jobs" --target $targets || fail "컴파일에 실패했습니다. 전체 기록: $log"
if [ "$test" = yes ]; then
    echo "  검사하는 중..."
    quietly "$(dirname "$cmake")/ctest" --test-dir "$build" -LE 'bench|open' --output-on-failure || fail "통과하지 못한 검사가 있어 설치하지 않았습니다. 전체 기록: $log"
fi

step "5/6 서명"
products="$build/ModularRig_artefacts/Release"
app="$products/Standalone/wirefx.app"
vst3="$products/VST3/wirefx.vst3"
au="$products/AU/wirefx.component"
for bundle in "$app" "$vst3" "$au"; do
    [ -d "$bundle" ] || fail "$bundle 이(가) 만들어지지 않았습니다. 전체 기록: $log"
    # "-" signs without a certificate: enough on the Mac that built it, not for passing it on.
    # Without a certificate macOS knows an app by its exact contents and would ask for the microphone after every
    # build. The app is known by its name instead: it asks once.
    rule=()
    [ "$bundle" = "$app" ] && rule=(--requirements '=designated => identifier "com.wirefx.wirefx"')
    quietly codesign --force --deep --sign - ${rule[@]+"${rule[@]}"} "$bundle" || fail "$(basename "$bundle") 서명에 실패했습니다. 전체 기록: $log"
    quietly codesign --verify --deep --strict "$bundle" || fail "$(basename "$bundle") 서명이 올바르지 않습니다. 전체 기록: $log"
    echo "  $(basename "$bundle")"
done

step "6/6 설치"
install() # bundle folder
{
    local name; name="$(basename "$1")"
    mkdir -p "$2" || fail "$2 폴더를 만들 수 없습니다."
    # The new copy goes next to the old one first, so a full disk cannot leave half a plug-in.
    rm -rf "$2/.new-$name"
    ditto "$1" "$2/.new-$name" || { rm -rf "$2/.new-$name"; fail "$name 을(를) $2 에 복사하지 못했습니다. 디스크 공간을 확인하세요."; }
    rm -rf "${2:?}/$name" && mv "$2/.new-$name" "$2/$name" || fail "$2/$name 을(를) 바꾸지 못했습니다. .wirefx와 음악 프로그램을 닫고 다시 실행하세요."
    echo "  $2/$name"
}
install "$app"  "$HOME/Applications"
install "$vst3" "$HOME/Library/Audio/Plug-Ins/VST3"
install "$au"   "$HOME/Library/Audio/Plug-Ins/Components"

# macOS keeps a list of Audio Units; this makes it look again. It restarts by itself.
killall -9 AudioComponentRegistrar >/dev/null 2>&1
echo "  AU 검사 중..."
if auval -v aufx Mdrg Mrig >>"$log" 2>&1; then echo "  AU 검사 통과"
else echo "  [주의] AU 검사를 통과하지 못했습니다. 앱과 VST3는 쓸 수 있습니다. 전체 기록: $log"; fi

echo
echo "끝났습니다."
echo "  앱 실행: open \"$HOME/Applications/wirefx.app\""
echo "  처음 실행할 때 마이크 사용을 물으면 '허용'을 누르세요. 기타 소리가 들어오는 길입니다."
echo "  음악 프로그램에서 안 보이면 프로그램을 다시 열고 플러그인을 다시 검색하세요."
