# HG Engine — Post-v1.0.0 TODO Backlog

Items below are tracked for implementation immediately after the fundamental clean-room v1.0.0 release of HG Engine is published:

1. **Bug Fix — Online Disconnect Auto-Save Player Count & Client Timeout Detection**
   - Latch `session_num_players` when starting or loading an online multiplayer match so that when a peer disconnects and the host auto-saves, the save file records the actual match player count (e.g. `2P`) rather than `1P` computed after `recalc_num_players()`.
   - Add TCP heartbeat / `last_rx_ms` keepalive timeout detection on both client and host so silent network interruptions reliably trigger disconnect handling on the client and return the client to the Online Multiplayer lobby.

2. **Feature — Alternative (Secondary) Gamepad Bindings**
   - Support an optional secondary gamepad binding per action (`pad_binds_alt[4][HG_BIND_COUNT]`, defaulting to unassigned / blank `-1` and persisted in `hg_config.cfg`), allowing players to assign e.g. Fire to two buttons or Move Forward to both Left Analog Up and D-Pad Up while still allowing the secondary slot to be left unassigned.

3. **Bug Fix — Initialize Character Follow Modes to OFF at Map Start**
   - Explicitly reset follow mode (`following` / follow flags) to OFF for all 4 characters whenever initializing or starting a new map.

4. **UI Fix — Online Multiplayer Lobby Column Header Alignment**
   - Adjust header X positions in `hg_net_gui_render` (`src/hg_net_gui.c`) so lobby table headers align accurately with the player slot columns rendered beneath them.
