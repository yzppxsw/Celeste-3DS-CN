// glider.cpp - Celeste/Glider.cs (Farewell): the gliding jellyfish. A Holdable Actor with Theo's 8x10 hitbox, so it shares TheoData (theo.cpp) and the player's carry code;
// the Holdable.SlowFall player physics live in game.cpp (normalUpdate / pickupRoutine / gliderBoost*), Glider specifics here.
// d.flags: bubble | tutorial << 1. Update order: Depth -5 (held: -1), i.e. after the player (updateNewEntity); Render is the "front" pass.
// Not ported: the Wiggler (only ever Start()ed, its Value is never read), BirdTutorialGui for tutorial = true (the "tutorial_carry" prompt), WaterInteraction ripples,
// Actor.OnSquish (TrySquishWiggle / RemoveSelf), StaticMover/solid riding (like Theo: no LiftSpeed from moving platforms), Input.Rumble.
#include "game_internal.h"

 // Monocle SineWave (Value, ValueOverTwo, Randomize, Reset = set(0))

bool gliderSlowFall() { return theoHeld >= 0 && theoHeld < (int)ents.size() && ents[(size_t)theoHeld].type == E_GLIDER; } // Holding != null && Holding.SlowFall
static GliderX &gliderOf(int i) { return *thd[(size_t)ents[(size_t)i].aux].gx; }

void gliderLoad(Ent &e) { // Glider(EntityData, offset): Hitbox(8, 10, -4, -10) at e.Position, Add(sprite "glider"), SineWave(0.3)
	TheoData t; t.px = (float)e.d.x; t.py = (float)e.d.y;
	t.gx = std::make_shared<GliderX>(); GliderX &g = *t.gx;
	g.bubble = e.d.flags & 1; g.tutorial = (e.d.flags >> 1) & 1; g.startX = t.px; g.startY = t.py;
	g.spr.create("glider"); g.sine.freq = 0.3f; g.sine.set(0.f);
	if (getenv("FWDBG")) fprintf(stderr, "glider load %d,%d sprite=%p\n", e.d.x, e.d.y, (void*)g.spr.data);
	e.w = e.h = 0; e.aux = (int)thd.size(); thd.push_back(t);
}

static const float GliderPlatformX = -12.f;
static float gliderPlatX(int n) { return GliderPlatformX + (float)n; }
static float gliderPlatY(int n) { return -5.f + roundf(sinf(sceneTime + (float)n * 0.2f) * 1.8f); } // PlatformAdd: Math.Round(Math.Sin(Scene.TimeActive + num * 0.2) * 1.8)
static PColor gliderPlatColor(int n) { return (n <= 1 || n >= 22) ? pcC_White * 0.4f : pcC_White * 0.8f; } // PlatformColor

void gliderOnPickup(int i) { // Glider.OnPickup
	TheoData &t = thd[(size_t)ents[(size_t)i].aux]; GliderX &g = *t.gx;
	if (g.bubble) for (int n = 0; n < 24; n++) pEmitCol(PS_MID, PT_Glider_P_Platform, t.px + gliderPlatX(n), t.py + gliderPlatY(n), gliderPlatColor(n));
	t.speed = v2(0, 0); g.highFrictionTimer = 0.5f; g.bubble = false; g.tutorial = false; // AllowPushing = false, AddTag(Persistent) (a held glider travels with the player: theoBeforeClear), wiggler.Start()
}
void gliderOnRelease(int i, V2 force) { // Glider.OnRelease
	TheoData &t = thd[(size_t)ents[(size_t)i].aux];
	if (force.x == 0) Audio::Play("event:/new_content/char/madeline/glider_drop", t.px, t.py);
	force.y *= 0.5f;
	if (force.x != 0 && force.y == 0) force.y = -0.4f;
	t.speed = force * 100.f;
}
void gliderOnCollideH(int i, int hit) { // Glider.OnCollideH: a DashSwitch is dashed, the glider bounces back
	TheoData &t = thd[(size_t)ents[(size_t)i].aux]; GliderX &g = *t.gx;
	if (hit >= 0 && ents[(size_t)hit].type == E_DASHSWITCH) dashSwitchDashed(ents[(size_t)hit], t.speed.x > 0 ? 1 : t.speed.x < 0 ? -1 : 0, 0);
	if (t.speed.x < 0) Audio::Play("event:/new_content/game/10_farewell/glider_wallbounce_left", t.px, t.py);
	else Audio::Play("event:/new_content/game/10_farewell/glider_wallbounce_right", t.px, t.py);
	t.speed.x *= -1.f;
	g.spr.scx = 0.8f; g.spr.scy = 1.2f;
}
void gliderOnCollideV(int i, int hit) { // Glider.OnCollideV
	(void)hit;
	TheoData &t = thd[(size_t)ents[(size_t)i].aux]; GliderX &g = *t.gx;
	if (fabsf(t.speed.y) > 8.f) { g.spr.scx = 1.2f; g.spr.scy = 0.8f; Audio::Play("event:/new_content/game/10_farewell/glider_land", t.px, t.py); }
	if (t.speed.y < 0) t.speed.y *= -0.5f; else t.speed.y = 0;
}

