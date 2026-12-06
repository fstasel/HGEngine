# HG Engine — Post-v1.0.0 TODO Backlog

All items below have been implemented and verified:

1. [x] **Bug Fix — Online Disconnect Auto-Save Player Count & Client Timeout Detection**
   - Latch `session_num_players` when starting or loading an online multiplayer match so that when a peer disconnects and the host auto-saves, the save file records the actual match player count (e.g. `2P`) rather than `1P` computed after `recalc_num_players()`.
   - Add TCP heartbeat (`HG_NMSG_PING`, 1500 ms interval) and `last_rx_ms` keepalive timeout detection (8000 ms timeout) on both client and host so silent network interruptions reliably trigger disconnect handling on the client and return the client to the Online Multiplayer lobby.

2. [x] **Feature — Alternative (Secondary) Gamepad Bindings**
   - Support an optional secondary gamepad binding per action (`pad_binds_alt[4][HG_BIND_COUNT]`, defaulting to D-Pad directions paired with Left Analog Stick directions and `-1` unassigned for remaining actions, persisted as `gbind_alt_` in `hg_config.cfg`), allowing simultaneous D-Pad and Left Analog movement as well as customizable alternate slots.

3. [x] **Bug Fix — Initialize Character Follow Modes to OFF at Map Start**
   - Explicitly reset follow mode (`in_team = 0`, `leader1 = 0`) for all 4 characters whenever initializing, restarting, resetting, or advancing maps (including Campaign carryover).

4. [x] **UI Fix — Online Multiplayer Lobby Column Header Alignment**
   - Render lobby table columns (`LOBBY`, `NAME`, `ROLE`, `STATUS`) at explicit fixed X pixel coordinates in `hg_net_gui_render` (`src/hg_net_gui.c`) so headers and player rows align vertically across all proportional fonts and languages.
