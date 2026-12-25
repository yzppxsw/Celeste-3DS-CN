// saveio.h - the crash-safe file layer under plat_save_read / plat_save_write (shared by the 3DS platform layer and the host harness).
//
// One logical save = <path>, with two side files:
//   <path>.tmp  the new contents, written completely and closed BEFORE anything else is touched
//   <path>.bak  the previous contents (kept after every successful write: a copy of the last save that was good)
//
// Write order: write+flush+close .tmp (every result checked, then the file is read back and compared byte for byte: UserIO.Save loads the written backup before it copies it
// over the save) -> remove .bak -> rename path -> .bak -> rename .tmp -> path.
// FAT cannot rename over an existing file, so the old file is moved aside instead of removed: at every instant at least one complete copy exists
// (path, or .bak + a complete .tmp). A power loss, crash or SD pull in the window leaves path missing; saveio_heal (run before every read and write) recovers it:
//   path missing, .tmp and .bak present -> the .tmp is complete (it is only ever left behind in that window): promote it;
//   path missing, .bak only             -> promote the .bak (the new file never made it);
//   path missing, .tmp only             -> a first save that was cut short: the .tmp is discarded (there is nothing older to fall back to). The one case this loses is a first
//                                          save that was complete but whose final rename never ran: a window of one rename, against a far longer window while the .tmp is
//                                          still being written; promoting a torn .tmp would turn a never-saved slot into a corrupted one.
// Every function returns the real result of the I/O; a failed write leaves the previous save in place and returns false (the caller shows FileErrorOverlay).
#pragma once
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/stat.h>

static inline bool saveio_exists(const std::string &p, long *size = nullptr) {
	struct stat st; if (stat(p.c_str(), &st) != 0) return false;
	if (size) *size = (long)st.st_size;
	return true;
}
static inline void saveio_heal(const std::string &path) {
	if (saveio_exists(path)) return;
	std::string tmp = path + ".tmp", bak = path + ".bak";
	bool hasTmp = saveio_exists(tmp), hasBak = saveio_exists(bak);
	if (hasTmp && hasBak && rename(tmp.c_str(), path.c_str()) == 0) return;
	if (hasTmp && !hasBak) remove(tmp.c_str());
	if (hasBak && !saveio_exists(path)) rename(bak.c_str(), path.c_str());
}
// returns the file contents (malloc), or nullptr when there is none / it is empty / it cannot be read; *size is only set when non-null
static inline uint8_t *saveio_read(const std::string &path, size_t *size) {
	saveio_heal(path);
	FILE *f = fopen(path.c_str(), "rb");
	if (!f) return nullptr;
	uint8_t *d = nullptr; long n = -1;
	if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0) {
		d = (uint8_t *)malloc((size_t)n);
		if (d && fread(d, 1, (size_t)n, f) != (size_t)n) { free(d); d = nullptr; }
	}
	fclose(f);
	if (d) *size = (size_t)n;
	return d;
}
static inline bool saveio_write(const std::string &path, const void *data, size_t size) {
	std::string tmp = path + ".tmp", bak = path + ".bak";
	if (!size) { // delete: the side files go first, so a cut-short delete can never bring the old save back from .bak
		remove(tmp.c_str()); remove(bak.c_str()); remove(path.c_str());
		return !saveio_exists(path) && !saveio_exists(bak);
	}
	saveio_heal(path);
	FILE *f = fopen(tmp.c_str(), "wb");
	if (!f) return false;
	bool ok = fwrite(data, 1, size, f) == size;
	if (fflush(f) != 0) ok = false;
	if (fclose(f) != 0) ok = false;
	if (ok) { // UserIO.Save: if (Load<T>(path, backup: true) != null) File.Copy(...): the file on the card must give back exactly the bytes that were written
		FILE *r = fopen(tmp.c_str(), "rb"); ok = r != nullptr;
		if (r) {
			uint8_t buf[2048]; size_t off = 0, k;
			while (ok && (k = fread(buf, 1, sizeof buf, r)) > 0) { if (off + k > size || memcmp(buf, (const uint8_t *)data + off, k) != 0) ok = false; off += k; }
			if (ferror(r) || off != size) ok = false;
			fclose(r);
		}
	}
	if (!ok) { remove(tmp.c_str()); return false; }
	if (saveio_exists(path)) {
		remove(bak.c_str());
		if (rename(path.c_str(), bak.c_str()) != 0) { remove(tmp.c_str()); return false; } // the old save is untouched
		if (rename(tmp.c_str(), path.c_str()) != 0) { rename(bak.c_str(), path.c_str()); remove(tmp.c_str()); return false; }
		return true;
	}
	if (rename(tmp.c_str(), path.c_str()) != 0) { remove(tmp.c_str()); return false; }
	return true;
}
// A save that fails the load checks is moved to <path>.bad and the previous save (.bak) to <path>.bak.bad: both are kept (no later save writes them, the game never deletes them).
// Used when the player deletes a damaged slot (UserIO.Delete removes only Saves/, the copy in Backups/ stays). The .bak goes first: a cut-short quarantine then leaves the damaged
// file in place, never a lone .bak that saveio_heal would bring back as the slot.
static inline bool saveio_quarantine(const std::string &path) {
	saveio_heal(path);
	std::string bak = path + ".bak", bad = path + ".bad", bakBad = path + ".bak.bad";
	bool ok = true;
	if (saveio_exists(bak)) { remove(bakBad.c_str()); if (rename(bak.c_str(), bakBad.c_str()) != 0) ok = false; }
	if (ok && saveio_exists(path)) { remove(bad.c_str()); if (rename(path.c_str(), bad.c_str()) != 0) ok = false; }
	return ok;
}
