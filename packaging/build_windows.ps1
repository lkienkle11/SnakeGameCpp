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
Remove-Item -Recurse -Force (Join-Path $DistDir "win-pkg") -ErrorAction SilentlyContinue
$WinPkg = Join-Path $DistDir "win-pkg"
New-Item -ItemType Directory -Force -Path $WinPkg | Out-Null
Copy-Item (Join-Path $BuildDir "SnakeGame.exe") $WinBundle -Force
Copy-Item (Join-Path $BuildDir "*.dll") $WinBundle -Force
Copy-Item (Join-Path $BuildDir "assets") $WinBundle -Recurse -Force

Copy-Item (Join-Path $WinBundle "*") $WinPkg -Recurse -Force

# Also create single-file zip and Windows Setup Installer if Inno Setup (ISCC) is available
$ZipOut = Join-Path $DistDir "SnakeArena-2.1.0-win64-portable.zip"
if (Test-Path $ZipOut) { Remove-Item $ZipOut -Force }
Compress-Archive -Path (Join-Path $WinBundle "*") -DestinationPath $ZipOut -Force

$ExeOut = Join-Path $DistDir "SnakeArena-2.1.0-win64.exe"
Copy-Item (Join-Path $BuildDir "SnakeGame.exe") $ExeOut -Force

$IsccCmd = Get-Command iscc -ErrorAction SilentlyContinue
if (-not $IsccCmd -and (Test-Path "C:\Program Files (x86)\Inno Setup 6\ISCC.exe")) {
    $IsccPath = "C:\Program Files (x86)\Inno Setup 6\ISCC.exe"
} elseif ($IsccCmd) {
    $IsccPath = $IsccCmd.Source
}
if ($IsccPath) {
    & $IsccPath (Join-Path $PSScriptRoot "windows_installer.iss")
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Write-Output "Setup Installer: $(Join-Path $DistDir 'SnakeArena-2.1.0-win64-setup.exe')"
}

Write-Output "Windows build staged at: $WinBundle"
Write-Output "Portable ZIP: $ZipOut"
Write-Output "Executable: $ExeOut"
