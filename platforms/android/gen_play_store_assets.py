#!/usr/bin/env python3
"""
Generate Google Play Store clean-room graphic assets for HG Engine (com.demoteam.hgengine):
1. icon_512x512.png (512x512 32-bit RGBA PNG from hgengine_icon.jpg)
2. feature_graphic_1024x500.png (1024x500 24-bit RGB PNG using hgengine_icon.jpg + sci-fi grid + clean 8x8 pixel font)
ZERO copyrighted 1993 artwork or screenshots are used.
"""
import os
import re
from PIL import Image, ImageDraw

BASE_DIR = "/root/hg-sandbox/HGEngine/releases/android/play_store"
ICON_JPG = "/root/hg-sandbox/HGEngine/platforms/icons/hgengine_icon.jpg"
FONT_H   = "/root/hg-sandbox/HGEngine/include/hg_builtin_font.h"


def load_8x8_font(path):
    with open(path, "r", encoding="utf-8") as f:
        text = f.read()
    rows = re.findall(r"\{([0x0-9a-fA-F,\s]+)\}", text)
    glyphs = []
    for row in rows[:95]:
        vals = [int(x.strip(), 16) for x in row.split(",") if x.strip()]
        if len(vals) == 8:
            glyphs.append(vals)
    return glyphs


def draw_pixel_text(img, glyphs, x, y, text, color, scale=2, shadow=True):
    px = img.load()
    w, h = img.size
    for ci, ch in enumerate(text):
        code = ord(ch)
        if code < 32 or code >= 127:
            continue
        g = glyphs[code - 32]
        gx0 = x + ci * 8 * scale
        for row_i in range(8):
            bits = g[row_i]
            for col_i in range(8):
                if (bits >> (7 - col_i)) & 1:
                    for dy in range(scale):
                        for dx in range(scale):
                            sx = gx0 + col_i * scale + dx
                            sy = y + row_i * scale + dy
                            if shadow and 0 <= sx + scale < w and 0 <= sy + scale < h:
                                px[sx + scale, sy + scale] = (4, 8, 12)
                            if 0 <= sx < w and 0 <= sy < h:
                                px[sx, sy] = color


