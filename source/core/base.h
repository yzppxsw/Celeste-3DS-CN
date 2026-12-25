// base.h - declarations from game.cpp that other modules use.
#pragma once

#include "audio/sfx_names.h"
#include "audio/audio.h"
#include "core/base.h"
extern bool sessAudioSet;
extern AudioState sessAudio;
static const float RAW_DT = 0.0166667f;
extern bool lvRaining;
extern float DT , timeRate;
struct Assists { // Celeste.Assists (SaveData.Assists): stored with the file, 16 bytes, everything 0 / GameSpeed 10 = Assists.Default
	int16_t GameSpeed = 10; uint8_t DashMode = 0; // DashModes: 0 Normal, 1 Two, 2 Infinite
	uint8_t Invincible = 0, DashAssist = 0, InfiniteStamina = 0, MirrorMode = 0, ThreeSixtyDashing = 0, InvisibleMotion = 0, NoGrabbing = 0, LowFriction = 0, SuperDashing = 0, Hiccups = 0, PlayAsBadeline = 0, pad = 0;
};
Assists &assists();
bool levelInCutscene();
bool assistFreezeStep();
void assistSpeedTick();
void dashAssistUpdate();
void dashAssistRender(float cx, float cy);
void hiccupReseed();
float hiccupRange(float mn, float mx);
void assistModeChecks();
void assistSolidsUpdate();
void assistSolidOutlineRender(float cx, float cy);
void assistMenuOpen(bool variant);
void assistMenuMove(int d);
void assistMenuChange(int dir, bool confirm);
void assistMenuRender();
extern float timeRateB;
extern void (*deathActionFn)();
extern float deathActionDelay;
extern bool deathActionWaited;
static inline float approach(float v, float t, float m) { return v > t ? fmaxf(v - m, t) : fminf(v + m, t); }
static inline int sgn(float v) { return v > 0 ? 1 : (v < 0 ? -1 : 0); }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline int roundEven(float v) { return (int)nearbyintf(v); }
extern int frameCounter;
#include "core/coroutine.h"
#include "core/util.h"
#include "core/atlas.h"
#include "core/sprites.h"
#include "render/particles.h"
#include "core/map.h"
#include "core/entity.h"
#include "core/input.h"
#include "core/player.h"
#include "core/player_states.h"
#include "core/player_update.h"
#include "core/solids.h"
#include "core/tas.h"
#include "core/level.h"
#include "core/wind.h"
#include "core/profile.h"
#include "ui/pause.h"
#include "ui/ui.h"
#include "cutscenes/runtime.h"
#include "ui/hud.h"
#include "render/styleground.h"
#include "core/update.h"
#include "render/level_render.h"
#include "entities/heartdoor.h"
#include "entities/checkpoint.h"
#include "entities/sandwich.h"
#include "ui/talkui.h"
#include "entities/objects.h"
#include "core/assist.h"
#include "entities/lookout.h"
#include "entities/pico8_console.h"
#include "entities/spriteanim.h"
#include "entities/cassettecollect.h"
#include "ui/minitextbox.h"
#include "entities/whiteblock.h"
#include "render/styleground_snow.h"
#include "render/styleground_fx.h"
#include "entities/debris.h"
#include "cutscenes/npc.h"
#include "ui/levelenter.h"
#include "ui/assistoui.h"
#include "render/styleground_fw.h"
#include "entities/moonglitch.h"
#include "cutscenes/ch0_ch2.h"
#include "cutscenes/ch3_ch4.h"
#include "cutscenes/ch5.h"
#include "cutscenes/ch6.h"
#include "cutscenes/grannies.h"
#include "entities/gondola.h"
#include "entities/tentacles.h"
#include "entities/lightning.h"
#include "entities/rumble.h"
#include "cutscenes/breathing.h"
#include "cutscenes/ch4_gondola.h"
#include "render/fxlevel.h"
#include "render/lighting.h"
#include "render/bloom.h"
#include "render/distort.h"
#include "entities/flingbird.h"
#include "entities/breakerbox.h"
#include "entities/floaty.h"
#include "ui/reflfall.h"
#include "cutscenes/campfire.h"
#include "entities/starjump.h"
#include "entities/spinners.h"
#include "entities/seeds.h"
#include "render/animtiles.h"
#include "render/decalfx.h"
#include "render/mirror.h"
#include "entities/temple.h"
#include "audio/audio_level.h"
#include "entities/glider.h"
#include "entities/puffer.h"
#include "entities/mooncreature.h"
#include "entities/playback.h"
#include "entities/playbackghost.h"
#include "entities/wavedash.h"
#include "cutscenes/endings.h"
#include "cutscenes/credits_flight.h"
#include "cutscenes/farewell.h"
#include "entities/fakeheart.h"
#include "entities/heartgem.h"
#include "cutscenes/effects.h"
#include "core/game_api.h"
