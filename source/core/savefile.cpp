// savefile.cpp - persistence orchestration over profile.cpp (the SaveData layer above).
// Included straight after profile.cpp, so it only allocates statics; the load sites:
//   game_init(): saveBoot() after the romfs assets, before startMap (index 0 = save slot 1).
//   ui.cpp: file select -> profileLoad(i)/profileSave/profileDelete for slots 1-3.
// Host plat_save_read/write (host/main_host.cpp): plain files under $CELESTE_SAVEDIR; the key detail
// is that test/movie runs leave CELESTE_SAVEDIR unset, so the harness never reads or writes profiles
// and the stored movie state is unaffected by this layer.
// 3DS plat_save_read/write (main_3ds.cpp): sdmc:/3ds/celeste3ds/save<N>.bin; the write is atomic
// (write to save<N>.bin.tmp, fsynced by the FAT driver on close, then rename) so a power loss can
// never leave a half-written save behind.
// Robustness: profile.cpp checks magic + exact size + version + a payload CRC on load; any mismatch
// falls back to a fresh default profile (parsing never crashes).
// Debouncing: frequent events (strawberry, death) only mark dirty; saveTickTelemetry() runs with the
// engine frame clock and flushes through profileSave every 2 s. Key events (heart, cassette, chapter
// complete, slot ops) save immediately. Every path additionally bails out under tas.active playback
// (3DS SELECT+Y benchmark, verify.sh movies, resync search), so simulated runs cannot touch device saves.
// Checkpoints (AreaModeStats.Checkpoints) persist in Profile::ckpt (checkpoints.cpp); a pending debounced save is flushed on HOME / sleep / exit.
// Still stubbed/P3: chapter 8/9+Farewell area
// tables (PROF_AREAS already covers the map indices), and the journal golden/hearts detail rows.
#include "game_internal.h"
void saveBoot() { profileLoad(0); } // load-on-boot (slot 1 = index 0); boots into the existing save or defaults
