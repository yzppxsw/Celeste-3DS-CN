// pico8.cpp - Celeste.Pico8.Emulator + Celeste.Pico8.Classic (the PICO-8 "Celeste Classic" cartridge of the Main Menu), translated from the decompile.
// The Emulator draws into a 128x128 render target through the PICO-8 API (rectfill, circfill, spr, map, print, pal, camera); here every call draws into a 128x128 palette-index buffer on the CPU
// (index 255 = transparent in the sprite sheet / font / logo, tools/pico8_assets.py -> romfs/pico8.bin), `pal(a, b)` is applied to the finished frame exactly like the original's read-back,
// and the buffer is written to a render target (plat_rt_write) and blitted 1:1 into the 320x180 game space at (96, 26), over the console background (ovr/pico8bg). The cartridge runs on every
// other 60 Hz update (30 fps), booting through the PICO-8 boot noise first, like Emulator.Update.
// Stats.Increment(PICO_BERRIES / PICO_COMPLETES / PICO_DEATHS) are the Stats counters of profile.cpp (save slot 12, stored when the Emulator ends); the journal stats page (OuiJournalGlobal, journal.cpp) shows them.
// Not ported: Achievements.Register(PICO8) (no platform for it), Input.Aim's analogue snapping (the digital pad gives the 8 directions).
#include "game_internal.h"
static const uint32_t P8_COL[16] = {0x000000, 0x1d2b53, 0x7e2553, 0x008751, 0xab5236, 0x5f574f, 0xc2c3c7, 0xfff1e8, 0xff004d, 0xffa300, 0xffec27, 0x00e436, 0x29adff, 0x83769c, 0xff77a8, 0xffccaa};
static const uint8_t P8_MASK[128] = { // Emulator.mask: the sprite flags (bit 0 solid, bit 1 background layer, bit 2 foreground, bit 4 ice ...)
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 4, 2, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 2, 0, 0,
	0, 0, 3, 3, 3, 3, 3, 3, 3, 3,
	4, 4, 4, 2, 2, 0, 0, 0, 3, 3,
	3, 3, 3, 3, 3, 3, 4, 4, 4, 2,
	2, 2, 2, 2, 0, 0, 19, 19, 19, 19,
	2, 2, 3, 2, 2, 2, 2, 2, 2, 2,
	0, 0, 19, 19, 19, 19, 2, 2, 4, 2,
	2, 2, 2, 2, 2, 2, 0, 0, 19, 19,
	19, 19, 0, 4, 4, 2, 2, 2, 2, 2,
	2, 2, 0, 0, 19, 19, 19, 19, 0, 0,
	0, 2, 2, 2, 2, 2, 2, 2};
P8Data p8d; static bool p8Tried = false;
bool p8Available() { // romfs/pico8.bin with the tile map (the map is read from Celeste.exe by the converter: without it Pico-8 is left out)
	if (p8Tried) return p8d.ok && p8d.hasMap;
	p8Tried = true;
	size_t n = 0; uint8_t *d = plat_load("pico8.bin", &n); if (!d) return false;
	std::vector<uint8_t> v(d, d + n); free(d);
	if (n < 17 || memcmp(v.data(), "PIC8", 4)) return false;
	p8d.hasMap = v[4] != 0; size_t o = 5; auto rd16 = [&](int &x) { x = v[o] | (v[o + 1] << 8); o += 2; };
	rd16(p8d.sw); rd16(p8d.sh); rd16(p8d.fw); rd16(p8d.fh); rd16(p8d.lw); rd16(p8d.lh);
	size_t a = (size_t)p8d.sw * p8d.sh, b = (size_t)p8d.fw * p8d.fh, c = (size_t)p8d.lw * p8d.lh;
	if (o + a + b + c + (p8d.hasMap ? 8192 : 0) > n) return false;
	p8d.sheet.assign(v.begin() + (long)o, v.begin() + (long)(o + a)); o += a;
	p8d.font.assign(v.begin() + (long)o, v.begin() + (long)(o + b)); o += b;
	p8d.logo.assign(v.begin() + (long)o, v.begin() + (long)(o + c)); o += c;
	if (p8d.hasMap) p8d.map.assign(v.begin() + (long)o, v.begin() + (long)(o + 8192));
	p8d.ok = true; return p8d.hasMap;
}

// ------------------------------------------------------------------ Emulator state + PICO-8 API
P8Emu p8e;
static float p8rnd(float max) { p8e.rng ^= p8e.rng << 13; p8e.rng ^= p8e.rng >> 17; p8e.rng ^= p8e.rng << 5; return (float)(p8e.rng & 0xFFFFFF) / 16777216.f * max; } // Calc.Random.NextFloat(max)
static int p8flr(float v) { return (int)floorf(v); }
static int p8sign(float v) { return v > 0.f ? 1 : v < 0.f ? -1 : 0; }
static float p8min(float a, float b) { return a < b ? a : b; }
static float p8max(float a, float b) { return a > b ? a : b; }
static float p8sin(float a) { return sinf((1.f - a) * (PC_PI * 2.f)); }
static float p8cos(float a) { return cosf((1.f - a) * (PC_PI * 2.f)); }
static float p8mod(float a, float b) { float n = fmodf(a, b); return n >= 0.f ? n : b + n; }
static int p8mget(int tx, int ty) { return p8d.map[(size_t)(tx + ty * 128)]; }
static bool p8fget(int tile, int flag) { return tile >= 0 && tile < 128 && (P8_MASK[tile] & (1 << flag)) != 0; }
static void p8camera() { p8e.offX = p8e.offY = 0; }
static void p8camera(float x, float y) { p8e.offX = (int)lroundf(x); p8e.offY = (int)lroundf(y); } // (int)Math.Round: banker's rounding of .5 cases is irrelevant for the shake values used
static void p8pal() { p8e.palOn = false; for (int i = 0; i < 16; i++) p8e.palmap[i] = (uint8_t)i; }
static void p8pal(int a, int b) { p8e.palOn = true; p8e.palmap[a & 15] = (uint8_t)b; }
static inline void p8px(int x, int y, uint8_t c) { x -= p8e.offX; y -= p8e.offY; if ((unsigned)x < 128u && (unsigned)y < 128u) p8e.buf[y * 128 + x] = c; }
static int p8cover(float v) { return (int)ceilf(v - 0.5f); } // first pixel whose centre lies at or after v (a rect drawn at a float position covers the pixels whose centres are inside it)
static void p8rect(float x, float y, float w, float h, uint8_t c) { // Draw.Rect into the buffer, camera applied
	int x0 = p8cover(x), x1 = p8cover(x + w), y0 = p8cover(y), y1 = p8cover(y + h);
	for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) p8px(i, j, c);
}
static void p8rectfill(float x, float y, float x2, float y2, float c) {
	float nx = p8min(x, x2), ny = p8min(y, y2), w = p8max(x, x2) - nx + 1.f, h = p8max(y, y2) - ny + 1.f; p8rect(nx, ny, w, h, (uint8_t)((int)c % 16));
}
static void p8circfill(float x, float y, float r, float c) {
	uint8_t col = (uint8_t)((int)c % 16);
	if (r <= 1.f) { p8rect(x - 1.f, y, 3.f, 1.f, col); p8rect(x, y - 1.f, 1.f, 3.f, col); }
	else if (r <= 2.f) { p8rect(x - 2.f, y - 1.f, 5.f, 3.f, col); p8rect(x - 1.f, y - 2.f, 3.f, 5.f, col); }
	else if (r <= 3.f) { p8rect(x - 3.f, y - 1.f, 7.f, 3.f, col); p8rect(x - 1.f, y - 3.f, 3.f, 7.f, col); p8rect(x - 2.f, y - 2.f, 5.f, 5.f, col); }
}
static void p8blit(const std::vector<uint8_t> &img, int iw, int sx, int sy, int w, int h, int dx, int dy, bool fx, bool fy, int recolor = -1) { // a w x h cell of an index image at (dx, dy)
	for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
		uint8_t c = img[(size_t)(sy + (fy ? h - 1 - j : j)) * (size_t)iw + (size_t)(sx + (fx ? w - 1 - i : i))];
		if (c == 255) continue;
		p8px(dx + i, dy + j, recolor >= 0 ? (uint8_t)recolor : c);
	}
}
static void p8spr(float sprite, float x, float y, int columns = 1, int rows = 1, bool flipX = false, bool flipY = false) { // sprites[(int)sprite + i + j * 16] at floor(x + i * 8)
	int tilesW = p8d.sw / 8, tilesH = p8d.sh / 8;
	for (int i = 0; i < columns; i++) for (int j = 0; j < rows; j++) {
		int idx = (int)sprite + i + j * 16; if (idx < 0 || idx >= tilesW * tilesH) continue;
		p8blit(p8d.sheet, p8d.sw, (idx % tilesW) * 8, (idx / tilesW) * 8, 8, 8, p8flr(x + (float)(i * 8)), p8flr(y + (float)(j * 8)), flipX, flipY);
	}
}
static void p8map(int mx, int my, int tx, int ty, int mw, int mh, int mask = 0) {
	int nspr = (p8d.sw / 8) * (p8d.sh / 8);
	for (int i = 0; i < mw; i++) for (int j = 0; j < mh; j++) {
		int b = p8d.map[(size_t)(i + mx + (j + my) * 128)];
		if (b < nspr && (mask == 0 || p8fget(b, mask))) p8spr((float)b, (float)(tx + i * 8), (float)(ty + j * 8)); // Draw at a whole-pixel position
	}
}
static void p8print(const char *str, float x, float y, float c) {
	static const char *fontMap = "abcdefghijklmnopqrstuvwxyz0123456789~!@#4%^&*()_+-=?:.";
	float num = x; int col = (int)c % 16;
	for (const char *p = str; *p; p++) {
		const char *f = strchr(fontMap, *p); int idx = (*p && f) ? (int)(f - fontMap) : -1;
		if (idx >= 0) { int per = p8d.fw / 4; p8blit(p8d.font, p8d.fw, (idx % per) * 4, (idx / per) * 6, 4, 6, p8cover(num), p8cover(y), false, false, col); }
		num += 4.f;
	}
}
static void p8music(int index, int, int) { // Emulator.music
	switch (index) {
	case -1: Audio::SetMusic(nullptr); break;
	case 0: Audio::SetMusic("event:/classic/pico8_mus_01"); break;
	case 10: Audio::SetMusic("event:/classic/pico8_mus_03"); break;
	case 20: Audio::SetMusic("event:/classic/pico8_mus_02"); break;
	case 30: Audio::SetMusic("event:/classic/sfx61"); break;
	case 40: Audio::SetMusic("event:/classic/pico8_mus_00"); break;
	}
}
static void p8sfx(int n) { char b[48]; snprintf(b, sizeof b, "event:/classic/sfx%d", n); Audio::Play(b); }
static bool p8btn(int index, const Input &in) {
	int mx = (in.right ? 1 : 0) - (in.left ? 1 : 0), my = (in.down ? 1 : 0) - (in.up ? 1 : 0);
	switch (index) { case 0: return mx < 0; case 1: return mx > 0; case 2: return my < 0; case 3: return my > 0; case 4: return in.jump || in.jump2; case 5: return in.dash || in.dash2; }
	return false;
}
Input p8in; // the input of the update being run (Emulator.btn reads Input directly)
static bool p8btn(int index) { return p8btn(index, p8in); }
static int p8dashX() { int mx = (p8in.right ? 1 : 0) - (p8in.left ? 1 : 0); return mx; } // Emulator.dashDirectionX: Sign(aimVector().X) for the digital pad
static int p8dashY() { int my = (p8in.down ? 1 : 0) - (p8in.up ? 1 : 0); return my; }

