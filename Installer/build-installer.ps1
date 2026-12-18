# build-installer.ps1 - makes BandSketch-1.0.0-Setup.exe in Installer\Output.
#
#   1. Makes the Release build of BandSketch.
#   2. Makes the installer's icon (.ico) from Resources\BandSketch.png.
#   3. Runs Inno Setup on BandSketch.iss.
#
# Run it from anywhere:  & C:\dev\BandSketch\Installer\build-installer.ps1
#
# On this PC, no options are needed. The automatic build on GitHub
# (.github/workflows/build.yml) passes them, because things live elsewhere there:
#   -SoundsDir  a folder holding "LivingRoom Upright" and "Acoustic Kit"
#               (default: the ones in Documents\BandSketch)
#   -BuildDir   the CMake build folder (default: build, next to this folder)

param(
    [string] $SoundsDir = '',
    [string] $BuildDir = ''
)

$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$root = Split-Path $here -Parent
if (-not $BuildDir) { $BuildDir = "$root\build" }

# --- Find the tools ---
# (Adds the saved PATH too, so a tool installed since this window opened is found.)
$env:Path = $env:Path + ';' + [Environment]::GetEnvironmentVariable('Path','Machine') + ';' + [Environment]::GetEnvironmentVariable('Path','User')
# (Any version: looks for "Inno Setup 6", "Inno Setup 7", ... and picks the newest.)
$iscc = @($env:ProgramFiles, ${env:ProgramFiles(x86)}, "$env:LOCALAPPDATA\Programs") |
        ForEach-Object { Get-ChildItem $_ -Directory -Filter "Inno Setup*" -ErrorAction SilentlyContinue } |
        Sort-Object Name -Descending |
        ForEach-Object { Join-Path $_.FullName 'ISCC.exe' } |
        Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $iscc) { throw "Inno Setup isn't installed. Get it from https://jrsoftware.org/isdl.php" }
Write-Host "Using $iscc"

if (Get-Process BandSketch -ErrorAction SilentlyContinue) { throw "Close BandSketch first (the build needs to replace BandSketch.exe)." }

# --- 1. Release build ---
Write-Host "Building BandSketch (Release)..." -ForegroundColor Cyan
cmake --build "$BuildDir" --config Release --target BandSketch -- /m /v:minimal
if ($LASTEXITCODE -ne 0) { throw "The Release build failed." }

# --- 2. The installer's icon: the app's PNG, saved as a Windows .ico ---
Add-Type -AssemblyName System.Drawing
$png = [System.Drawing.Image]::FromFile("$root\Resources\BandSketch.png")
$sizes = 256, 48, 32, 16
$images = foreach ($size in $sizes) {
    $bitmap = New-Object System.Drawing.Bitmap $size, $size
    $g = [System.Drawing.Graphics]::FromImage($bitmap)
    $g.InterpolationMode = 'HighQualityBicubic'
    $g.DrawImage($png, 0, 0, $size, $size)
    $g.Dispose()
    $stream = New-Object System.IO.MemoryStream
    $bitmap.Save($stream, [System.Drawing.Imaging.ImageFormat]::Png)
    $bitmap.Dispose()
    ,$stream.ToArray()
}
$png.Dispose()
# An .ico file: a small header, one entry per size, then the PNG images.
$ico = New-Object System.IO.MemoryStream
$writer = New-Object System.IO.BinaryWriter $ico
$writer.Write([UInt16]0); $writer.Write([UInt16]1); $writer.Write([UInt16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
    $s = $sizes[$i] % 256   # (256 is written as 0)
    $writer.Write([byte]$s); $writer.Write([byte]$s); $writer.Write([byte]0); $writer.Write([byte]0)
    $writer.Write([UInt16]1); $writer.Write([UInt16]32)
    $writer.Write([UInt32]$images[$i].Length); $writer.Write([UInt32]$offset)
    $offset += $images[$i].Length
}
foreach ($bytes in $images) { $writer.Write($bytes) }
[System.IO.File]::WriteAllBytes("$here\BandSketch.ico", $ico.ToArray())

# --- 3. The installer ---
if ($SoundsDir) {
    $piano = Join-Path $SoundsDir 'LivingRoom Upright'
    $drumKit = Join-Path $SoundsDir 'Acoustic Kit'
} else {
    $piano = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'BandSketch\Instruments\LivingRoom Upright'
    $drumKit = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'BandSketch\Drum Kits\Acoustic Kit'
}
if (-not (Test-Path $piano)) { throw "The piano isn't at $piano" }
if (-not (Test-Path "$drumKit\Acoustic Kit.sfz")) { throw "The Acoustic Kit isn't at $drumKit" }

Write-Host "Making the installer..." -ForegroundColor Cyan
& $iscc "/DPianoDir=$piano" "/DDrumKitDir=$drumKit" "/DReleaseDir=$BuildDir\BandSketch_artefacts\Release" "$here\BandSketch.iss"
if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed." }

$setup = Get-ChildItem "$here\Output\*.exe" | Sort-Object LastWriteTime | Select-Object -Last 1
Write-Host ("Done: {0}  ({1:N0} MB)" -f $setup.FullName, ($setup.Length / 1MB)) -ForegroundColor Green
