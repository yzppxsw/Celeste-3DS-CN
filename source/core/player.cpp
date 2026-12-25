// player.cpp - the Player: animations, the Player struct and its state machine.
// (Split out of game.cpp; ported from the decompiled Celeste 1.4.0.0 like the rest.)
// ------------------------------------------------------------------ player animation
#include "game_internal.h"
const AnimDef animDefs[A_COUNT] = {
	{"idle", 0, -1, 0.1f, true},     {"lookUp", 2, 7, 0.1f, false},  {"runFast", 0, -1, 0.05f, true},
	{"push", 0, -1, 0.1f, true},     {"dash", 0, -1, 0.09f, true},   {"jumpSlow", 0, 1, 0.1f, true},
	{"jumpSlow", 2, 3, 0.1f, false}, {"jumpFast", 0, 1, 0.1f, true}, {"jumpFast", 2, 3, 0.1f, false},
	{"duck", 0, 0, 0, true},         {"climb", 0, 5, 0.04f, true},   {"climb", 0, 0, 0, true},
	{"flip", 8, 8, 0, true},         {"tired", 0, -1, 0.18f, true},  {"starFly", 0, -1, 0.08f, true},
};
PathFrames *animPath[A_COUNT];
PathFrames *animPathBD[A_COUNT]; bool plBd = false, plBdPending = false, plBdNext = false; // PlayerSprite.Mode == MadelineAsBadeline (Assists.PlayAsBadeline: the "bd/<path>" frames, tools/convert.py); ResetSpriteNextFrame(mode) pending
PathFrames *animPathNB[A_COUNT]; bool invBackpack = true; // Session.Inventory.Backpack == false: PlayerSpriteMode.MadelineNoBackpack ("nb/<path>" frames; missing ones, e.g. tired / starFly, fall back to the backpack frames)
PathFrames *apath(int a) { if (plBd && animPathBD[a] && !animPathBD[a]->frames.empty()) return animPathBD[a]; return (!invBackpack && animPathNB[a] && !animPathNB[a]->frames.empty()) ? animPathNB[a] : animPath[a]; }

// ------------------------------------------------------------------ player
 // 22 = Player.StartAttract (6A finalBoss reel-in)
            float freezeTimer = 0;
bool deathPrevA = false;
bool levelFrozen = false; // Level.Frozen: only FrozenUpdate entities run
bool cassDone = false; // Session.Cassette
    // cassettecollect.cpp
    // flingbird.cpp
              // puffer.cpp
         // mooncreature.cpp
   // pico8_console.cpp
            // playback.cpp
 // flingbird.cpp
 // cutscenes/ch5.cpp
    // playbackghost.cpp
   // glider.cpp
    // floaty.cpp
     // spriteanim.cpp
int cassHold = 0; // Cassette.CollectRoutine: level frozen until the fly state starts
int cassCtlX = 0, cassCtlY = 0, cassTgtX = 0, cassTgtY = 0; bool cassNodes = false; // the picked-up Cassette.nodes[0] (curve control) / nodes[1] (fly target and respawn point)
void celesteFreeze(float t) { if (freezeTimer < t) { freezeTimer = t; cassetteAdvance(t); } } // Celeste.Freeze

   // glider.cpp
            float nextTransitionDuration = 0.65f;    // audio_level.cpp
  // ui.cpp
   // profile.cpp / resume.cpp
      // profile.cpp / fxlevel.cpp
 // fxlevel.cpp: TrailManager.Add(position, sprite, hair, scale, color, depth, duration)
   // fxlevel.cpp: Player.CreateTrail -> TrailManager.Add
 // playback.cpp
SoundSource wallSlideSfx, swimSurfaceLoopSfx, dreamSfxLoop, starFlyLoopSfx, starFlyWarningSfx; // Player components
bool wasDuckingSfx = false;
bool levelInSpace = false; // Level.InSpace (LevelData.Space of the current room, set when a room is loaded; SpaceController is spaceControllerUpdate)

Player player;