// ------------------------------------------------------------------ Classic.cs
enum { PK_OBJ, PK_player, PK_player_spawn, PK_spring, PK_balloon, PK_fall_floor, PK_smoke, PK_fruit, PK_fly_fruit, PK_lifeup, PK_fake_wall, PK_key, PK_chest, PK_platform, PK_message, PK_big_chest, PK_orb, PK_flag, PK_room_title };
struct P8Rect { int X, Y, Width, Height; };
struct P8Vec { float X = 0.f, Y = 0.f; };
struct P8Hair {
	struct Node { float x, y, size; } hair[5];
	P8Hair(float ox, float oy) { for (int i = 0; i <= 4; i++) hair[i] = {ox, oy, p8max(1.f, p8min(2.f, (float)(3 - i)))}; }
	void draw_hair(float ox, float oy, int facing, int djump);
};
struct P8Obj; struct P8Player; struct P8Spring; struct P8FallFloor;
struct P8Classic {
	int rx = 0, ry = 0; std::vector<std::shared_ptr<P8Obj>> objects;
	int freeze = 0, shake = 0; bool will_restart = false; int delay_restart = 0; std::set<int> got_fruit; bool has_dashed = false; int sfx_timer = 0; bool has_key = false, pause_player = false, flash_bg = false;
	int music_timer = 0; bool new_bg = false; int frames = 0, seconds = 0, minutes = 0, deaths = 0, max_djump = 1; bool start_game = false; int start_game_flash = 0, room_just_loaded = 0;
	struct Cloud { float x, y, spd, w; }; struct Particle { float x, y; int s; float spd, off; int c; }; struct DeadParticle { float x, y; int t; P8Vec spd; };
	std::vector<Cloud> clouds; std::vector<Particle> particles; std::vector<DeadParticle> dead_particles;
	static const int k_left = 0, k_right = 1, k_up = 2, k_down = 3, k_jump = 4, k_dash = 5;
	void Init(); void title_screen(); void begin_game(); int level_index() const { return rx % 8 + ry * 8; } bool is_title() const { return level_index() == 31; }
	void psfx(int n) { if (sfx_timer <= 0) p8sfx(n); }
	void draw_player(P8Obj &o, int djump);
	void break_spring(P8Spring &o); void break_fall_floor(P8FallFloor &o);
	template <class T> T *init_object(T *obj, float x, float y, int tile = -1); void destroy_object(P8Obj *o); void kill_player(P8Player &o); void restart_room(); void next_room(); void load_room(int x, int y);
	void Update(); void Draw(); void draw_time(int x, int y);
	float clamp(float v, float a, float b) { return p8max(a, p8min(b, v)); }
	float appr(float v, float target, float amount) { return !(v > target) ? p8min(v + amount, target) : p8max(v - amount, target); }
	bool maybe() { return p8rnd(1.f) < 0.5f; }
	bool solid_at(float x, float y, float w, float h) { return tile_flag_at(x, y, w, h, 0); } bool ice_at(float x, float y, float w, float h) { return tile_flag_at(x, y, w, h, 4); }
	bool tile_flag_at(float x, float y, float w, float h, int flag) {
		for (int i = (int)p8max(0.f, (float)p8flr(x / 8.f)); (float)i <= p8min(15.f, (x + w - 1.f) / 8.f); i++)
			for (int j = (int)p8max(0.f, (float)p8flr(y / 8.f)); (float)j <= p8min(15.f, (y + h - 1.f) / 8.f); j++) if (p8fget(tile_at(i, j), flag)) return true;
		return false;
	}
	int tile_at(int x, int y) { return p8mget(rx * 16 + x, ry * 16 + y); }
	bool spikes_at(float x, float y, int w, int h, float xspd, float yspd) {
		for (int i = (int)p8max(0.f, (float)p8flr(x / 8.f)); (float)i <= p8min(15.f, (x + (float)w - 1.f) / 8.f); i++)
			for (int j = (int)p8max(0.f, (float)p8flr(y / 8.f)); (float)j <= p8min(15.f, (y + (float)h - 1.f) / 8.f); j++) {
				int num = tile_at(i, j);
				if (num == 17 && (p8mod(y + (float)h - 1.f, 8.f) >= 6.f || y + (float)h == (float)(j * 8 + 8)) && yspd >= 0.f) return true;
				if (num == 27 && p8mod(y, 8.f) <= 2.f && yspd <= 0.f) return true;
				if (num == 43 && p8mod(x, 8.f) <= 2.f && xspd <= 0.f) return true;
				if (num == 59 && (fmodf(x + (float)w - 1.f, 8.f) >= 6.f || x + (float)w == (float)(i * 8 + 8)) && xspd >= 0.f) return true;
			}
		return false;
	}
};
static P8Classic *P8G = nullptr;
struct P8Obj {
	int kind = PK_OBJ; bool collideable = true, solids = true; float spr = 0.f; bool flipX = false, flipY = false; float x = 0.f, y = 0.f; P8Rect hitbox = {0, 0, 8, 8}; P8Vec spd, rem;
	virtual ~P8Obj() {}
	virtual void init() {} virtual void update() {}
	virtual void draw() { if (spr > 0.f) p8spr(spr, x, y, 1, 1, flipX, flipY); }
	P8Obj *collide(int k, int ox, int oy) { // collide<T>: exact type, not self, collideable, box overlap
		for (auto &o : P8G->objects) {
			if (o && o->kind == k && o.get() != this && o->collideable &&
				o->x + (float)o->hitbox.X + (float)o->hitbox.Width > x + (float)hitbox.X + (float)ox && o->y + (float)o->hitbox.Y + (float)o->hitbox.Height > y + (float)hitbox.Y + (float)oy &&
				o->x + (float)o->hitbox.X < x + (float)hitbox.X + (float)hitbox.Width + (float)ox && o->y + (float)o->hitbox.Y < y + (float)hitbox.Y + (float)hitbox.Height + (float)oy) return o.get();
		}
		return nullptr;
	}
	bool check(int k, int ox, int oy) { return collide(k, ox, oy) != nullptr; }
	bool is_solid(int ox, int oy) {
		if (oy > 0 && !check(PK_platform, ox, 0) && check(PK_platform, ox, oy)) return true;
		if (!P8G->solid_at(x + (float)hitbox.X + (float)ox, y + (float)hitbox.Y + (float)oy, (float)hitbox.Width, (float)hitbox.Height) && !check(PK_fall_floor, ox, oy)) return check(PK_fake_wall, ox, oy);
		return true;
	}
	bool is_ice(int ox, int oy) { return P8G->ice_at(x + (float)hitbox.X + (float)ox, y + (float)hitbox.Y + (float)oy, (float)hitbox.Width, (float)hitbox.Height); }
	void move(float ox, float oy) {
		int num = 0; rem.X += ox; num = p8flr(rem.X + 0.5f); rem.X -= (float)num; move_x(num, 0);
		rem.Y += oy; num = p8flr(rem.Y + 0.5f); rem.Y -= (float)num; move_y(num);
	}
	void move_x(int amount, int start) {
		if (solids) {
			int num = p8sign((float)amount);
			for (int i = start; (float)i <= fabsf((float)amount); i++) { if (!is_solid(num, 0)) { x += (float)num; continue; } spd.X = 0.f; rem.X = 0.f; break; }
		} else x += (float)amount;
	}
	void move_y(int amount) {
		if (solids) {
			int num = p8sign((float)amount);
			for (int i = 0; (float)i <= fabsf((float)amount); i++) { if (!is_solid(0, num)) { y += (float)num; continue; } spd.Y = 0.f; rem.Y = 0.f; break; }
		} else y += (float)amount;
	}
};
template <class T> T *P8Classic::init_object(T *obj, float x, float y, int tile) {
	objects.push_back(std::shared_ptr<P8Obj>(obj)); if (tile >= 0) obj->spr = (float)tile;
	obj->x = (float)(int)x; obj->y = (float)(int)y; obj->init(); return obj;
}
void P8Classic::destroy_object(P8Obj *o) { for (auto &s : objects) if (s.get() == o) { s = nullptr; break; } }
void P8Hair::draw_hair(float ox, float oy, int facing, int djump) {
	int num = djump == 2 ? 7 + p8flr((float)(P8G->frames / 3 % 2)) * 4 : djump == 1 ? 8 : 12;
	float vx = ox + 4.f - (float)(facing * 2), vy = oy + (float)(p8btn(P8Classic::k_down) ? 4 : 3);
	for (Node &n : hair) {
		n.x += (vx - n.x) / 1.5f; n.y += (vy + 0.5f - n.y) / 1.5f; p8circfill(n.x, n.y, n.size, (float)num); vx = n.x; vy = n.y;
	}
}
struct P8Smoke : P8Obj {
	P8Smoke() { kind = PK_smoke; }
	void init() override { spr = 29.f; spd.Y = -0.1f; spd.X = 0.3f + p8rnd(0.2f); x += -1.f + p8rnd(2.f); y += -1.f + p8rnd(2.f); flipX = P8G->maybe(); flipY = P8G->maybe(); solids = false; }
	void update() override { spr += 0.2f; if (spr >= 32.f) P8G->destroy_object(this); }
};
struct P8Player : P8Obj {
	bool p_jump = false, p_dash = false; int grace = 0, jbuffer = 0, djump = 0, dash_time = 0, dash_effect_time = 0; P8Vec dash_target, dash_accel; float spr_off = 0.f; bool was_on_ground = false; std::shared_ptr<P8Hair> hair;
	P8Player() { kind = PK_player; }
	void init() override { spr = 1.f; djump = P8G->max_djump; hitbox = {1, 3, 6, 5}; }
	void update() override {
		if (P8G->pause_player) return;
		int num = p8btn(P8G->k_right) ? 1 : (p8btn(P8G->k_left) ? -1 : 0);
		if (P8G->spikes_at(x + (float)hitbox.X, y + (float)hitbox.Y, hitbox.Width, hitbox.Height, spd.X, spd.Y)) P8G->kill_player(*this);
		if (y > 128.f) P8G->kill_player(*this);
		bool flag = is_solid(0, 1), flag2 = is_ice(0, 1);
		if (flag && !was_on_ground) P8G->init_object(new P8Smoke(), x, y + 4.f);
		bool num2 = p8btn(P8G->k_jump) && !p_jump; p_jump = p8btn(P8G->k_jump);
		if (num2) jbuffer = 4; else if (jbuffer > 0) jbuffer--;
		bool flag3 = p8btn(P8G->k_dash) && !p_dash; p_dash = p8btn(P8G->k_dash);
		if (flag) { grace = 6; if (djump < P8G->max_djump) { P8G->psfx(54); djump = P8G->max_djump; } } else if (grace > 0) grace--;
		dash_effect_time--;
		if (dash_time > 0) {
			P8G->init_object(new P8Smoke(), x, y); dash_time--;
			spd.X = P8G->appr(spd.X, dash_target.X, dash_accel.X); spd.Y = P8G->appr(spd.Y, dash_target.Y, dash_accel.Y);
		} else {
			int num3 = 1; float amount = 0.6f, amount2 = 0.15f;
			if (!flag) amount = 0.4f; else if (flag2) { amount = 0.05f; if (num == (!flipX ? 1 : -1)) amount = 0.05f; }
			if (fabsf(spd.X) > (float)num3) spd.X = P8G->appr(spd.X, (float)p8sign(spd.X) * (float)num3, amount2); else spd.X = P8G->appr(spd.X, (float)(num * num3), amount);
			if (spd.X != 0.f) flipX = spd.X < 0.f;
			float target = 2.f, num4 = 0.21f;
			if (fabsf(spd.Y) <= 0.15f) num4 *= 0.5f;
			if (num != 0 && is_solid(num, 0) && !is_ice(num, 0)) { target = 0.4f; if (p8rnd(10.f) < 2.f) P8G->init_object(new P8Smoke(), x + (float)(num * 6), y); }
			if (!flag) spd.Y = P8G->appr(spd.Y, target, num4);
			if (jbuffer > 0) {
				if (grace > 0) { P8G->psfx(1); jbuffer = 0; grace = 0; spd.Y = -2.f; P8G->init_object(new P8Smoke(), x, y + 4.f); }
				else {
					int num5 = is_solid(-3, 0) ? -1 : (is_solid(3, 0) ? 1 : 0);
					if (num5 != 0) {
						P8G->psfx(2); jbuffer = 0; spd.Y = -2.f; spd.X = (float)(-num5 * (num3 + 1));
						if (!is_ice(num5 * 3, 0)) P8G->init_object(new P8Smoke(), x + (float)(num5 * 6), y);
					}
				}
			}
			int num6 = 5; float num7 = (float)num6 * 0.70710677f;
			if (djump > 0 && flag3) {
				P8G->init_object(new P8Smoke(), x, y); djump--; dash_time = 4; P8G->has_dashed = true; dash_effect_time = 10;
				int num8 = p8dashX(), num9 = p8dashY();
				if (num8 != 0 && num9 != 0) { spd.X = (float)num8 * num7; spd.Y = (float)num9 * num7; }
				else if (num8 != 0) { spd.X = (float)(num8 * num6); spd.Y = 0.f; }
				else if (num9 != 0) { spd.X = 0.f; spd.Y = (float)(num9 * num6); }
				else { spd.X = !flipX ? 1.f : -1.f; spd.Y = 0.f; }
				P8G->psfx(3); P8G->freeze = 2; P8G->shake = 6;
				dash_target.X = (float)(2 * p8sign(spd.X)); dash_target.Y = (float)(2 * p8sign(spd.Y)); dash_accel.X = 1.5f; dash_accel.Y = 1.5f;
				if (spd.Y < 0.f) dash_target.Y *= 0.75f;
				if (spd.Y != 0.f) dash_accel.X *= 0.70710677f;
				if (spd.X != 0.f) dash_accel.Y *= 0.70710677f;
			} else if (flag3 && djump <= 0) { P8G->psfx(9); P8G->init_object(new P8Smoke(), x, y); }
		}
		spr_off += 0.25f;
		if (!flag) spr = is_solid(num, 0) ? 5.f : 3.f;
		else if (p8btn(P8G->k_down)) spr = 6.f;
		else if (p8btn(P8G->k_up)) spr = 7.f;
		else if (spd.X == 0.f || (!p8btn(P8G->k_left) && !p8btn(P8G->k_right))) spr = 1.f;
		else spr = 1.f + fmodf(spr_off, 4.f);
		if (y < -4.f && P8G->level_index() < 30) P8G->next_room();
		was_on_ground = flag;
	}
	void draw() override {
		if (x < -1.f || x > 121.f) { x = P8G->clamp(x, -1.f, 121.f); spd.X = 0.f; }
		hair->draw_hair(x, y, !flipX ? 1 : -1, djump); P8G->draw_player(*this, djump);
	}
};
struct P8Spawn : P8Obj {
	P8Vec target; int state = 0, delay = 0; std::shared_ptr<P8Hair> hair;
	P8Spawn() { kind = PK_player_spawn; }
	void init() override { spr = 3.f; target.X = x; target.Y = y; y = 128.f; spd.Y = -4.f; state = 0; delay = 0; solids = false; hair = std::make_shared<P8Hair>(x, y); p8sfx(4); }
	void update() override {
		if (state == 0) { if (y < target.Y + 16.f) { state = 1; delay = 3; } }
		else if (state == 1) {
			spd.Y += 0.5f;
			if (spd.Y > 0.f && delay > 0) { spd.Y = 0.f; delay--; }
			if (spd.Y > 0.f && y > target.Y) { y = target.Y; spd = P8Vec(); state = 2; delay = 5; P8G->shake = 5; P8G->init_object(new P8Smoke(), x, y + 4.f); p8sfx(5); }
		} else if (state == 2) {
			delay--; spr = 6.f;
			if (delay < 0) { std::shared_ptr<P8Hair> h = hair; float px = x, py = y; P8G->destroy_object(this); P8G->init_object(new P8Player(), px, py)->hair = h; }
		}
	}
	void draw() override { hair->draw_hair(x, y, 1, P8G->max_djump); P8G->draw_player(*this, P8G->max_djump); }
};
struct P8FallFloor : P8Obj {
	int state = 0; bool solid = true; int delay = 0;
	P8FallFloor() { kind = PK_fall_floor; }
	void update() override {
		if (state == 0) { if (check(PK_player, 0, -1) || check(PK_player, -1, 0) || check(PK_player, 1, 0)) P8G->break_fall_floor(*this); }
		else if (state == 1) { delay--; if (delay <= 0) { state = 2; delay = 60; collideable = false; } }
		else if (state == 2) { delay--; if (delay <= 0 && !check(PK_player, 0, 0)) { P8G->psfx(7); state = 0; collideable = true; P8G->init_object(new P8Smoke(), x, y); } }
	}
	void draw() override { if (state != 2) { if (state != 1) p8spr(23.f, x, y); else p8spr((float)(23 + (15 - delay) / 5), x, y); } }
};
struct P8Spring : P8Obj {
	int hide_in = 0, hide_for = 0, delay = 0;
	P8Spring() { kind = PK_spring; }
	void update() override {
		if (hide_for > 0) { hide_for--; if (hide_for <= 0) { spr = 18.f; delay = 0; } }
		else if (spr == 18.f) {
			P8Player *pl = (P8Player *)collide(PK_player, 0, 0);
			if (pl && pl->spd.Y >= 0.f) {
				spr = 19.f; pl->y = y - 4.f; pl->spd.X *= 0.2f; pl->spd.Y = -3.f; pl->djump = P8G->max_djump; delay = 10; P8G->init_object(new P8Smoke(), x, y);
				P8FallFloor *ff = (P8FallFloor *)collide(PK_fall_floor, 0, 1); if (ff) P8G->break_fall_floor(*ff);
				P8G->psfx(8);
			}
		} else if (delay > 0) { delay--; if (delay <= 0) spr = 18.f; }
		if (hide_in > 0) { hide_in--; if (hide_in <= 0) { hide_for = 60; spr = 0.f; } }
	}
};
void P8Classic::break_spring(P8Spring &o) { o.hide_in = 15; }
void P8Classic::break_fall_floor(P8FallFloor &o) {
	if (o.state == 0) {
		psfx(15); o.state = 1; o.delay = 15; init_object(new P8Smoke(), o.x, o.y);
		P8Spring *sp = (P8Spring *)o.collide(PK_spring, 0, -1); if (sp) break_spring(*sp);
	}
}
struct P8Balloon : P8Obj {
	float offset = 0.f, start = 0.f, timer = 0.f;
	P8Balloon() { kind = PK_balloon; }
	void init() override { offset = p8rnd(1.f); start = y; hitbox = {-1, -1, 10, 10}; }
	void update() override {
		if (spr == 22.f) {
			offset += 0.01f; y = start + p8sin(offset) * 2.f;
			P8Player *pl = (P8Player *)collide(PK_player, 0, 0);
			if (pl && pl->djump < P8G->max_djump) { P8G->psfx(6); P8G->init_object(new P8Smoke(), x, y); pl->djump = P8G->max_djump; spr = 0.f; timer = 60.f; }
		} else if (timer > 0.f) timer -= 1.f;
		else { P8G->psfx(7); P8G->init_object(new P8Smoke(), x, y); spr = 22.f; }
	}
	void draw() override { if (spr == 22.f) { p8spr(13.f + fmodf(offset * 8.f, 3.f), x, y + 6.f); p8spr(spr, x, y); } }
};
struct P8Lifeup : P8Obj {
	int duration = 0; float flash = 0.f;
	P8Lifeup() { kind = PK_lifeup; }
	void init() override { spd.Y = -0.25f; duration = 30; x -= 2.f; y -= 4.f; flash = 0.f; solids = false; }
	void update() override { duration--; if (duration <= 0) P8G->destroy_object(this); }
	void draw() override { flash += 0.5f; p8print("1000", x - 2.f, y, 7.f + fmodf(flash, 2.f)); }
};
struct P8Fruit : P8Obj {
	float start = 0.f, off = 0.f;
	P8Fruit() { kind = PK_fruit; }
	void init() override { spr = 26.f; start = y; off = 0.f; }
	void update() override {
		P8Player *pl = (P8Player *)collide(PK_player, 0, 0);
		if (pl) { pl->djump = P8G->max_djump; P8G->sfx_timer = 20; p8sfx(13); P8G->got_fruit.insert(1 + P8G->level_index()); P8G->init_object(new P8Lifeup(), x, y); P8G->destroy_object(this); statsIncrement(STAT_PICO_BERRIES); } // Stats.Increment(PICO_BERRIES)
		off += 1.f; y = start + p8sin(off / 40.f) * 2.5f;
	}
};
struct P8FlyFruit : P8Obj {
	float start = 0.f; bool fly = false; float step = 0.5f, sfx_delay = 8.f;
	P8FlyFruit() { kind = PK_fly_fruit; }
	void init() override { start = y; solids = false; }
	void update() override {
		if (fly) {
			if (sfx_delay > 0.f) { sfx_delay -= 1.f; if (sfx_delay <= 0.f) { P8G->sfx_timer = 20; p8sfx(14); } }
			spd.Y = P8G->appr(spd.Y, -3.5f, 0.25f); if (y < -16.f) P8G->destroy_object(this);
		} else { if (P8G->has_dashed) fly = true; step += 0.05f; spd.Y = p8sin(step) * 0.5f; }
		P8Player *pl = (P8Player *)collide(PK_player, 0, 0);
		if (pl) { pl->djump = P8G->max_djump; P8G->sfx_timer = 20; p8sfx(13); P8G->got_fruit.insert(1 + P8G->level_index()); P8G->init_object(new P8Lifeup(), x, y); P8G->destroy_object(this); statsIncrement(STAT_PICO_BERRIES); }
	}
	void draw() override {
		float num = 0.f;
		if (!fly) { if (p8sin(step) < 0.f) num = 1.f + p8max(0.f, (float)p8sign(y - start)); } else num = fmodf(num + 0.25f, 3.f);
		p8spr(45.f + num, x - 6.f, y - 2.f, 1, 1, true); p8spr(spr, x, y); p8spr(45.f + num, x + 6.f, y - 2.f);
	}
};
struct P8FakeWall : P8Obj {
	P8FakeWall() { kind = PK_fake_wall; }
	void update() override {
		hitbox = {-1, -1, 18, 18};
		P8Player *pl = (P8Player *)collide(PK_player, 0, 0);
		if (pl && pl->dash_effect_time > 0) {
			pl->spd.X = (float)(-p8sign(pl->spd.X)) * 1.5f; pl->spd.Y = -1.5f; pl->dash_time = -1; P8G->sfx_timer = 20; p8sfx(16); P8G->destroy_object(this);
			P8G->init_object(new P8Smoke(), x, y); P8G->init_object(new P8Smoke(), x + 8.f, y); P8G->init_object(new P8Smoke(), x, y + 8.f); P8G->init_object(new P8Smoke(), x + 8.f, y + 8.f); P8G->init_object(new P8Fruit(), x + 4.f, y + 4.f);
		}
		hitbox = {0, 0, 16, 16};
	}
	void draw() override { p8spr(64.f, x, y); p8spr(65.f, x + 8.f, y); p8spr(80.f, x, y + 8.f); p8spr(81.f, x + 8.f, y + 8.f); }
};
struct P8Key : P8Obj {
	P8Key() { kind = PK_key; }
	void update() override {
		int num = p8flr(spr); spr = 9.f + (p8sin((float)P8G->frames / 30.f) + 0.5f) * 1.f; int num2 = p8flr(spr);
		if (num2 == 10 && num2 != num) flipX = !flipX;
		if (check(PK_player, 0, 0)) { p8sfx(23); P8G->sfx_timer = 20; P8G->destroy_object(this); P8G->has_key = true; }
	}
};
struct P8Chest : P8Obj {
	float start = 0.f, timer = 0.f;
	P8Chest() { kind = PK_chest; }
	void init() override { x -= 4.f; start = x; timer = 20.f; }
	void update() override {
		if (P8G->has_key) {
			timer -= 1.f; x = start - 1.f + p8rnd(3.f);
			if (timer <= 0.f) { P8G->sfx_timer = 20; p8sfx(16); P8G->init_object(new P8Fruit(), x, y - 4.f); P8G->destroy_object(this); }
		}
	}
};
struct P8Platform : P8Obj {
	float dir = 0.f, last = 0.f;
	P8Platform() { kind = PK_platform; }
	void init() override { x -= 4.f; solids = false; hitbox.Width = 16; last = x; }
	void update() override {
		spd.X = dir * 0.65f;
		if (x < -16.f) x = 128.f;
		if (x > 128.f) x = -16.f;
		if (!check(PK_player, 0, 0)) { P8Obj *pl = collide(PK_player, 0, -1); if (pl) pl->move_x((int)(x - last), 1); }
		last = x;
	}
	void draw() override { p8spr(11.f, x, y - 1.f); p8spr(12.f, x + 8.f, y - 1.f); }
};
struct P8Message : P8Obj {
	float last = 0.f, index = 0.f;
	P8Message() { kind = PK_message; }
	void draw() override {
		static const char *text = "-- celeste mountain --#this memorial to those# perished on the climb"; const int len = (int)strlen(text);
		if (check(PK_player, 4, 0)) {
			if (index < (float)len) { index += 0.5f; if (index >= last + 1.f) { last += 1.f; p8sfx(35); } }
			float vx = 8.f, vy = 96.f;
			for (int i = 0; (float)i < index; i++) {
				if (text[i] != '#') { p8rectfill(vx - 2.f, vy - 2.f, vx + 7.f, vy + 6.f, 7.f); char s[2] = {text[i], 0}; p8print(s, vx, vy, 0.f); vx += 5.f; }
				else { vx = 8.f; vy += 7.f; }
			}
		} else { index = 0.f; last = 0.f; }
	}
};
struct P8Orb : P8Obj {
	P8Orb() { kind = PK_orb; }
	void init() override { spd.Y = -4.f; solids = false; }
	void draw() override {
		spd.Y = P8G->appr(spd.Y, 0.f, 0.5f);
		P8Player *pl = (P8Player *)collide(PK_player, 0, 0);
		if (spd.Y == 0.f && pl) { P8G->music_timer = 45; p8sfx(51); P8G->freeze = 10; P8G->shake = 10; P8G->destroy_object(this); P8G->max_djump = 2; pl->djump = 2; } // the original keeps drawing this frame
		p8spr(102.f, x, y); float num = (float)P8G->frames / 30.f;
		for (int i = 0; i <= 7; i++) p8circfill(x + 4.f + p8cos(num + (float)i / 8.f) * 8.f, y + 4.f + p8sin(num + (float)i / 8.f) * 8.f, 1.f, 7.f);
	}
};
struct P8BigChest : P8Obj {
	struct Part { float x, y, h, spd; }; int state = 0; float timer = 0.f; std::vector<Part> particles;
	P8BigChest() { kind = PK_big_chest; }
	void init() override { hitbox.Width = 16; }
	void draw() override {
		if (state == 0) {
			P8Player *pl = (P8Player *)collide(PK_player, 0, 8);
			if (pl && pl->is_solid(0, 1)) {
				p8music(-1, 500, 7); p8sfx(37); P8G->pause_player = true; pl->spd.X = 0.f; pl->spd.Y = 0.f; state = 1;
				P8G->init_object(new P8Smoke(), x, y); P8G->init_object(new P8Smoke(), x + 8.f, y); timer = 60.f; particles.clear();
			}
			p8spr(96.f, x, y); p8spr(97.f, x + 8.f, y);
		} else if (state == 1) {
			timer -= 1.f; P8G->shake = 5; P8G->flash_bg = true;
			if (timer <= 45.f && particles.size() < 50) particles.push_back({1.f + p8rnd(14.f), 0.f, 32.f + p8rnd(32.f), 8.f + p8rnd(8.f)});
			if (timer < 0.f) { state = 2; particles.clear(); P8G->flash_bg = false; P8G->new_bg = true; P8G->init_object(new P8Orb(), x + 4.f, y + 4.f); P8G->pause_player = false; }
			for (Part &p : particles) { p.y += p.spd; p8rectfill(x + p.x, y + 8.f - p.y, x + p.x, p8min(y + 8.f - p.y + p.h, y + 8.f), 7.f); }
		}
		p8spr(112.f, x, y + 8.f); p8spr(113.f, x + 8.f, y + 8.f);
	}
};
struct P8Flag : P8Obj {
	float score = 0.f; bool show = false;
	P8Flag() { kind = PK_flag; }
	void init() override { x += 5.f; score = (float)P8G->got_fruit.size(); statsIncrement(STAT_PICO_COMPLETES); } // Stats.Increment(PICO_COMPLETES); Achievements.Register(PICO8): no platform
	void draw() override {
		spr = 118.f + fmodf((float)P8G->frames / 5.f, 3.f); p8spr(spr, x, y);
		if (show) {
			char b[48]; p8rectfill(32.f, 2.f, 96.f, 31.f, 0.f); p8spr(26.f, 55.f, 6.f);
			snprintf(b, sizeof b, "x%d", (int)score); p8print(b, 64.f, 9.f, 7.f); P8G->draw_time(49, 16);
			snprintf(b, sizeof b, "deaths:%d", P8G->deaths); p8print(b, 48.f, 24.f, 7.f);
		} else if (check(PK_player, 0, 0)) { p8sfx(55); P8G->sfx_timer = 30; show = true; }
	}
};
struct P8RoomTitle : P8Obj {
	float delay = 5.f;
	P8RoomTitle() { kind = PK_room_title; }
	void draw() override {
		delay -= 1.f;
		if (delay < -30.f) P8G->destroy_object(this);
		else if (delay < 0.f) {
			p8rectfill(24.f, 58.f, 104.f, 70.f, 0.f);
			if (P8G->rx == 3 && P8G->ry == 1) p8print("old site", 48.f, 62.f, 7.f);
			else if (P8G->level_index() == 30) p8print("summit", 52.f, 62.f, 7.f);
			else { int num = (1 + P8G->level_index()) * 100; char b[16]; snprintf(b, sizeof b, "%dm", num); p8print(b, (float)(52 + (num < 1000 ? 2 : 0)), 62.f, 7.f); }
			P8G->draw_time(4, 4);
		}
	}
};
void P8Classic::draw_player(P8Obj &o, int djump) {
	int num = 0; if (djump == 2) num = p8flr((float)(frames / 3 % 2)) != 0 ? 144 : 160; else if (djump == 0) num = 128;
	p8spr(o.spr + (float)num, o.x, o.y, 1, 1, o.flipX, o.flipY);
}
void P8Classic::kill_player(P8Player &o) {
	sfx_timer = 12; p8sfx(0); deaths++; shake = 10; float ox = o.x, oy = o.y; destroy_object(&o); statsIncrement(STAT_PICO_DEATHS); dead_particles.clear(); // Stats.Increment(PICO_DEATHS)
	for (int i = 0; i <= 7; i++) { float num = (float)i / 8.f; DeadParticle d; d.x = ox + 4.f; d.y = oy + 4.f; d.t = 10; d.spd.X = p8cos(num) * 3.f; d.spd.Y = p8sin(num + 0.5f) * 3.f; dead_particles.push_back(d); }
	restart_room();
}
void P8Classic::restart_room() { will_restart = true; delay_restart = 15; }
void P8Classic::next_room() {
	if (rx == 2 && ry == 1) p8music(30, 500, 7); else if (rx == 3 && ry == 1) p8music(20, 500, 7); else if (rx == 4 && ry == 2) p8music(30, 500, 7); else if (rx == 5 && ry == 3) p8music(30, 500, 7);
	if (rx == 7) load_room(0, ry + 1); else load_room(rx + 1, ry);
}
void P8Classic::load_room(int x, int y) {
	room_just_loaded = 1; has_dashed = false; has_key = false;
	for (auto &o : objects) o = nullptr;
	rx = x; ry = y;
	for (int j = 0; j <= 15; j++) for (int k = 0; k <= 15; k++) {
		int num = p8mget(rx * 16 + j, ry * 16 + k);
		if (num == 11) { init_object(new P8Platform(), (float)(j * 8), (float)(k * 8))->dir = -1.f; continue; }
		if (num == 12) { init_object(new P8Platform(), (float)(j * 8), (float)(k * 8))->dir = 1.f; continue; }
		P8Obj *co = nullptr;
		switch (num) {
		case 1: co = new P8Spawn(); break; case 18: co = new P8Spring(); break; case 22: co = new P8Balloon(); break; case 23: co = new P8FallFloor(); break;
		case 86: co = new P8Message(); break; case 96: co = new P8BigChest(); break; case 118: co = new P8Flag(); break;
		default:
			if (!got_fruit.count(1 + level_index())) switch (num) { case 26: co = new P8Fruit(); break; case 28: co = new P8FlyFruit(); break; case 64: co = new P8FakeWall(); break; case 8: co = new P8Key(); break; case 20: co = new P8Chest(); break; }
			break;
		}
		if (co) init_object(co, (float)(j * 8), (float)(k * 8), num);
	}
	if (!is_title()) init_object(new P8RoomTitle(), 0.f, 0.f);
}
void P8Classic::Init() {
	rx = ry = 0; objects.clear(); freeze = 0; will_restart = false; delay_restart = 0; got_fruit.clear(); has_dashed = false; sfx_timer = 0; has_key = false; pause_player = false; flash_bg = false; music_timer = 0; new_bg = false;
	room_just_loaded = 0; frames = seconds = minutes = deaths = 0; max_djump = 1; start_game = false; start_game_flash = 0; shake = 0;
	clouds.clear(); for (int i = 0; i <= 16; i++) { Cloud c; c.x = p8rnd(128.f); c.y = p8rnd(128.f); c.spd = 1.f + p8rnd(4.f); c.w = 32.f + p8rnd(32.f); clouds.push_back(c); }
	particles.clear(); for (int j = 0; j <= 32; j++) { Particle p; p.x = p8rnd(128.f); p.y = p8rnd(128.f); p.s = p8flr(p8rnd(5.f) / 4.f); p.spd = 0.25f + p8rnd(5.f); p.off = p8rnd(1.f); p.c = 6 + p8flr(0.5f + p8rnd(1.f)); particles.push_back(p); }
	dead_particles.clear(); title_screen();
}
void P8Classic::title_screen() { got_fruit.clear(); frames = 0; deaths = 0; max_djump = 1; start_game = false; start_game_flash = 0; p8music(40, 0, 7); load_room(7, 3); }
void P8Classic::begin_game() { frames = 0; seconds = 0; minutes = 0; music_timer = 0; start_game = false; p8music(0, 0, 7); load_room(0, 0); }
void P8Classic::draw_time(int x, int y) {
	int num = seconds, num2 = minutes % 60, num3 = p8flr((float)(minutes / 60)); char b[32];
	p8rectfill((float)x, (float)y, (float)(x + 32), (float)(y + 6), 0.f);
	snprintf(b, sizeof b, "%s%d:%s%d:%s%d", num3 < 10 ? "0" : "", num3, num2 < 10 ? "0" : "", num2, num < 10 ? "0" : "", num);
	p8print(b, (float)(x + 1), (float)(y + 1), 7.f);
}
void P8Classic::Update() {
	frames = (frames + 1) % 30;
	if (frames == 0 && level_index() < 30) { seconds = (seconds + 1) % 60; if (seconds == 0) minutes++; }
	if (music_timer > 0) { music_timer--; if (music_timer <= 0) p8music(10, 0, 7); }
	if (sfx_timer > 0) sfx_timer--;
	if (freeze > 0) { freeze--; return; }
	if (shake > 0 && settings.ScreenShake != 0) {
		shake--; p8camera();
		if (shake > 0) { if (settings.ScreenShake == 2) p8camera(-2.f + p8rnd(5.f), -2.f + p8rnd(5.f)); else p8camera(-1.f + p8rnd(3.f), -1.f + p8rnd(3.f)); }
	}
	if (will_restart && delay_restart > 0) { delay_restart--; if (delay_restart <= 0) { will_restart = true; load_room(rx, ry); } }
	room_just_loaded = 0; int num = 0;
	while (num != -1) {
		int i = num; num = -1;
		for (; i < (int)objects.size(); i++) {
			std::shared_ptr<P8Obj> o = objects[(size_t)i];
			if (o) { o->move(o->spd.X, o->spd.Y); o->update(); if (room_just_loaded) { room_just_loaded = 0; num = i; break; } }
		}
		objects.erase(std::remove(objects.begin(), objects.end(), nullptr), objects.end());
	}
	if (!is_title()) return;
	if (!start_game && (p8btn(k_jump) || p8btn(k_dash))) { p8music(-1, 0, 0); start_game_flash = 50; start_game = true; p8sfx(38); }
	if (start_game) { start_game_flash--; if (start_game_flash <= -30) begin_game(); }
}
void P8Classic::Draw() {
	p8pal();
	if (start_game) {
		int num = 10;
		if (start_game_flash <= 10) num = start_game_flash > 5 ? 2 : (start_game_flash > 0 ? 1 : 0); else if (frames % 10 < 5) num = 7;
		if (num < 10) { p8pal(6, num); p8pal(12, num); p8pal(13, num); p8pal(5, num); p8pal(1, num); p8pal(7, num); }
	}
	int num2 = 0; if (flash_bg) num2 = frames / 5; else if (new_bg) num2 = 2;
	p8rectfill(0.f, 0.f, 128.f, 128.f, (float)num2);
	if (!is_title()) for (Cloud &c : clouds) {
		c.x += c.spd; p8rectfill(c.x, c.y, c.x + c.w, c.y + 4.f + (1.f - c.w / 64.f) * 12.f, !new_bg ? 1.f : 14.f);
		if (c.x > 128.f) { c.x = 0.f - c.w; c.y = p8rnd(120.f); }
	}
	p8map(rx * 16, ry * 16, 0, 0, 16, 16, 2);
	for (size_t i = 0; i < objects.size(); i++) { std::shared_ptr<P8Obj> o = objects[i]; if (o && (o->kind == PK_platform || o->kind == PK_big_chest)) o->draw(); }
	p8map(rx * 16, ry * 16, is_title() ? -4 : 0, 0, 16, 16, 1);
	for (size_t j = 0; j < objects.size(); j++) { std::shared_ptr<P8Obj> o = objects[j]; if (o && !(o->kind == PK_platform || o->kind == PK_big_chest)) o->draw(); }
	p8map(rx * 16, ry * 16, 0, 0, 16, 16, 3);
	for (Particle &p : particles) {
		p.x += p.spd; p.y += p8sin(p.off); p.off += p8min(0.05f, p.spd / 32.f); p8rectfill(p.x, p.y, p.x + (float)p.s, p.y + (float)p.s, (float)p.c);
		if (p.x > 132.f) { p.x = -4.f; p.y = p8rnd(128.f); }
	}
	for (int n = (int)dead_particles.size() - 1; n >= 0; n--) {
		DeadParticle d = dead_particles[(size_t)n]; d.x += d.spd.X; d.y += d.spd.Y; d.t--; dead_particles[(size_t)n] = d;
		if (d.t <= 0) dead_particles.erase(dead_particles.begin() + n);
		p8rectfill(d.x - (float)(d.t / 5), d.y - (float)(d.t / 5), d.x + (float)(d.t / 5), d.y + (float)(d.t / 5), (float)(14 + d.t % 2));
	}
	p8rectfill(-5.f, -5.f, -1.f, 133.f, 0.f); p8rectfill(-5.f, -5.f, 133.f, -1.f, 0.f); p8rectfill(-5.f, 128.f, 133.f, 133.f, 0.f); p8rectfill(128.f, -5.f, 133.f, 133.f, 0.f);
	if (is_title()) p8print("press button", 42.f, 96.f, 5.f);
	if (level_index() != 30) return;
	P8Obj *pl = nullptr; for (auto &o : objects) if (o && o->kind == PK_player) { pl = o.get(); break; }
	if (pl) { float num4 = p8min(24.f, 40.f - fabsf(pl->x + 4.f - 64.f)); p8rectfill(0.f, 0.f, num4, 128.f, 0.f); p8rectfill(128.f - num4, 0.f, 128.f, 128.f, 0.f); }
}

