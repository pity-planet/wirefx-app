#!/bin/bash
# Fetches the libraries listed in deps.txt, each at exactly the commit given there.
#   scripts/fetch-deps.sh [folder]
# The folder is the first argument, or MR_DEPS_DIR, or a cache folder. Running it
# again only repairs what is missing or at another commit.
# Works with the bash 3.2 that macOS ships.
set -u

here="$(cd "$(dirname "$0")" && pwd)"
list="$here/deps.txt"
case "$(uname -s)" in
    Darwin) default="$HOME/Library/Caches/ModularRig/deps" ;;
    MINGW*|MSYS*) default="$(cygpath -m "${LOCALAPPDATA:-$HOME}")/ModularRig/deps" ;;
    *)      default="$HOME/.cache/ModularRig/deps" ;;
esac
target="${1:-${MR_DEPS_DIR:-$default}}"

fail() { echo; echo "[실패] $1" >&2; exit 1; }
# Runs git and shows what it said only when it fails.
run() { local said; said="$(git "$@" 2>&1)" && return 0; echo "$said" >&2; return 1; }

command -v git >/dev/null 2>&1 || fail "git이 없습니다. git을 먼저 설치하세요. (맥: 터미널에서 xcode-select --install)"
[ -f "$list" ] || fail "$list 파일이 없습니다."
mkdir -p "$target" || fail "$target 폴더를 만들 수 없습니다."

fetch() # name url tag commit folders
{
    local dir="$target/$1" have
    if [ -e "$dir" ]; then
        have="$(git -C "$dir" rev-parse HEAD 2>/dev/null)"
        if [ "$have" = "$4" ] && [ -z "$(git -C "$dir" status --porcelain 2>/dev/null)" ]; then
            echo "  $1 $3: 이미 있습니다."
            return 0
        fi
        # Never delete a folder this script did not make.
        [ -d "$dir/.git" ] || fail "$dir 폴더가 이미 있지만 이 스크립트가 만든 것이 아닙니다. 옮기거나 지운 뒤 다시 실행하세요."
    else
        echo "  $1 $3: 내려받는 중..."
        run -c core.longpaths=true -c advice.detachedHead=false clone --quiet --depth 1 --branch "$3" \
            --filter=blob:none --no-checkout "$2" "$dir" || fail "$1 을(를) 내려받지 못했습니다. 인터넷 연결을 확인하고 다시 실행하세요. ($2)"
    fi

    git -C "$dir" config core.longpaths true
    run -C "$dir" sparse-checkout set --cone $(echo "$5" | tr ',' ' ') || fail "$1 의 폴더 선택에 실패했습니다. git을 2.25 이상으로 올리세요."
    # The tag normally points at the commit. If it was moved, ask for the commit itself.
    git -C "$dir" cat-file -e "$4^{commit}" 2>/dev/null \
        || run -C "$dir" fetch --quiet --depth 1 --filter=blob:none origin "$4" \
        || fail "$1 의 지정된 커밋 $4 을(를) 받지 못했습니다."
    run -C "$dir" -c advice.detachedHead=false checkout --quiet --force --detach "$4" || fail "$1 의 파일을 꺼내지 못했습니다. 디스크 공간을 확인하세요."
    [ "$(git -C "$dir" rev-parse HEAD)" = "$4" ] || fail "$1 이(가) 지정된 커밋이 아닙니다."
    echo "  $1 $3: 완료"
}

echo "라이브러리 폴더: $target"
while read -r name url tag commit folders rest; do
    case "$name" in ''|\#*) continue ;; esac
    [ -n "$folders" ] || fail "deps.txt의 '$name' 줄이 올바르지 않습니다."
    fetch "$name" "$url" "$tag" "$commit" "$folders" </dev/null || exit 1
done < <(tr -d '\r' < "$list")
echo "라이브러리 준비가 끝났습니다."
