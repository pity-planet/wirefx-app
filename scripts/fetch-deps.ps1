<#
Fetches the libraries listed in deps.txt, each at exactly the commit given there.
    powershell -ExecutionPolicy Bypass -File scripts\fetch-deps.ps1 [-Target folder]
Running it again only repairs what is missing or at another commit.
Works with Windows PowerShell 5.1. The file has to keep its UTF-8 byte order mark,
otherwise PowerShell reads the Korean text in the wrong code page.
#>
param ([string] $Target = $(if ($env:MR_DEPS_DIR) { $env:MR_DEPS_DIR } else { Join-Path $env:LOCALAPPDATA 'ModularRig\deps' }))

function Stop-WithMessage ([string] $Message) { Write-Host "`n[실패] $Message" -ForegroundColor Red; exit 1 }

# Runs git and shows what it said only when it fails.
function Invoke-Git
{
    $said = & git @args 2>&1
    $ok = $LASTEXITCODE -eq 0
    if (-not $ok) { $said | ForEach-Object { Write-Host "$_" } }
    return $ok
}

if (-not (Get-Command git -ErrorAction SilentlyContinue)) { Stop-WithMessage 'git이 없습니다. https://git-scm.com 에서 git을 설치한 뒤 다시 실행하세요.' }
$list = Join-Path $PSScriptRoot 'deps.txt'
if (-not (Test-Path $list)) { Stop-WithMessage "$list 파일이 없습니다." }
New-Item -ItemType Directory -Force $Target | Out-Null

Write-Host "라이브러리 폴더: $Target"
foreach ($line in Get-Content $list)
{
    if ($line -match '^\s*(#|$)') { continue }
    $name, $url, $tag, $commit, $folders = $line.Trim() -split '\s+'
    if (-not $folders) { Stop-WithMessage "deps.txt의 '$name' 줄이 올바르지 않습니다." }
    $dir = Join-Path $Target $name

    if (Test-Path $dir)
    {
        # Never touch a folder this script did not make.
        if (-not (Test-Path (Join-Path $dir '.git'))) { Stop-WithMessage "$dir 폴더가 이미 있지만 이 스크립트가 만든 것이 아닙니다. 옮기거나 지운 뒤 다시 실행하세요." }
        $have = git -C $dir rev-parse HEAD
        $changed = git -C $dir status --porcelain
        if ($have -eq $commit -and -not $changed) { Write-Host "  $name ${tag}: 이미 있습니다."; continue }
    }
    else
    {
        Write-Host "  $name ${tag}: 내려받는 중..."
        if (-not (Invoke-Git -c core.longpaths=true -c advice.detachedHead=false clone --quiet --depth 1 --branch $tag --filter=blob:none --no-checkout $url $dir)) { Stop-WithMessage "$name 을(를) 내려받지 못했습니다. 인터넷 연결을 확인하고 다시 실행하세요. ($url)" }
    }

    git -C $dir config core.longpaths true
    if (-not (Invoke-Git -C $dir sparse-checkout set --cone ($folders -split ','))) { Stop-WithMessage "$name 의 폴더 선택에 실패했습니다. git을 2.25 이상으로 올리세요." }
    # The tag normally points at the commit. If it was moved, ask for the commit itself.
    git -C $dir cat-file -e "$commit^{commit}" 2>$null
    if ($LASTEXITCODE -ne 0)
    {
        if (-not (Invoke-Git -C $dir fetch --quiet --depth 1 --filter=blob:none origin $commit)) { Stop-WithMessage "$name 의 지정된 커밋 $commit 을(를) 받지 못했습니다." }
    }
    if (-not (Invoke-Git -C $dir -c advice.detachedHead=false checkout --quiet --force --detach $commit)) { Stop-WithMessage "$name 의 파일을 꺼내지 못했습니다. 디스크 공간을 확인하세요." }
    if ((git -C $dir rev-parse HEAD) -ne $commit) { Stop-WithMessage "$name 이(가) 지정된 커밋이 아닙니다." }
    Write-Host "  $name ${tag}: 완료"
}
Write-Host '라이브러리 준비가 끝났습니다.'
exit 0