// ------------------------------------------------------------------ Emulator scene (Emulator.Begin / Update / Render / CreatePauseMenu / End)
static GuiTex p8bgTex;
static TextMenu *p8menu = nullptr;
static void p8Upload() {
	const bool mirror = prof.assists.MirrorMode != 0; // Emulator.Render: SpriteEffects.FlipHorizontally under MirrorMode (the flip is applied to the uploaded frame)
	for (int i = 0; i < 128 * 128; i++) p8e.rgba[mirror ? (i & ~127) + 127 - (i & 127) : i] = (P8_COL[p8e.buf[i] & 15] << 8) | 0xFFu;
	if (p8e.rt >= 0) plat_rt_write_flipped(p8e.rt, p8e.rgba);
#ifdef P8DUMP
	{ FILE *f = fopen("/tmp/p8frame.ppm", "wb"); if (f) { fprintf(f, "P6 128 128 255\n"); for (int i = 0; i < 128 * 128; i++) { uint32_t c = p8e.rgba[i]; fputc(c >> 24, f); fputc((c >> 16) & 255, f); fputc((c >> 8) & 255, f); } fclose(f); } }
#endif
}
static void p8ResetScreen() { // ResetScreen: the buffer black
	memset(p8e.buf, 0, sizeof p8e.buf); p8Upload();
}
static void p8SetWipe(bool wipeIn, int action) { // FadeWipe; `action` runs once it completed (1 restart, 2 quit)
	delete p8e.wipe; p8e.wipe = new FadeWipe(wipeIn, [action]() { p8e.exitState = action; });
}
void p8Begin() { // Emulator ctor + Begin
	if (!p8Available()) return;
	statsLoad(); p8e.game = nullptr; p8e.gameFrame = 0; p8e.gameActive = true; p8e.leaving = false; p8e.skipFrame = true; p8e.gameDelay = 0.f; p8e.pauseOpen = false; p8e.pauseFade = 0.f; p8e.exitState = 0;
	p8e.offX = p8e.offY = 0; p8pal(); p8e.rng = 0x9E3779B9u ^ (uint32_t)(uiTime * 1000.f);
	if (p8e.rt < 0) p8e.rt = plat_rt_create(128, 128);
	p8bgTex.load("ovr/pico8bg", 0, 0);
	p8ResetScreen();
	Audio::SetMusic(nullptr); Audio::SetAmbience(nullptr);
	p8SetWipe(true, 0);
	p8e.bgSfx = Audio::Play("event:/env/amb/03_pico8_closeup");
	p8e.active = true; uiMode = UI_PICO8; uiHires = false;
}
 // pico8_console.cpp