static bool gliderHitSpring(int i, Ent &sp) { // Glider.HitSpring(spring)
	TheoData &t = thd[(size_t)ents[(size_t)i].aux]; GliderX &g = *t.gx; (void)g;
	if (t.held) return false;
	auto towardsY = [&](float target, float maxAmount) { float cur = t.py + t.remY; theoMoveV(i, approach(cur, target, maxAmount) - cur, false); }; // MoveTowardsY = MoveToY(Approach(ExactPosition.Y, target, maxAmount))
	if (sp.type == E_SPRING && t.speed.y >= 0) { t.speed.x *= 0.5f; t.speed.y = -160.f; g.noGravityTimer = 0.15f; return true; }
	if (sp.type == E_SPRINGL && t.speed.x <= 0) { towardsY((float)sp.y + 5.f, 4.f); thd[(size_t)ents[(size_t)i].aux].speed = v2(160.f, -80.f); g.noGravityTimer = 0.1f; return true; } // WallLeft: spring.CenterY = Position.Y
	if (sp.type == E_SPRINGR && t.speed.x >= 0) { towardsY((float)sp.y + 5.f, 4.f); thd[(size_t)ents[(size_t)i].aux].speed = v2(-160.f, -80.f); g.noGravityTimer = 0.1f; return true; }
	return false;
}
static void gliderCheckColliders(int i) { // Holdable.CheckAgainstColliders: the HoldableColliders a glider reaches (Spring.OnHoldable, TouchSwitch.OnHoldable)
	for (size_t k = 0; k < ents.size(); k++) {
		Ent &o = ents[k];
		if (o.removed) continue;
		TheoData &t = thd[(size_t)ents[(size_t)i].aux];
		float l = t.px - 4, tp = t.py - 10, r = t.px + 4, b = t.py;
		if ((o.type == E_SPRING || o.type == E_SPRINGL || o.type == E_SPRINGR) && o.collidable) {
			float sl = (float)o.x - 8, st = (float)o.y - 6, sr = (float)o.x + 8, sb = (float)o.y; // Floor: Hitbox(16, 6, -8, -6)
			if (o.type == E_SPRINGL) { sl = (float)o.x; st = (float)o.y - 8; sr = (float)o.x + 6; sb = (float)o.y + 8; } // WallLeft: Hitbox(6, 16, 0, -8)
			if (o.type == E_SPRINGR) { sl = (float)o.x - 6; st = (float)o.y - 8; sr = (float)o.x; sb = (float)o.y + 8; } // WallRight: Hitbox(6, 16, -6, -8)
			if (ovf(l, tp, r, b, sl, st, sr, sb) && gliderHitSpring(i, o)) { // Spring.OnHoldable -> BounceAnimate
				Audio::Play("event:/game/general/spring", (float)o.x, (float)o.y); springBounceAnim(o);
				if (o.attached >= 0) ents[(size_t)o.attached].triggered = true; // staticMover.TriggerPlatform
			}
		} else if (o.type == E_TOUCHSWITCH) { // TouchSwitch HoldableCollider(Hitbox(20, 20, -10, -10))
			if (!o.flag && ovf(l, tp, r, b, (float)o.x - 10, (float)o.y - 10, (float)o.x + 10, (float)o.y + 10)) { o.flag = true; game_log("touch switch (glider) %d,%d", o.x, o.y); touchSwitchSfx(o); }
		}
	}
}

