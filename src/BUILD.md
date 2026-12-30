# Build Instructions (Manhunt HD Remaster v2.1.0.0)

## Prerequisites
- [Zig](https://ziglang.org/) (provides `zig c++` and `zig rc` for `x86-windows-gnu` Win32 builds)
- [Microsoft.Web.WebView2](https://www.nuget.org/packages/Microsoft.Web.WebView2) (`WebView2.h`)
- [7-Zip](https://www.7-zip.org/) (`7zr.exe`)

## 1. Build `ManhuntHDRemasterPad.asi` (Win32 x86)
```powershell
zig c++ -target x86-windows-gnu -std=c++17 -O2 -shared `
  ManhuntHDRemasterPad\ManhuntHDRemasterPad.cpp `
  -o ManhuntHDRemasterPad.asi `
  -luser32 -lgdi32 -lshell32 -lole32
```

## 2. Build `Manhunt HD Pack v2-0-0-0 to v2-1-0-0 Upgrade.exe` (Win32 x86)
```powershell
cd UpgradeInstaller
zig rc setup.rc setup.res
zig c++ -target x86-windows-gnu -std=c++17 -O2 `
  -I"<path-to-WebView2-include>" `
  setup_host.cpp setup.res `
  -o ManhuntUpgradeStub.exe `
  "-Wl,--subsystem,windows" `
  -lole32 -lshell32 -luser32 -lgdi32 -ladvapi32 -luuid

# Pack the v2.1.0.0 payload (dinput8.dll, Ultimate-ASI-Loader-LICENSE.txt, scripts\*)
7zr.exe a -t7z -mx=9 payload_v21.7z payload_v21\*
cmd /c "copy /b ManhuntUpgradeStub.exe + payload_v21.7z `"Manhunt HD Pack v2-0-0-0 to v2-1-0-0 Upgrade.exe`""
```
