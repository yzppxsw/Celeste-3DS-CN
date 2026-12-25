// base.cpp - the fixed time step, assist settings, small math helpers.
// (Split out of game.cpp; ported from the decompiled Celeste 1.4.0.0 like the rest.)
#include "game_internal.h"
bool sessAudioSet = false; AudioState sessAudio; // Session.Audio (audio_level.cpp loads it per area)

// XNA fixed timestep: TargetElapsedTime = 166667 ticks -> (float)0.0166667
bool lvRaining = false; // Level.Raining (RainFG.Update sets it; Player.Play passes it as the "raining" sfx parameter)
float DT = RAW_DT, timeRate = 1; // Engine.DeltaTime = RawDeltaTime * TimeRate
 // SaveData.Instance.Assists (profile.cpp: prof.assists; defaults while no file is loaded)
 // Level.InCutscene (assist.cpp)
    // assist.cpp
      float timeRateB = 1; // Engine.TimeRateB: the assist game speed (Level.Update), DeltaTime = RawDeltaTime * TimeRate * TimeRateB
void (*deathActionFn)() = nullptr; float deathActionDelay = 0.f; bool deathActionWaited = false; // PlayerDeadBody.DeathAction / ActionDelay (PlayerSeeker.OnPlayer); null = Level.Reload

// ------------------------------------------------------------------ helpers
 // Math.Round, MidpointRounding.ToEven
int frameCounter = 0; // Monocle's Engine.FrameCounter (also makes component updates once-per-frame)
// Monocle Ease/Tween/Coroutine runtime (uses DT/RAW_DT; must precede Ent/Player)