static void gliderPlayOpen(int i) { // Glider.PlayOpen
	TheoData &t = thd[(size_t)ents[(size_t)i].aux]; GliderX &g = *t.gx;
	if (g.spr.currentId != "fall" && g.spr.currentId != "fallLoop") {
		g.spr.play("fall"); g.spr.scx = 1.5f; g.spr.scy = 0.6f;
		float sr = sinf(g.spr.rot), cr = cosf(g.spr.rot); // (UnitY * -12).Rotate(sprite.Rotation)
		pEmitNDir(PS_MID, PT_Glider_P_Expand, 16, t.px + 12.f * sr, t.py - 5.f - 12.f * cr, 8.f, 3.f, -PC_PI / 2.f + g.spr.rot);
	}
}

void gliderUpdate(int i) {
	Ent &e = ents[(size_t)i]; TheoData &t = thd[(size_t)e.aux]; GliderX &g = *t.gx; Player &p = player;
	if (getenv("FWDBG") && frameCounter % 20 == 0) fprintf(stderr, "glider f%d pos %.1f,%.1f held=%d rm=%d removed=%d\n", frameCounter, t.px, t.py, (int)t.held, curRoom, (int)e.removed);
	bool held = t.held, holderGround = held && p.onGroundAt(p.x, p.y);
	e.fx = t.px; e.fy = t.py; // the BirdTutorialGui follows Entity.Position (birds.cpp reads the owner's fx / fy)
	if (g.tutorial && g.gui < 0) { g.gui = bnpGuiSpec(i, dialogClean("tutorial_carry"), bcV(bcStr(dialogClean("tutorial_hold")), bcBtn(2))); bgui[(size_t)g.gui].offY = 24.f; bgui[(size_t)g.gui].open = true; bnpGuiAdd(bgui[(size_t)g.gui]); } // Added: BirdTutorialGui(this, (0, -24), tutorial_carry, tutorial_hold, Grab), Open = true
	if (g.gui >= 0) bnpGuiUpdate(bgui[(size_t)g.gui]);
	if (sceneOnInterval(0.05f)) pEmitN(PS_MID, PT_Glider_P_Glow, 1, t.px, t.py - 5.f - 9.f, 10.f, 4.f); // base.Center + UnitY * -9
	float target = !held ? 0.f : (!holderGround ? clampedMap(p.spdX, -300.f, 300.f, PC_PI / 3.f, -PC_PI / 3.f) : clampedMap(p.spdX, -300.f, 300.f, 0.6981317f, -0.6981317f));
	g.spr.rot = approach(g.spr.rot, target, PC_PI * DT);
	g.fallSfx.ownX = t.px; g.fallSfx.ownY = t.py;
	if (held && !holderGround && (g.spr.currentId == "fall" || g.spr.currentId == "fallLoop")) {
		if (!g.fallSfx.Playing) { Audio::Play("event:/new_content/game/10_farewell/glider_engage", t.px, t.py); g.fallSfx.Play("event:/new_content/game/10_farewell/glider_movement"); }
		float vx = p.spdX * 0.5f, vy = p.spdY < 0 ? p.spdY * 2.f : p.spdY;
		g.fallSfx.Param("glider_speed", (sqrtf(vx * vx + vy * vy) - 0.f) / 120.f * 0.7f); // Calc.Map(length, 0, 120, 0, 0.7) (unclamped)
	} else g.fallSfx.Stop();
	// base.Update(): Actor.Update runs the components (sprite, Holdable timers, platformSine, the destroy Coroutine) first
	g.spr.update(DT);
	if (t.cannotHold > 0) t.cannotHold -= DT;
	if (t.gravT > 0) t.gravT -= DT;
	g.sine.update(); g.fallSfx.Update();
	t.liftX = t.liftY = 0;
	if (t.liftTimer > 0) { t.liftTimer -= DT; if (t.liftTimer <= 0) t.lastLiftX = t.lastLiftY = 0; }
	if (g.destroyStart) { g.destroyStart = false; Audio::Play("event:/new_content/game/10_farewell/glider_emancipate", t.px, t.py); g.spr.play("death"); g.destroyT = 1.f; } // DestroyAnimationRoutine
	else if (g.destroyT > 0.f) { g.destroyT -= DT; if (g.destroyT <= 0.f) g.removePending = true; }
	else if (g.removePending) { e.removed = true; e.collidable = false; return; }
	if (!g.destroyed) {
		for (const Ent &b : ents) { // SeekerBarrier: Collidable = true, CollideCheck, Collidable = false
			if (b.type != E_SEEKERBARRIER || b.removed) continue;
			if (!ovf(t.px - 4, t.py - 10, t.px + 4, t.py, (float)b.l(), (float)b.t(), (float)b.r(), (float)b.b())) continue;
			g.destroyed = true; e.collidable = false;
			if (t.held) { V2 sp2 = v2(p.spdX, p.spdY); playerDrop(); thd[(size_t)e.aux].speed = sp2 * 0.333f; }
			g.destroyStart = true;
			return;
		}
		if (t.held) g.prevLift = v2(0, 0);
		else if (!g.bubble) {
			if (g.highFrictionTimer > 0) g.highFrictionTimer -= DT;
			if (theoOnGroundAt(t.px, t.py)) {
				float tx2 = !theoOnGroundAt(t.px + 3.0f, t.py) ? 20.0f : (theoOnGroundAt(t.px - 3.0f, t.py) ? 0.0f : -20.0f);
				t.speed.x = approach(t.speed.x, tx2, 800.0f * DT);
				V2 lift = (t.liftX == 0 && t.liftY == 0) ? v2(t.lastLiftX, t.lastLiftY) : v2(t.liftX, t.liftY);
				if (lift.x == 0 && lift.y == 0 && (g.prevLift.x != 0 || g.prevLift.y != 0)) {
					t.speed = g.prevLift; g.prevLift = v2(0, 0);
					t.speed.y = fminf(t.speed.y * 0.6f, 0.0f);
					if (t.speed.x != 0 && t.speed.y == 0) t.speed.y = -60.0f;
					if (t.speed.y < 0) g.noGravityTimer = 0.15f;
				} else {
					g.prevLift = lift;
					if (lift.y < 0 && t.speed.y < 0) t.speed.y = 0;
				}
			} else if (t.gravT <= 0) { // Hold.ShouldHaveGravity
				float num2 = 200.f;
				if (t.speed.y >= -30.f) num2 *= 0.5f;
				float num3 = t.speed.y < 0 ? 40.f : (g.highFrictionTimer <= 0 ? 40.f : 10.f);
				t.speed.x = approach(t.speed.x, 0.f, num3 * DT);
				if (g.noGravityTimer > 0) g.noGravityTimer -= DT;
				else if (windY < 0) t.speed.y = approach(t.speed.y, 0.f, num2 * DT);
				else t.speed.y = approach(t.speed.y, 30.f, num2 * DT);
			}
			theoMoveH(i, thd[(size_t)e.aux].speed.x * DT, true);
			theoMoveV(i, thd[(size_t)e.aux].speed.y * DT, true);
			TheoData &u = thd[(size_t)e.aux];
			const Room &rm = map.rooms[curRoom];
			if (u.px - 4.f < (float)rm.left()) { u.px = (float)rm.left() + 4.f; gliderOnCollideH(i, -1); }
			else if (u.px + 4.f > (float)rm.right()) { u.px = (float)rm.right() - 4.f; gliderOnCollideH(i, -1); }
			if (u.py - 10.f < (float)rm.top()) { u.py = (float)rm.top() + 10.f; gliderOnCollideV(i, -1); }
			else if (u.py - 10.f > (float)(rm.bottom() + 16)) { e.removed = true; e.collidable = false; return; }
			gliderCheckColliders(i);
		} else { // bubble platform: Position = startPos + UnitY * platformSine.Value * 1
			t.px = g.startX; t.py = g.startY + g.sine.value * 1.f; t.remX = t.remY = 0;
		}
		TheoData &w = thd[(size_t)e.aux];
		float oneX = 1.f, oneY = 1.f;
		if (!w.held) {
			if (windY < 0) gliderPlayOpen(i); else g.spr.play("idle");
		} else if (p.spdY > 20.f || windY < 0) {
			if (sceneOnInterval(0.04f)) {
				if (windY < 0) pEmitN(PS_BG, PT_Glider_P_GlideUp, 1, w.px, w.py - 20.f, 6.f, 4.f);
				else pEmitN(PS_BG, PT_Glider_P_Glide, 1, w.px, w.py - 10.f, 6.f, 4.f);
			}
			gliderPlayOpen(i);
			if (input.moveY > 0) { oneX = 0.7f; oneY = 1.4f; } // Input.GliderMoveY
			else if (input.moveY < 0) { oneX = 1.2f; oneY = 0.8f; }
		} else g.spr.play("held");
		g.spr.scy = approach(g.spr.scy, oneY, DT * 2.f);
		g.spr.scx = approach(g.spr.scx, sgn(g.spr.scx) * oneX, DT * 2.f);
		if (g.gui >= 0) bgui[(size_t)g.gui].open = g.tutorial && !w.held && (theoOnGroundAt(w.px, w.py, 4) || g.bubble); // tutorialGui.Open = tutorial && !IsHeld && (OnGround(4) || bubble)
	} else { // destroyed: Position += Speed * dt
		t.px += t.speed.x * DT; t.py += t.speed.y * DT;
	}
}

