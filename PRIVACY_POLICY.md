# Privacy Policy for HG Engine

**Effective Date:** December 1, 2026  
**Developer / Maintainer:** Demoteam (`fstasel`)  
**Package Identifier:** `com.demoteam.hgengine`  
**Contact / Source Repository:** https://github.com/fstasel/HGEngine

## 1. Overview

HG Engine is a free, open-source, clean-room cross-platform game engine port for the 1993 Amiga game *Hired Guns*, built in C11 and SDL2. **HG Engine contains NO copyrighted third-party game assets**; all *Hired Guns* data files (CD32 ISO, WHDLoad LHA/ZIP, or AmigaDOS ADF floppy images) must be supplied directly by the user from their own legally obtained copy.

We respect your privacy. HG Engine operates completely offline by default and **does not collect, store, track, sell, or transmit any personal data**.

## 2. Information Collection and Use

HG Engine **does NOT collect or transmit**:
- Personal identifiers (name, email address, phone number, account IDs)
- Device identifiers, advertising IDs (AAID/IDFA), or hardware fingerprints
- Usage analytics, telemetry, crash reports, or behavioral tracking
- Location data (GPS, Wi-Fi, IP geolocation)
- Contacts, photos, or background file listings

## 3. Local File Import & Storage Access

To load game data archives or folders provided by the user:
- **Android**: HG Engine uses Android's built-in **Storage Access Framework (SAF)** system document picker (`ACTION_OPEN_DOCUMENT`). Only the specific file(s) or archive(s) explicitly selected by the user are copied temporarily to app cache, processed into app-private storage (`getFilesDir()/imported_assets`), and kept strictly on-device. HG Engine requests **zero** storage permissions (`READ_EXTERNAL_STORAGE` / `MANAGE_EXTERNAL_STORAGE`).
- **Desktop (Linux / Windows / macOS)**: Files dropped onto the window or selected via the built-in browser are read locally from disk into `imported_assets/`. No paths or file contents leave your machine.
- Local settings (`hg_config.cfg`) and game save slots (`save_slot*.bin`) remain strictly on your device.

## 4. Network & Multiplayer Permissions

On Android and Desktop, HG Engine supports optional peer-to-peer **LAN / Direct-IP Online Multiplayer** (`UDP port 19930` / LAN discovery `19931` by default):
- Network sockets are opened **only** when the user explicitly selects **Online Multiplayer -> Host or Join**.
- When hosting or joining, your IP address is shared directly only with the peer(s) you connect to. No central matchmaking server, lobby directory, or cloud relay is used or operated by Demoteam.
- On Android, `INTERNET` and `VIBRATE` are the only permissions requested (used strictly for user-initiated Direct-IP LAN multiplayer and local gamepad haptic feedback).

## 5. Third-Party Services & Children's Privacy

- HG Engine includes **zero** advertising SDKs, third-party analytics libraries, social logins, or in-app purchases.
- Because HG Engine collects no personal information from anyone, it complies with COPPA and GDPR requirements regarding children and minors.

## 6. Changes to This Policy

Updates to this Privacy Policy will be published alongside new engine releases at https://fstasel.github.io/HGEngine/privacy-policy.html and in `PRIVACY_POLICY.md`.
