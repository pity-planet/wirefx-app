# Builds the app and the VST3 for Windows for passing on and puts them into a folder. On the PC of the owner or in the run "Package" on GitHub.
#   powershell -ExecutionPolicy Bypass -File scripts\package-windows.ps1
# The app is started once, and a picture of the screen goes with it.
param (
    [string] $Out = (Join-Path (Split-Path -Parent $PSScriptRoot) 'Release\pack'),
    [string] $DepsDir = $(if ($env:MR_DEPS_DIR) { $env:MR_DEPS_DIR } else { Join-Path $env:LOCALAPPDATA 'ModularRig\deps' }),
    [string] $BuildDir = (Join-Path $env:LOCALAPPDATA 'ModularRig\build\windows-release')
)

$here = $PSScriptRoot
$ErrorActionPreference = 'Continue'    # GitHub sets Stop, and then every word that git says on its error line would end it
powershell -ExecutionPolicy Bypass -File "$here\fetch-deps.ps1" -Target $DepsDir
if ($LASTEXITCODE -ne 0) { exit 1 }
foreach ($target in 'ModularRig_Standalone', 'ModularRig_VST3')
{
    powershell -ExecutionPolicy Bypass -File "$here\build-windows.ps1" -DepsDir $DepsDir -BuildDir $BuildDir -Target $target
    if ($LASTEXITCODE -ne 0) { exit 1 }
}

$ErrorActionPreference = 'Stop'
$from = "$BuildDir\ModularRig_artefacts\Release"
New-Item -ItemType Directory -Force "$Out\Windows" | Out-Null
Copy-Item "$from\Standalone\wirefx.exe" "$Out\Windows"
Copy-Item -Recurse "$from\VST3\wirefx.vst3" "$Out\Windows"

$app = Start-Process "$Out\Windows\wirefx.exe" -PassThru
Start-Sleep 20
try
{
    Add-Type -AssemblyName System.Windows.Forms, System.Drawing
    $area = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $picture = New-Object System.Drawing.Bitmap $area.Width, $area.Height
    [System.Drawing.Graphics]::FromImage($picture).CopyFromScreen($area.Location, [System.Drawing.Point]::Empty, $area.Size)
    $picture.Save("$Out\window.png")
}
catch { Write-Host "No picture: $($_.Exception.Message)" }
if ($app.HasExited) { Write-Host "The app ended by itself: $($app.ExitCode)"; exit 1 }
Stop-Process $app
exit 0