def main():
    os.makedirs(BASE_DIR, exist_ok=True)
    glyphs = load_8x8_font(FONT_H)
    icon_src = Image.open(ICON_JPG).convert("RGB")

    # 1. Ensure 512x512 RGBA App Icon exists
    icon_512 = icon_src.resize((512, 512), Image.Resampling.LANCZOS).convert("RGBA")
    icon_512.save(os.path.join(BASE_DIR, "icon_512x512.png"), "PNG")

    # 2. Clean-Room 1024x500 Feature Graphic
    W, H = 1024, 500
    bg = Image.new("RGB", (W, H), (12, 20, 29))
    draw = ImageDraw.Draw(bg)

    # Subtle radial-like scanline + grid backdrop matching Setup UI
    for gy in range(0, H, 24):
        draw.line([(0, gy), (W, gy)], fill=(19, 34, 46), width=1)
    for gx in range(0, W, 24):
        draw.line([(gx, 0), (gx, H)], fill=(19, 34, 46), width=1)

    # Outer & inner sci-fi accent frame
    draw.rectangle([16, 16, W - 17, H - 17], outline=(40, 120, 128), width=2)
    draw.rectangle([24, 24, W - 25, H - 25], outline=(27, 69, 77), width=1)

    # Left panel: framed HG Engine emblem (360x360)
    em_size = 360
    em_x = 52
    em_y = (H - em_size) // 2
    draw.rectangle([em_x - 6, em_y - 6, em_x + em_size + 5, em_y + em_size + 5],
                   fill=(17, 30, 42), outline=(244, 184, 68), width=3)
    emblem = icon_src.resize((em_size, em_size), Image.Resampling.LANCZOS)
    bg.paste(emblem, (em_x, em_y))

    # Right panel: clean crisp banner typography & badges
    rx = 456
    draw.rectangle([rx - 14, 54, W - 44, 174], fill=(17, 34, 46), outline=(60, 194, 180), width=2)
    draw_pixel_text(bg, glyphs, rx + 8, 72, "HG ENGINE", (244, 184, 68), scale=5, shadow=True)
    draw_pixel_text(bg, glyphs, rx + 10, 128, "PORT FOR HIRED GUNS (1993)", (140, 212, 206), scale=2, shadow=True)

    # Feature chips
    chips = [
        ("CD32 .ISO / .BIN", "AGA 64-Color & HAM8 Auto-Mode", (76, 224, 154)),
        ("WHDLOAD .LHA & .ADF", "32-Color / HAM6 & Paula OCS", (86, 212, 244)),
        ("4P SPLIT-SCREEN & LAN", "Local Co-Op + Direct-IP UDP", (244, 184, 68)),
        ("ZERO ASSETS BUNDLED", "Supply Your Hired Guns Media", (208, 140, 255)),
    ]
    cy = 198
    for title, desc, accent in chips:
        draw.rectangle([rx - 14, cy, W - 44, cy + 54], fill=(14, 24, 34), outline=(36, 74, 88), width=1)
        draw.rectangle([rx - 14, cy, rx - 8, cy + 54], fill=accent)
        draw_pixel_text(bg, glyphs, rx + 6, cy + 8, title, accent, scale=2, shadow=True)
        draw_pixel_text(bg, glyphs, rx + 6, cy + 30, desc, (212, 228, 240), scale=2, shadow=True)
        cy += 64

    out_fg = os.path.join(BASE_DIR, "feature_graphic_1024x500.png")
    bg.save(out_fg, "PNG")

    listing_md = """# Google Play Store Listing Metadata — HG Engine (`com.demoteam.hgengine`)

## App Details
- **App Name**: `HG Engine (for Hired Guns)` (or `HG Engine`)
- **Package Name**: `com.demoteam.hgengine`
- **Version Name / Code**: `1.0.0` (`versionCode: 1`)
- **Category**: Arcade / Action (or Tools)
- **Content Rating**: Everyone 10+ / PEGI 12 (Mild Fantasy Violence — user-supplied game content)
- **Contact / Source URL**: `https://github.com/fstasel/HGEngine`
- **Privacy Policy URL**: `https://fstasel.github.io/HGEngine/privacy-policy.html`

## Short Description (80 chars max)
`Open-source Hired Guns (1993) engine port. Bring your own ISO, WHDLoad, or ADF.` (80 chars)

## Full Description
**HG Engine** is a free, open-source, clean-room cross-platform C11/SDL2 game engine port built to run the classic 1993 Amiga & Amiga CD32 tactical 4-player squad game **Hired Guns** natively on Android.

**IMPORTANT: ZERO GAME ASSETS BUNDLED**
HG Engine does **NOT** include any copyrighted Hired Guns artwork, disc images, floppy images, levels, music, fonts, or ROMs. To play, tap **Browse Files (SAF)** on the Setup & Media Importer screen and select your own legally owned copy of *Hired Guns* using Android's secure document picker:
- **Hired Guns CD32 Disc Image** (`.iso`, `.bin`) — unlocks 64-color EHB 3D shading, HAM8 world/story art, and full AGA/CD32 audio
- **WHDLoad Package** (`.lha`, `.lzh`, `.zip`) — runs authentic 32-color / HAM6 OCS/ECS mode with Paula SFX & OctaMED music
- **AmigaDOS Floppy Disks** (`.adf`, OFS/FFS) — multi-select floppies to automatically merge all disks into your local library
- **Smart Auto-Detection & Cache Cleaner**: If both OCS and AGA media are supplied, AGA/CD32 automatically takes priority. Live progress bar + info log show import status, and **Erase Data Cache** clears imported files anytime.

*Disclaimer: Independent open-source engine reimplementation; not affiliated with or endorsed by the original copyright or trademark holders.*

### Engine Highlights
- Responsive full-screen & original-aspect scalers, plus Large Viewport co-op layout
- Multi-touch controls designed for phones/tablets alongside USB/Bluetooth gamepad support (with haptic vibration) and hardware mouse/keyboard support
- Cross-platform Direct-IP & LAN UDP co-op multiplayer (peer-to-peer only, asset-hash verified)
- 6 languages supported: English, Francais, Deutsch, Italiano, Espanol, Turkce
- Zero telemetry, zero ads, and zero broad external storage permissions

Source code & documentation (MIT License): https://github.com/fstasel/HGEngine
"""
    with open(os.path.join(BASE_DIR, "PLAY_STORE_LISTING.md"), "w", encoding="utf-8") as lf:
        lf.write(listing_md)

    print(f"[PASS] Generated clean-room icon_512x512.png, feature_graphic_1024x500.png, and PLAY_STORE_LISTING.md in {BASE_DIR}")


if __name__ == "__main__":
    main()
