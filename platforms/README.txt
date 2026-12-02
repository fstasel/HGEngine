HG ENGINE v1.0.0 — HIRED GUNS (1993) ENGINE PORT — QUICK START GUIDE
====================================================================

IMPORTANT NOTICE:
HG Engine is an open-source, clean-room C11 + SDL2 game engine port of the
classic 1993 Amiga / CD32 game Hired Guns (MIT License).
It contains NO bundled copyrighted game assets, ROMs, ISOs, ADFs, graphics,
or music. You must supply your own legally owned copy of Hired Guns.

HOW TO IMPORT YOUR GAME FILES:
1. Run HG Engine (hg_engine / hg_engine.exe / HG Engine.app).
2. On the Setup & Media Importer screen, provide your legally owned copy of Hired Guns:
   - CD32 disc image (.iso or .bin)          -> Runs in AGA / CD32 Edition
   - WHDLoad archive (.lha, .lzh, or .zip)   -> Runs in OCS / ECS (32-color/HAM6)
   - AmigaDOS floppy images (.adf, OFS/FFS)  -> Select folder or Disk 1 holding all disks
   - Extracted game directory
3. Drag-and-drop the file/folder onto the HG Engine window, browse using the
   built-in file selector, or launch from CLI:
      hg_engine --import /path/to/HiredGuns.iso
4. Watch the live progress bar & info log while media streams and unpacks.
   Use "Erase Imported Cache" (or Delete key) anytime to clear imported_assets/.
5. If both OCS/ECS and AGA/CD32 files are present in the same folder,
   HG Engine automatically prioritizes AGA/CD32 Edition.
6. Switch or re-import game datasets anytime via:
      Main Menu -> Options -> Import / Change Game Data...

SAVES & CONFIGURATION:
- Settings (hg_config.cfg), save slots (save_slot*.bin), and imported files
  (imported_assets/) are stored locally next to the executable (or in the
  user Application Support / app-private directory on macOS & Android).

SOURCE CODE, PRIVACY POLICY & LICENSE:
- Repository: https://github.com/fstasel/HGEngine
- Privacy:    https://fstasel.github.io/HGEngine/privacy-policy.html
- License:    See LICENSE (MIT)
