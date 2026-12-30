# Manhunt HD Remaster (v2.0.0.0)

An updated, expanded release of my original **[Manhunt HD Remaster at Manhunt Nexus](https://www.nexusmods.com/manhunt/mods/13)**—bringing **`4x_BSRGAN` AI-upscaled textures** with wall/floor-first priority, crisp mipmaps, a 512 MB pre-WinMain memory patch, tuned SweetFX, and a clean one-click installer/uninstaller to the PC version of *Manhunt*.

---

## What's Included in v2.0.0.0

* **`4x_BSRGAN` AI-Upscaled Level & Character Textures**
  * Rebuilt directly from the original vanilla PC `.txd` archives (`levels/*/pak/modelspc.txd`, `scene1pc.txd`, `GLOBAL/CHARPAK/*.txd`, and `GLOBAL/PAK/gmodelspc.txd`).
  * **Wall/Floor-First Smart Priority**: Large world surfaces (`scene1pc.txd`, capped at `<= 85 MB`) stay at **4× (`2048×2048`)**, stepping down `DXT5` alpha overlays and secondary props to 2× only where needed so every level loads reliably.
  * **Crisp sRGB-Linear Mipmaps** (`2` mip levels on world textures, `1` on models/characters) to preserve sharpness without D3D8 distance blur.
  * **Smart DXT1 / DXT5 Compression** based on per-texture alpha usage.
* **Memory Limit & 4GB Fixes**
  * **`Patch4GB.exe`**: Automatically enables the `IMAGE_FILE_LARGE_ADDRESS_AWARE` flag on `manhunt.exe`, expanding virtual memory from 2 GB to 4 GB.
  * **`winmm.dll` Pre-WinMain Heap Patch**: Expands Manhunt's internal `CMemoryHeap` from **64 MB to 512 MB** before `WinMain` so HD texture packs load without hitting the vanilla ~40 MB crash ceiling.
* **HD Frontend & Visual Enhancements**
  * Custom high-resolution Title, Menu, and Loading screen artwork (`pictures/`).
  * **Tuned SweetFX** (SMAA, Curves, Vibrance, LumaSharpen, Bloom) with **0-bloom** on the title, load, and menu screens and **full bloom** once in-level, plus bundled `d3dx9_43.dll`.
  * **ThirteenAG's Widescreen Fix**, **D3D8 Wrapper**, and **Ultimate ASI Loader**.
  * **ermaccer's Manhunt Fixer** (`exepatch.exe` + `AudioFix.asi`) for modern Windows compatibility.

---

## Installation & Clean Uninstall

1. Download **`Manhunt HD Pack v2-0-0-0.exe`**.
2. Run the installer and point it to your clean *Manhunt* installation folder (auto-detected for Steam).
3. The installer automatically backs up your original `manhunt.exe`, `levels\`, and `pictures\` to `_HDMod_Backup\`, installs `v2000\`, and runs `exepatch.exe` and `Patch4GB.exe`.
4. To completely uninstall and restore your game back to 100% clean vanilla, run **Uninstall** from Windows *Apps & Features* (or `unins000.exe` in your *Manhunt* directory).

---

## Credits

* **ermaccer** — `exepatch.exe` & `AudioFix.asi`
* **ThirteenAG** — Widescreen Fix, D3D8 Wrapper & Ultimate ASI Loader
* **CeeJay.dk** — SweetFX