static void p8End() { // Emulator.End (Stats.Store): stop the sfx and the ambience, drop the pause snapshot, then the Overworld (OverworldLoader(Titlescreen) -> the main menu)
	statsStore();
	Audio::BusStopAll("bus:/gameplay_sfx"); Audio::SetPauseGameplaySfx(false); Audio::PauseSnapshotEnd(); if (p8e.bgSfx) Audio::Stop(p8e.bgSfx); p8e.bgSfx = nullptr;
	delete p8e.game; p8e.game = nullptr; delete p8e.wipe; p8e.wipe = nullptr; delete p8menu; p8menu = nullptr;
	if (p8e.rt >= 0) { plat_rt_free(p8e.rt); p8e.rt = -1; }
	p8e.active = false;
	if (p8e.fromLevel) { p8LevelReturn(); return; }
	overworldBegin(SM_RETURN_FROM_PICO8, false);
}
static void p8ClosePause() { // menu.OnCancel / OnESC / OnPause
	Audio::SetPauseGameplaySfx(false); Audio::PauseSnapshotEnd(); p8e.gameDelay = 0.1f; p8e.pauseOpen = false; p8e.gameActive = true;
}
static void p8CreatePause() { // CreatePauseMenu
	Audio::Play("event:/ui/game/pause", 0.f, 0.f); Audio::SetPauseGameplaySfx(true); Audio::PauseSnapshotBegin();
	delete p8menu; p8menu = new TextMenu();
	auto label = [](const char *key, const char *def) { std::string s = dialogClean(key); return s.empty() ? std::string(def) : s; };
	p8menu->Add((new TextMenu::Button(label("pico8_pause_continue", "Continue")))->Pressed([]() { if (p8menu->OnCancel) p8menu->OnCancel(); }));
	p8menu->Add((new TextMenu::Button(label("pico8_pause_restart", "Restart")))->Pressed([]() {
		p8e.pauseOpen = false; p8music(-1, 0, 0); p8SetWipe(false, 1);
	}));
	p8menu->Add((new TextMenu::Button(label("pico8_pause_quit", "Quit")))->Pressed([]() {
		p8e.leaving = true; p8e.gameActive = false; p8e.pauseOpen = false; p8music(-1, 0, 0); p8SetWipe(false, 2);
	}));
	p8menu->OnCancel = p8menu->OnESC = p8menu->OnPause = []() { p8ClosePause(); };
	p8e.gameActive = false; p8e.pauseOpen = true;
}
static void p8Frame() { // one 30 Hz step of Emulator.Update (after the skipFrame / delay gates)
	P8Emu &E = p8e;
	if (!E.game) { // booting: the PICO-8 boot noise
		E.gameFrame++; int num = E.gameFrame - 20;
		if (num == 1) { for (int i = 0; i < 128; i++) for (int j = 2; j < 128; j += 8) E.buf[j + i * 128] = (uint8_t)((int)p8rnd(4.f) + i / 32); p8Upload(); }
		if (num == 4) { for (int k = 0; k < 128; k += 2) for (int l = 0; l < 128; l += 4) E.buf[l + k * 128] = (uint8_t)(6 + (((l + k) / 8) & 7)); p8Upload(); }
		if (num == 7) { for (int m = 0; m < 128; m += 3) for (int n = 2; n < 128; n += 4) E.buf[n + m * 128] = (uint8_t)(10 + (int)p8rnd(4.f)); p8Upload(); }
		if (num == 9) { for (int a = 0; a < 128; a++) for (int b = 1; b < 127; b += 2) E.buf[b + a * 128] = E.buf[b + 1 + a * 128]; p8Upload(); }
		if (num == 12) { for (int a = 0; a < 128; a++) if ((a & 3) > 0) for (int b = 0; b < 128; b++) E.buf[b + a * 128] = 0; p8Upload(); }
		if (num == 15) { memset(E.buf, 0, sizeof E.buf); p8Upload(); }
		if (num == 30) Audio::Play("event:/classic/pico8_boot");
		if (num == 30 || num == 35 || num == 40) {
			memset(E.buf, 0, sizeof E.buf); p8camera(); p8pal();
			p8blit(p8d.logo, p8d.lw, 0, 0, p8d.lw, p8d.lh, 1, 1, false, false);
			if (num >= 35) p8print("pico-8 0.1.9B", 1.f, 18.f, 6.f);
			if (num >= 40) { p8print("(c) 2014-16 lexaloffle games llp", 1.f, 24.f, 6.f); p8print("booting cartridge..", 1.f, 36.f, 6.f); }
			p8Upload();
		}
		if (num == 90) { E.gameFrame = 0; E.game = new P8Classic(); P8G = E.game; E.game->Init(); }
		return;
	}
	E.gameFrame++; P8G = E.game; E.game->Update();
	if (E.game->freeze > 0) return;
	memset(E.buf, 0, sizeof E.buf); E.game->Draw();
	if (E.palOn) for (int i = 0; i < 128 * 128; i++) E.buf[i] = E.palmap[E.buf[i] & 15];
	p8Upload();
}
void p8Update(const Input &in) { // Emulator.Update (60 Hz call, the cartridge runs every other call)
	P8Emu &E = p8e; p8in = in;
	bool a = in.jump || in.jump2, b = in.dash || in.dash2, st = in.start;
	bool aN = a && !E.prevA, bN = b && !E.prevB, uN = in.up && !E.prevU, dN = in.down && !E.prevD, startN = st && !E.prevStart;
	E.prevA = a; E.prevB = b; E.prevU = in.up; E.prevD = in.down; E.prevStart = st;
	if (E.wipe) { E.wipe->update(); if (E.wipe->removed) { delete E.wipe; E.wipe = nullptr; } }
	if (E.exitState) { // a FadeWipe(out) completed
		int act = E.exitState; E.exitState = 0;
		if (act == 1) { // restart: reset the screen and boot again
			Audio::BusStopAll("bus:/gameplay_sfx"); Audio::SetPauseGameplaySfx(false); Audio::PauseSnapshotEnd(); p8ResetScreen();
			delete E.game; E.game = nullptr; P8G = nullptr; E.gameFrame = 0; E.gameActive = true; p8SetWipe(true, 0);
		} else if (act == 2) { p8End(); return; }
	}
	if (E.pauseOpen && p8menu) {
		uiHires = true;
		owIn = {aN, bN, uN, dN, false, false, false, uN, dN, startN, a, 0.f, 0.f};
		p8menu->update(); uiHires = false;
	} else if (!E.leaving && startN) p8CreatePause();
	E.pauseFade = approach(E.pauseFade, E.pauseOpen ? 0.75f : 0.f, RAW_DT * 6.f);
	E.skipFrame = !E.skipFrame;
	if (E.skipFrame) return;
	E.gameDelay -= RAW_DT * 2.f; // Engine.DeltaTime of the 30 Hz cartridge step
	if (!E.gameActive || E.gameDelay > 0.f) return;
	p8Frame();
}
void p8Render() { // Emulator.Render: the console background, the 128x128 screen at (576, 156) scaled 6, the pause fade + menu, the FadeWipe
	if (p8e.fromLevel) { // a level is behind it: its own resident copy of consoleBG, drawn in game space (the Overworld pages are not loaded)
		plat_ui(false); rect(0, 0, VIEW_W, VIEW_H, 0x000000FF);
		static int bgs = -2; if (bgs == -2) bgs = findSub("pico8/consolebg");
		if (bgs >= 0) drawSub(bgs, 0.f, 0.f, 0.f, 0.f);
		plat_stereo_layer(STEREO_SCENERY);
		if (p8e.rt >= 0) plat_rt_blit(p8e.rt, RT_BLIT_OVER, 96.f, 26.f, 128.f, 128.f);
		plat_ui(true); uiHires = true;
	} else {
	plat_ui(true); uiHires = true;
	rect(0, 0, UI_W, UI_H, 0x000000FF);
	guiDraw(p8bgTex, 0.f, 0.f, 0.f, 0.f, 1.f, 1.f); // ovr/pico8bg is packed at 400x225 (320x180 * 1.25)
	plat_stereo_layer(STEREO_SCENERY);
	if (p8e.rt >= 0) plat_rt_blit(p8e.rt, RT_BLIT_OVER, 120.f, 32.5f, 160.f, 160.f);
	}
	if (p8e.pauseOpen || p8e.pauseFade > 0.f) {
		rect(0, 0, UI_W, UI_H, (uint32_t)(p8e.pauseFade * 255.f + 0.5f));
		if (p8menu && p8e.pauseOpen) p8menu->render();
	}
	if (p8e.wipe) p8e.wipe->renderFit();
	uiHires = false; plat_ui(false);
}
void OuiMainMenu::onPico8() { // MainMenu: menu_pico8 -> Audio.Play("event:/ui/main/whoosh_large_in"), Overworld.EnteringPico8 = true, FadeWipe, Engine.Scene = new Emulator(...)
	if (!p8Available()) return;
	ow->EnteringPico8 = true; ow->newWipe(false, []() { p8Begin(); });
}
