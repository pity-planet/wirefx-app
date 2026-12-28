<#
Builds everything on Windows and, on request, tests and installs it.
    powershell -ExecutionPolicy Bypass -File scripts\build-windows.ps1 [options]

    -Config Release|Debug
    -Target name        only this target, for example Bench or ModularRig_VST3
    -Test               run the checks afterwards, those of the window too (it is never shown)
    -HostTest           with -Test: also load the finished VST3 as a DAW does
    -Install            copy the VST3 and the app into this user's own folders
    -DepsDir folder     the libraries; fetched when they are not there
    -BuildDir folder    keep it short, Windows limits the length of a path
    -Jobs n             parallel compile jobs

Works with Windows PowerShell 5.1. The file has to keep its UTF-8 byte order mark,
otherwise PowerShell reads the Korean text in the wrong code page.
#>
param (
    [ValidateSet ('Release', 'Debug')] [string] $Config = 'Release',
    [string] $Target = 'all',
    [switch] $Test,
    [switch] $HostTest,
    [switch] $Install,
    [string] $DepsDir = $(if ($env:MR_DEPS_DIR) { $env:MR_DEPS_DIR } else { Join-Path $env:LOCALAPPDATA 'ModularRig\deps' }),
    [string] $BuildDir = '',
    [int] $Jobs = [Math]::Max(1, [Environment]::ProcessorCount - 2)
)

function Write-Step ([string] $Message) { Write-Host "`n== $Message" -ForegroundColor Cyan }
function Stop-WithMessage ([string] $Message) { Write-Host "`n[실패] $Message" -ForegroundColor Red; exit 1 }

$source = Split-Path -Parent $PSScriptRoot
$preset = "windows-$($Config.ToLower())"
if (-not $BuildDir) { $BuildDir = Join-Path $env:LOCALAPPDATA "ModularRig\build\$preset" }

Write-Step '1. 컴파일러 찾기'
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$studio = if (Test-Path $vswhere) { & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath }
if (-not $studio) { Stop-WithMessage 'Visual Studio의 C++ 빌드 도구가 없습니다. Visual Studio Installer에서 "C++를 사용한 데스크톱 개발"을 설치하세요.' }
$cmakeRoot = Join-Path $studio 'Common7\IDE\CommonExtensions\Microsoft\CMake'
# vcvars64 calls vswhere itself and expects to find it on the path.
$env:PATH = "$(Split-Path $vswhere);$env:PATH"
cmd /c "`"$studio\VC\Auxiliary\Build\vcvars64.bat`" >nul && set" | ForEach-Object { if ($_ -match '^([^=]+)=(.*)$') { Set-Item -LiteralPath "env:$($Matches[1])" -Value $Matches[2] } }
if (-not (Get-Command cl -ErrorAction SilentlyContinue)) { Stop-WithMessage "컴파일러 환경을 준비하지 못했습니다. ($studio)" }
$env:PATH = "$cmakeRoot\CMake\bin;$cmakeRoot\Ninja;$env:PATH"
foreach ($tool in 'cmake', 'ninja') { if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) { Stop-WithMessage "$tool 이(가) 없습니다. Visual Studio Installer에서 'Windows용 C++ CMake 도구'를 설치하세요." } }
Write-Host "  $studio"

Write-Step '2. 라이브러리 준비'
$names = Get-Content (Join-Path $PSScriptRoot 'deps.txt') | Where-Object { $_ -match '^[A-Za-z]' } | ForEach-Object { ($_ -split '\s+')[0] }
if ($names | Where-Object { -not (Test-Path (Join-Path $DepsDir $_)) })
{
    & (Join-Path $PSScriptRoot 'fetch-deps.ps1') -Target $DepsDir
    if ($LASTEXITCODE -ne 0) { Stop-WithMessage '라이브러리를 준비하지 못했습니다. 위의 메시지를 확인하세요.' }
}
else { Write-Host "  $DepsDir" }

Write-Step '3. 빌드 설정'
$env:CMAKE_BUILD_PARALLEL_LEVEL = "$Jobs" # also for JUCE's helper, which is built while configuring
$checks = if ($Test) { 'ON' } else { 'OFF' }
$hosted = if ($Test -and $HostTest) { 'ON' } else { 'OFF' }
cmake --preset $preset -S $source -B $BuildDir "-DMR_DEPS_DIR=$DepsDir" "-DMR_BUILD_APP_TEST=$checks" "-DMR_BUILD_HOST_TEST=$hosted"
if ($LASTEXITCODE -ne 0) { Stop-WithMessage '빌드 설정에 실패했습니다. 위의 메시지를 확인하세요.' }

Write-Step "4. 컴파일 ($Config, 동시에 $Jobs 개)"
cmake --build $BuildDir --target $Target --parallel $Jobs
if ($LASTEXITCODE -ne 0) { Stop-WithMessage '컴파일에 실패했습니다. 위에서 처음 나온 error 줄을 확인하세요.' }

if ($Test)
{
    Write-Step '5. 검사'
    # "open": programs with checks that are known not to hold, each with its reason in Tests/open-items.txt.
    ctest --test-dir $BuildDir -LE 'bench|open' --output-on-failure
    if ($LASTEXITCODE -ne 0) { Stop-WithMessage '통과하지 못한 검사가 있습니다.' }
}

$products = Join-Path $BuildDir "ModularRig_artefacts\$Config"
if ($Install)
{
    Write-Step '6. 설치'
    $vst3 = Join-Path $products 'VST3\wirefx.vst3'
    $app = Join-Path $products 'Standalone\wirefx.exe'
    if (-not (Test-Path $vst3) -or -not (Test-Path $app)) { Stop-WithMessage '설치할 파일이 없습니다. Source\plugin 폴더가 있는지, -Target 없이 빌드했는지 확인하세요.' }
    $vst3Folder = Join-Path $env:LOCALAPPDATA 'Programs\Common\VST3'
    $appFolder = Join-Path $env:LOCALAPPDATA 'Programs\wirefx'
    try
    {
        New-Item -ItemType Directory -Force $vst3Folder, $appFolder -ErrorAction Stop | Out-Null
        $old = Join-Path $vst3Folder 'wirefx.vst3'
        if (Test-Path $old) { Remove-Item -Recurse -Force $old -ErrorAction Stop }
        Copy-Item -Recurse $vst3 $vst3Folder -ErrorAction Stop
        Copy-Item -Force $app $appFolder -ErrorAction Stop
    }
    catch { Stop-WithMessage "복사하지 못했습니다. .wirefx와 음악 프로그램을 모두 닫고 다시 실행하세요. ($($_.Exception.Message))" }
    Write-Host "  VST3: $vst3Folder\wirefx.vst3"
    Write-Host "  앱:   $appFolder\wirefx.exe"
}

Write-Host "`n끝났습니다. 결과: $BuildDir" -ForegroundColor Green
exit 0
