#!/bin/bash
# Makes Release/wirefx-<version>.dmg out of what scripts/build-mac.sh has built last.
#   scripts/make-dmg.sh             universal: Apple silicon and Intel
#   scripts/make-dmg.sh --native    only what --native has built
# In the image is one installer: app, VST3 and AU go to the places of the user, without a password.
set -eu

preset=macos-universal; suffix=""
[ "${1:-}" = "--native" ] && { preset=macos-release; suffix="-arm64"; [ "$(uname -m)" = arm64 ] || suffix="-x86_64"; }
source="$(cd "$(dirname "$0")/.." && pwd)"
products="$HOME/Library/Caches/ModularRig/build/$preset/ModularRig_artefacts/Release"
version="$(sed -n 's/.*version = "\([^"]*\)".*/\1/p' "$source/Source/plugin/Brand.h" | tr ' ' '-')"
number="${version%%-*}"
[ -d "$products/Standalone/wirefx.app" ] || { echo "먼저 scripts/build-mac.sh 를 실행하세요."; exit 1; }

work="$(mktemp -d)"; trap 'rm -rf "$work"' EXIT
root="$work/root"; mkdir -p "$root/Applications" "$root/Library/Audio/Plug-Ins/VST3" "$root/Library/Audio/Plug-Ins/Components" "$work/image" "$source/Release"
ditto "$products/Standalone/wirefx.app"  "$root/Applications/wirefx.app"
ditto "$products/VST3/wirefx.vst3"       "$root/Library/Audio/Plug-Ins/VST3/wirefx.vst3"
ditto "$products/AU/wirefx.component"    "$root/Library/Audio/Plug-Ins/Components/wirefx.component"
for b in "$root/Applications/wirefx.app" "$root/Library/Audio/Plug-Ins/VST3/wirefx.vst3" "$root/Library/Audio/Plug-Ins/Components/wirefx.component"; do codesign --verify --deep --strict "$b"; done

# Without this the installer looks for an app of the same name anywhere on the disk and replaces that one.
pkgbuild --analyze --root "$root" "$work/parts.plist" >/dev/null
# Every test version has the same number, so a version that is there already is always replaced.
i=0
while /usr/libexec/PlistBuddy -c "Print :$i" "$work/parts.plist" >/dev/null 2>&1; do
    for key in BundleIsRelocatable BundleIsVersionChecked; do
        /usr/libexec/PlistBuddy -c "Delete :$i:$key" "$work/parts.plist" >/dev/null 2>&1 || true
        /usr/libexec/PlistBuddy -c "Add :$i:$key bool false" "$work/parts.plist"
    done
    i=$((i + 1))
done
[ "$i" -ge 3 ] || { echo "묶음을 찾지 못했습니다."; exit 1; }
pkgbuild --root "$root" --component-plist "$work/parts.plist" --identifier com.wirefx.wirefx.pkg --version "$number" --install-location / "$work/wirefx.pkg" >/dev/null

archs="$(lipo -archs "$root/Applications/wirefx.app/Contents/MacOS/wirefx" | tr ' ' ',')"
cat > "$work/distribution.xml" <<XML
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>.wirefx</title>
    <options customize="never" require-scripts="false" hostArchitectures="$archs"/>
    <domains enable_anywhere="false" enable_currentUserHome="true" enable_localSystem="false"/>
    <choices-outline><line choice="all"/></choices-outline>
    <choice id="all" title=".wirefx"><pkg-ref id="com.wirefx.wirefx.pkg"/></choice>
    <pkg-ref id="com.wirefx.wirefx.pkg" version="$number">wirefx.pkg</pkg-ref>
</installer-gui-script>
XML
productbuild --distribution "$work/distribution.xml" --package-path "$work" "$work/image/Install wirefx.pkg" >/dev/null
cat > "$work/image/읽어 보세요.txt" <<'TXT'
1. Install wirefx.pkg 를 두 번 누르면 앱, VST3, AU가 한 번에 설치됩니다.
2. "열 수 없음" 창이 뜨면 닫고, 시스템 설정 > 개인정보 보호 및 보안 아래쪽의 "그래도 열기"를 누르세요.
3. 앱은 홈 폴더의 Applications(응용 프로그램) 안에 있습니다. 처음 켤 때 마이크를 묻습니다. "허용"을 눌러야 기타 소리가 들어옵니다.
4. 로직 프로: 오디오 트랙의 Audio FX > Audio Units > wirefx > .wirefx
   로직이 켜져 있었다면 껐다가 다시 켜세요.
TXT
cat > "$work/image/Read me.txt" <<'TXT'
1. Double-click "Install wirefx.pkg". It installs the app, the VST3 and the AU in one go.
2. If macOS says it cannot be opened, close that window, go to System Settings > Privacy & Security, scroll down and press "Open Anyway".
3. The app is in the Applications folder inside your home folder. It asks for the microphone the first time: press "Allow", that is how your guitar gets in.
4. Logic Pro: on an audio track, Audio FX > Audio Units > wirefx > .wirefx
   If Logic was open, quit it and open it again.
TXT
out="$source/Release/wirefx-$version$suffix.dmg"
hdiutil create -quiet -ov -volname ".wirefx" -srcfolder "$work/image" -format UDZO "$out"
hdiutil verify -quiet "$out"
echo "$out ($(du -h "$out" | cut -f1 | tr -d ' '), $archs)"
