#!/usr/bin/env python3
"""
Convert /root/hg-sandbox/HGEngine/platforms/icons/hgengine_icon.jpg into all platform icon formats:
- /root/hg-sandbox/HGEngine/platforms/icons/hgengine_icon_512.png
- /root/hg-sandbox/HGEngine/platforms/icons/hgengine_icon_256.png
- /root/hg-sandbox/HGEngine/platforms/linux/hg_engine.png
- /root/hg-sandbox/HGEngine/platforms/windows/hg_engine.ico
- /root/hg-sandbox/HGEngine/platforms/macos/hg_engine.icns
- /root/hg-sandbox/HGEngine/platforms/android/res/mipmap-{mdpi,hdpi,xhdpi,xxhdpi,xxxhdpi}/ic_launcher.png
- /root/hg-sandbox/HGEngine/releases/android/play_store/icon_512x512.png
- /root/hg-sandbox/HGEngine/include/hg_icon_data.h
"""
import io
import os
import struct
from PIL import Image


def build_icns(img, out_path):
    chunks = [
        (b'icp4', 16),
        (b'icp5', 32),
        (b'icp6', 64),
        (b'ic07', 128),
        (b'ic08', 256),
        (b'ic09', 512),
        (b'ic10', 1024),
    ]
    body = bytearray()
    for ostype, sz in chunks:
        resized = img.resize((sz, sz), Image.Resampling.LANCZOS)
        buf = io.BytesIO()
        resized.save(buf, format='PNG')
        png_bytes = buf.getvalue()
        body.extend(struct.pack('>4sI', ostype, 8 + len(png_bytes)))
        body.extend(png_bytes)
    with open(out_path, 'wb') as f:
        f.write(struct.pack('>4sI', b'icns', 8 + len(body)))
        f.write(body)


def main():
    root_dir = "/root/hg-sandbox/HGEngine"
    icons_dir = os.path.join(root_dir, "platforms/icons")
    os.makedirs(icons_dir, exist_ok=True)

    src_jpg = os.path.join(icons_dir, "hgengine_icon.jpg")
    img = Image.open(src_jpg).convert("RGBA")

    img512 = img.resize((512, 512), Image.Resampling.LANCZOS)
    img256 = img.resize((256, 256), Image.Resampling.LANCZOS)
    img512.save(os.path.join(icons_dir, "hgengine_icon_512.png"), format="PNG")
    img256.save(os.path.join(icons_dir, "hgengine_icon_256.png"), format="PNG")
    img256.save(os.path.join(root_dir, "platforms/linux/hg_engine.png"), format="PNG")

    play_store_dir = os.path.join(root_dir, "releases/android/play_store")
    os.makedirs(play_store_dir, exist_ok=True)
    img512.save(os.path.join(play_store_dir, "icon_512x512.png"), format="PNG")

    ico_path = os.path.join(root_dir, "platforms/windows/hg_engine.ico")
    img.save(ico_path, format="ICO", sizes=[(16, 16), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])

    icns_path = os.path.join(root_dir, "platforms/macos/hg_engine.icns")
    build_icns(img, icns_path)

    mipmaps = {
        "mipmap-mdpi": 48,
        "mipmap-hdpi": 72,
        "mipmap-xhdpi": 96,
        "mipmap-xxhdpi": 144,
        "mipmap-xxxhdpi": 192,
    }
    for folder, sz in mipmaps.items():
        mdir = os.path.join(root_dir, "platforms/android/res", folder)
        os.makedirs(mdir, exist_ok=True)
        mimg = img.resize((sz, sz), Image.Resampling.LANCZOS)
        mimg.save(os.path.join(mdir, "ic_launcher.png"), format="PNG")

    img64 = img.resize((64, 64), Image.Resampling.LANCZOS)
    hdr_path = os.path.join(root_dir, "include/hg_icon_data.h")
    pixels = list(img64.getdata())
    with open(hdr_path, "w") as f:
        f.write("#ifndef HG_ICON_DATA_H\n#define HG_ICON_DATA_H\n#include <stdint.h>\n")
        f.write("#define HG_ICON_WIDTH 64\n#define HG_ICON_HEIGHT 64\n")
        f.write("static const uint32_t k_hg_icon_argb[64 * 64] = {\n")
        for i in range(0, len(pixels), 8):
            row = pixels[i:i+8]
            hexes = [f"0x{(a<<24)|(r<<16)|(g<<8)|b:08X}U" for (r, g, b, a) in row]
            f.write("    " + ", ".join(hexes) + ",\n")
        f.write("};\n#endif\n")

    print("Successfully generated all HG Engine platform icons from hgengine_icon.jpg!")


if __name__ == "__main__":
    main()
