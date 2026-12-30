# Build script for ManhuntHDRemasterPad.asi (Win32 x86)
$ErrorActionPreference = "Stop"
$zig = (Get-ChildItem "C:\Users\km379\AppData\Local\Microsoft\WinGet\Packages" -Filter "zig.exe" -Recurse | Select-Object -First 1).FullName
if (-not $zig) { throw "zig.exe not found in WinGet Packages" }

$src = Join-Path $PSScriptRoot "ManhuntHDRemasterPad.cpp"
$out = "c:\GitHub\Manhunt HD Remaster\v2000\scripts\ManhuntHDRemasterPad.asi"

& $zig c++ -target x86-windows-gnu -shared -O2 -std=c++17 $src -o $out -luser32 -lgdi32
if ($LASTEXITCODE -ne 0) { throw "Build failed with exit code $LASTEXITCODE" }
Get-Item $out | Select-Object FullName, Length, LastWriteTime