void gliderDraw(const Ent &e, float cx, float cy, bool front) { // Glider.Render (Depth -5)
	if (!front || e.removed) return;
	const TheoData &t = thd[(size_t)e.aux]; GliderX &g = *t.gx;
	if (!g.destroyed) { // sprite.DrawSimpleOutline(): the sprite in black at (-1, 0) (0, -1) (1, 0) (0, 1)
		int sub = g.spr.curSub();
		if (sub >= 0 && g.spr.data) {
			const Sub &u = subs[(size_t)sub];
			float ox = g.spr.data->hasOrigin ? g.spr.data->ox : u.w * g.spr.data->jx, oy = g.spr.data->hasOrigin ? g.spr.data->oy : u.h * g.spr.data->jy;
			static const int off[4][2] = {{-1, 0}, {0, -1}, {1, 0}, {0, 1}};
			for (int k = 0; k < 4; k++) {
				float bx = floorf(t.px - cx) + (float)off[k][0], by = floorf(t.py - cy) + (float)off[k][1];
				if (g.spr.rot != 0) drawSubRot(sub, bx, by, ox, oy, g.spr.scx, g.spr.scy, g.spr.rot, 0x000000FFu); else drawSub(sub, bx, by, ox, oy, g.spr.scx, g.spr.scy, 0x000000FFu);
			}
		}
	}
	g.spr.render(floorf(t.px), floorf(t.py), cx, cy);
	if (g.bubble) for (int n = 0; n < 24; n++) { // Draw.Point(Position + PlatformAdd(i), PlatformColor(i))
		PColor c = gliderPlatColor(n);
		rect(floorf(t.px + gliderPlatX(n) - cx), floorf(t.py + gliderPlatY(n) - cy), 1.f, 1.f, 0xFFFFFF00u | (uint32_t)(c.a * 255.f + 0.5f));
	}
}

void gliderWindMove(float mx, float my) { // WindMover(WindMode): a free glider drifts with the wind (X at half strength)
	for (size_t i = 0; i < ents.size(); i++) {
		if (ents[i].type != E_GLIDER || ents[i].removed) continue;
		TheoData &t = thd[(size_t)ents[i].aux];
		if (t.held) continue;
		if (mx != 0) theoMoveH((int)i, mx * 0.5f, false);
		if (my != 0) theoMoveV((int)i, my, false);
	}
}

bool gliderPickupBoost() { // the end of Player.PickupCoroutine for a SlowFall holdable
	if (!gliderSlowFall()) return false;
	Player &p = player;
	if (p.gliderBoostTimer > 0 && p.gliderBoostY < 0) { p.gliderBoostTimer = 0; p.spdY = fminf(p.spdY, -240.f * fabsf(p.gliderBoostY)); }
	else if (p.spdY < 0) p.spdY = fminf(p.spdY, -105.f);
	if (p.onGround && input.moveY == 1) p.holdCannotDuck = true;
	return true;
}
