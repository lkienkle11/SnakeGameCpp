$ErrorActionPreference = "Stop"
$Root = Resolve-Path (Join-Path $PSScriptRoot "..")
$BuildDir = Join-Path $Root "build"
$DistDir = Join-Path $Root "dist"
$WinBundle = Join-Path $DistDir "windows"

New-Item -ItemType Directory -Force -Path $DistDir, $WinBundle | Out-Null

$Cmake = "F:\Projects\SnakeGameCpp\.tmp\tools\cmake-3.31.4-windows-x86_64\bin\cmake.exe"
if (-not (Test-Path $Cmake)) { $Cmake = "cmake" }

$env:TEMP = Join-Path $Root ".tmp"
$env:TMP = Join-Path $Root ".tmp"
& $Cmake -S $Root -B $BuildDir -G Ninja -DCMAKE_BUILD_TYPE=Release
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $Cmake --build $BuildDir -j 8
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

& (Join-Path $BuildDir "snake_unit_tests.exe")
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Stage portable Windows bundle
Copy-Item (Join-Path $BuildDir "SnakeGame.exe") $WinBundle -Force
Copy-Item (Join-Path $BuildDir "*.dll") $WinBundle -Force
Copy-Item (Join-Path $BuildDir "assets") $WinBundle -Recurse -Force

# Also create single-file zip and self-extracting installer .exe if 7z SFX or IExpress is available
$ZipOut = Join-Path $DistDir "SnakeArena-1.1.0-win64-portable.zip"
if (Test-Path $ZipOut) { Remove-Item $ZipOut -Force }
Compress-Archive -Path (Join-Path $WinBundle "*") -DestinationPath $ZipOut -Force

$ExeOut = Join-Path $DistDir "SnakeArena-1.1.0-win64.exe"
Copy-Item (Join-Path $BuildDir "SnakeGame.exe") $ExeOut -Force

Write-Output "Windows build staged at: $WinBundle"
Write-Output "Portable ZIP: $ZipOut"
Write-Output "Executable: $ExeOut"
