# HG Engine — Open-Source *Hired Guns* (1993) Game Engine Port

**HG Engine** (`v1.0.0`) is an open-source, clean-room **C11 + SDL2** game engine port and reimplementation for the classic 1993 Amiga & Amiga CD32 first-person squad tactical game ***Hired Guns*** (originally developed by DMA Design and published by Psygnosis), playable natively on **Linux, Windows, macOS, and Android**.

> **IMPORTANT LEGAL NOTICE — ZERO GAME ASSETS BUNDLED**
> This repository and all official binary releases contain **100% clean-room engine code and original engine UI icons only**. **No copyrighted game assets, disc images (`.iso`/`.bin`), floppy images (`.adf`), WHDLoad packages, sprites, maps, audio modules, fonts, or lore text are included.**  
> To play, you must supply your own legally owned copy of ***Hired Guns*** (Amiga OCS/ECS floppies, WHDLoad archive, or Amiga CD32 disc image). *HG Engine is an independent fan/preservation engine reimplementation and is not affiliated with or endorsed by the original copyright/trademark holders.*

---

## Supported User-Supplied *Hired Guns* Media & Smart Auto-Detection

Upon first launch (or anytime via **Main Menu -> Options -> Import / Change Game Data...**), import your *Hired Guns* files via:
- **Drag-and-drop** onto the engine window (Linux / Windows / macOS)
- **Built-in File Browser** or **Android System Document Picker (SAF)** (no broad storage permission required)
- **CLI flag**: `hg_engine --import <path-to-iso-lha-zip-adf-or-folder>`
- **Cache Management**: Click **Erase Imported Cache** (`Del` key) on the Importer screen anytime to wipe cached `imported_assets/` cleanly, and watch real-time extraction stages in the live progress bar & info log.

HG Engine automatically inspects archives, disk images, nested ZIPs, and directories:

| User Media Supplied | Detected Profile | Audio & Visual Mode |
|---|---|---|
| **CD32 ISO / BIN+CUE** (`.iso`, `.bin`) or extracted AGA/CD32 folder | `HG_PROFILE_AGA_CD32` | 64-color EHB shaded 3D, HAM8 world/story slides, full AGA/CD32 SFX |
| **WHDLoad Archive** (`.lha`, `.lzh`, `.zip`) or **AmigaDOS Floppies** (`OFS` / `FFS` `.adf`) | `HG_PROFILE_OCS_ECS` | Authentic 32-color / HAM6 palette, OCS Paula SFX & OctaMED MODs |
| **Mixed AGA + OCS Folder / Both Supplied** | **Automatic Priority -> `AGA / CD32`** | Automatically selects higher-fidelity AGA/CD32 assets when both exist |

---

## Key Engine Features

- **Clean-Room Core (`src/hg_tables.c`, `include/hg_scrolly_tr.h`, `src/hg_turkish_pack.c`)**:
  - Procedural distance-attenuation LUTs, mist palette ramps, fallback skies, and FNV-1a hashed localization keys—zero extracted proprietary data tables or `.map` lore strings in the binary.
- **Built-In Clean-Room Archive Readers (`src/hg_archive.c`, `src/hg_importer.c`)**:
  - Zero external archive dependencies: native C11 parsers for **ISO-9660** (`2048`/`2352`), **ZIP** (`STORED`/`DEFLATE`), **Amiga LHA** (`-lh0-`/`-lh4-`/`-lh5-`/`-lh6-`/`-lh7-`), **AmigaDOS ADF** (`OFS` `DOS\0` & `FFS` `DOS\1`), and **RNC1 / cr_decrunch**.
- **Authentic Paula 4-Channel SFX & OctaMED MMD0 Player** (`src/hg_audio.c`)
- **4-Player Local Split-Screen + Optional Large Viewport Mode** (`src/hg_viewport.c`, `src/hg_map_render.c`)
- **Peer-to-Peer Cross-Platform LAN / Direct-IP Co-Op** (`UDP 19930` / LAN discovery `19931`) (`src/hg_net.c`, `src/hg_net_gui.c`)
- **6 Languages Supported**: English, Francais, Deutsch, Italiano, Espanol, and Turkce (`src/hg_turkish_pack.c`)

---

## Quick Start (Prebuilt Binaries)

1. Download the asset-free archive for your platform (`Linux-x86_64.tar.gz`, `Windows-x86_64.zip`, or `macOS-Universal.zip`) from Releases, or install the Android build (`com.demoteam.hgengine`).
2. Launch **HG Engine** (`./hg_engine`, `hg_engine.exe`, or `HG Engine.app`).
3. On the Setup Wizard screen, drag-and-drop (or browse to select) your `.iso`, `.bin`, `.lha`, `.zip`, multi-disk `.adf` folder, or extracted game directory.
4. Once `READY` appears, click **Launch Game**. Your imported files are cached locally under `imported_assets/`.

### CLI Reference
```bash
hg_engine --import /path/to/HiredGuns.iso        # Import media headlessly or before launch
hg_engine --assets /custom/assets_dir            # Override imported_assets location
hg_engine --profile ocs                          # Override runtime profile (ocs | cd32)
hg_engine --self-test --headless                 # Verify imported RNC1/CR assets
```

---

## Building From Source (Linux / macOS / Windows / Android)

Dependencies: C11 compiler (`clang` or `gcc`), **CMake >= 3.16**, and **SDL2** (`libsdl2-dev` / `sdl2`).

```bash
cmake -B build -S .
cmake --build build -j4
./build/hg_engine
```

Cross-platform release builds (Linux, Windows `x86_64`, macOS Universal `arm64 + x86_64`, Android `arm64-v8a` APK/AAB) can be built via [`platforms/package_release.sh`](platforms/package_release.sh).

---

## Controls Summary

- **Mouse / Touch**: Click 3D viewports, inventory slots, map icons, and menus directly
- **Keyboard**: Configurable per-player bindings in **Options -> Key Bindings** (`F1`-`F4` character switch, `F9` Quick Save, `F10` Quick Load, `Alt+Enter` Fullscreen)
- **Gamepads**: Up to 4 simultaneous SDL2/Android controllers with analog aiming & haptic rumble

---

## Privacy & License

- **License**: [MIT License](LICENSE) — Copyright (c) 2026 Demoteam.
- **Privacy Policy**: [PRIVACY_POLICY.md](PRIVACY_POLICY.md) / [GitHub Pages](https://fstasel.github.io/HGEngine/privacy-policy.html) — Zero telemetry, zero analytics, zero storage permissions on Android.
