# Roadmap — Celeste 3DS full 1:1 port

## Goal

Reproduce the decompiled game (this repo's asset set: prologue .. Epilogue + B/C sides,
Core = `9-*`) 1:1 on 3DS: simulation, presentation and shell. The TAS movies are test
instruments only — finishing a movie is a side effect of correctness, not a milestone.

## Verification model

1. Oracle (real game under Mono+FNA + `oracle_Hook.cs`) is the source of truth; any
   divergence in the port is a bug.
2. Movie segments (ch1..6a today, ch6b/ch7 next) = end-to-end regression
   (`tools/ch.sh` + `oracle_diff.py`).
3. Scenario tests = per-mechanic micro-TAS inputs run against oracle *and* port and
   diffed (`tools/scenario.py`). Covers everything the movies don't touch.
4. Optional differential fuzzing (random legal inputs per room).
5. On-device checks (azahar) for presentation/perf.

## Scope decisions (locked unless revisited)

- Content target = the user's asset set. Farewell (area 10) IS present: the map is  (AreaData.cs: Path = "LostLevels"; there is no ).
  Farewell is **in progress** on : map conversion (regen.sh), map table, chapter entry (areaInfo/chapters[10]) and the checkpoint list are done;
  the Farewell-only entities/triggers/cutscenes are NOT ported (they load as nothing): lightning (Lightning, LightningRenderer, LightningBreakerBox, lightningBlock),
  moonCreature, glider, eyebomb (Puffer), floatySpaceBlock, crumbleWallOnRumble + rumbleTrigger, flingBird/flingBirdIntro, birdPath/birdPathTrigger, cutsceneNode,
  powerSourceNumber, kevins_pc/wavedashmachine/playbackBillboard/playbackTutorial, npc (CS10), moonGlitchBackgroundTrigger, blackholeStrength, detachFollowersTrigger,
  musicTrigger, the CS10_* cutscenes, the Blackhole/Starfield/Planets/Rain/Stardust stylegrounds, StarfieldWipe, PlayerInventory.Farewell backpack:false, the area_10 audio
  states/ColorGrades, the Farewell ending atlas (Atlases/Farewell, CS10_Ending only) and the Farewell unlock (RevealedChapter9). The LostLevels style pages (7 x 1024^2 = 29 MB)
  do not fit the 3DS linear heap / MAX_PAGES as converted.
- Farewell entities ported on `port/fw-entities` (host-only, no device check): Glider (glider.cpp, Player SlowFall rules in game.cpp), Puffer / eyebomb (puffer.cpp), FlingBird + FlingBirdIntro + BirdPath + BirdPathTrigger + Player state 24 (flingbird.cpp;
  the CS10 port must install `fwIntroCutsceneStart` / `fwIntroPostCutsceneSpawn` and await `flingBirdIntroGrab`), MoonCreature + PowerSourceNumber (mooncreature.cpp). convert.py ENT_TYPES 240..252.
  Still missing (load as nothing): detachFollowersTrigger (DetachStrawberryTrigger), playbackBillboard, playbackTutorial, kevins_pc, wavedashmachine, the Glider's BirdTutorialGui prompt,
  Actor.OnSquish for Glider / Puffer, the FlingBird / MoonCreature TransitionListener / TransitionUpdate behaviour.
- Farewell status (2026-11-07, merged into `port/audit-rest`): entities, CS10 cutscenes (ending incl. audio and the skipped complete screen), stylegrounds, audio banks / music recipes and
  `source/entities/playback.cpp` (PlaybackBillboard, KevinsPC, WaveDash machine building, DetachStrawberryTrigger) are ported. The 22 ending pictures are per-picture runtime images (`romfs/farewell_slides.txt`
  with the atlas LINKS). STILL MISSING on purpose: `playbackTutorial` (PlayerPlayback ghost: needs the player_playback sprite mode, PlayerHair and the Content/Tutorials timelines, none converted),
  `WaveDashPresentation` + WaveDashPage00..06 + WaveDashPlaybackTutorial (the machine's interaction; its TalkComponent stays disabled), the billboards' CustomBloom, the cafe sign stop / inside-cafe
  snapshot, the Glider's BirdTutorialGui prompt and Actor.OnSquish for Glider / Puffer, FlingBird / MoonCreature TransitionUpdate, Input.Rumble and the ending's speedrun timer overlay, the 3DS lighting /
  bloom / distort passes. The user's Gameplay atlas only has `characters/bird/flyup00`, so the bird's `flyupIdle` animation has no frames (Sprite keeps the last frame instead of crashing).
- Extras (assist mode, variants, achievements/Stadia, debug map) = in scope, last.

## Status snapshot (2026-10-17; later progress in the next section)

- `tools/verify.sh` green on all 19 stored segments, 0 mismatching each: A ch0-ch7, B ch1b/ch5b/ch6b,
  C ch1c/ch2c/ch3c/ch4c/ch5c, Core 9/9H/9X (counts in the coverage table above; ch7 skips the 245-frame launch intro and
  the two 90-frame AscendManager shakes, which are driven by the game's time-seeded `Calc.Random`).
- All 26 in-scope maps convert and regenerate together (`tools/regen.sh`, shared atlas):
  room-boot sweep (`tools/room_sweep.py`) loads all 711 rooms with 0 crashes. The 95
  remaining entity types + 16 cutscene-NPC kinds are preserved in maps and port enum as
  inert records (numbers 66..160 / 17..32); they get behavior as they are ported.
- `tools/scenario.py` pilots pass frame-exact: spring (ch1 room 2), dream dash (ch2 3x),
  wind (ch4 d-00); refs in `tools/refs/scn_*.log`.
- UI branch merged (textbox, portraits, pause, SpriteBank; its title/file/chapter select/journal/options/complete screens are NOT
  ports: they are an invented flat state machine in `source/ui/ui.cpp`, being replaced class by class, see "Overworld / Oui" below);
  `perf-profile`/`cia-packaging` rebased onto master; host + 3DS builds green
  (incl. `make DEBUG=1 EXTRA='-DAUTOSWEEP -DAUTOSHOT'`).
- Offline FMOD rendering works (`tools/fmod/`): real runtime on Windows renders
  deterministic, position-aligned WAVs (music 20 s + one-shot SFX verified). The WSL
  oracle's libfmod*.so are **no-op stubs** — no audio there; renders are the audio
  reference for M3.
- Missing systems: audio, save/profile, HUD, particles/lighting/wipes, overworld/menus,
  cutscene scripts (subset only), analog input, ~95 entity types (preserved inert), all
  28 trigger types except wind; all maps present.

## Progress since the 2026-10-17 snapshot (updated 2026-10-22)

Landed on master (git log; two agents contributed: the Claude fleet through Oct 17 10:45, a second agent from Oct 17 11:41
on; the second agent's work has NOT been re-verified against the decompile - audit items below):

- Shell/systems (Oct 17, fleet): cutscene runtime on the coroutine runtime (`csSay`, fades, camera, actor helpers; CUTSCENES.md),
  save profile on SD with slots, session stats, strawberry Leader/Follower, speedrun clock. (The file select, chapter select, options,
  journal and chapter-complete screens of that pass are invented stand-ins in `source/ui/ui.cpp`, not ports of the Oui classes.)
- Deco (Oct 17): waterfall/bigWaterfall, cobweb, clothesline, cliffflag, wire, floating/foreground debris, torch/lamp scaffolding,
  `reflectionHeartStatue`. Retro sweep: memorial + MemorialText reveal, clutterCabinet, ridgeGate, OldSite chaser ghosts
  (`darkChaser`) + full CS02_BadelineIntro, bird family (this change).
- 5A: `theoCrystalHoldingBarrier`, `goldenBerryCollectTrigger`, `templeEye`, gondola, blockField, event/interact/minitextbox triggers.
- 6A: `finalBoss` family (boss, shots, beams, moving/falling blocks), `bigSpinner`/Bumper parity, boss sprites.
- 7A Summit: summitcloud, summitgem(+manager), summitcheckpoint, trapdoor, coverupwall, payphone, bridgefixed.
- Endings: CS01/02/03/06/07/08 chapter ending cutscenes re-ported step by step from the decompile in the 2026-10-22 audit (the first pass
  contained invented beats). CS00_Ending and the chapter-7 credits (CS07_Credits flight + Credits.cs) are missing; the text credits screen
  was removed (chapter 7 returns to the chapter select).
- Save/HUD: profile ledger + goldenberries, sdmc persistence with atomic write, HUD counters (berry/death/timer/heart/cassette).
- Verification rows: ch3b enabled (AngryOshiro B-side charge-up fix), C-side wind fix (one wind application per frame; 3C/4C rows),
  6C/7C stub causes documented in MERGE_NOTES.md.
- Platform/perf: autosave debounce fix, HUD `findSub` cache, circle-pad analog read (0.5 threshold), duck-sprite bank fix,
  HOME-menu pause (aptIsActive gate), sleep/resume, explicit 36 MB linear heap for the font + 96 MB SystemMode.

### Overworld / Oui (branch `port/overworld-oui`, 2026-10-22)

Ported 1:1 from `Celeste/*.cs` (the 1920x1080 HUD space is drawn at 1/6):
- `source/ui/overworld.cpp`: `Overworld` (UIs, Current/Last/Next, Goto/GotoRoutine, entity update/render order, `InputEntity` prompts with the Switch glyphs,
  inputEase), `OverworldLoader`, `Oui`, `OuiTitleScreen`, `OuiMainMenu` with `MenuButton` / `MainMenuClimb` / `MainMenuSmallButton`, `OuiOptions`
  (+ `MenuOptions`), `HiresSnow`, `ScreenWipe` / `FadeWipe` / `MountainWipe`, Monocle `Wiggler`.
- `source/ui/mountain.cpp`: `MountainRenderer`, `MountainModel`, `MountainCamera`, `MountainState`, `Skybox`, `Ring`, `Billboard`, `Maddy3D`, `Snow3D`,
  `MoonParticle3D`, the XNA Vector3 / Quaternion / Matrix maths, the area views. Rendered through `plat3d_*`: citro3d on the 3DS (`mountain.v.pica`,
  `mtntex.v.pica`, texture environment for the fog / state easing), a software rasterizer on the host (`host/main_host.cpp`, used for the checks).
  Assets: `tools/mountain_assets.py` (models, power-of-two textures, `AreaViews.xml`), run by `tools/regen.sh`.
- `source/ui/textmenu.cpp`: `TextMenu` (Header, SubHeader, Option / Slider / OnOff, Button) and `MenuOptions.Create`; `source/core/settings.cpp`: `Settings`
  (its own file, slot 9). `source/ui/fileselect.cpp`: `OuiFileSelect`, `OuiFileSelectSlot`, `OuiFileNaming`, `StrawberriesCounter`, `DeathsCounter`,
  `CurtainWipe`, the file select atlas sprites.
The old title / file / chapter / options screens are kept in `source/ui/ui.cpp` and reachable with `EXTRA=-DLEGACY_MENUS` (title) and from the pause menu (options).

Ported since: `OuiChapterSelect` / `OuiChapterSelectIcon` / `OuiChapterPanel` (`chapterselect.cpp`), `OuiJournal` with the Cover, Progress, Speedrun, Deaths and
Poem pages (`journal.cpp`; the page turn draws through the buffer's transform instead of render targets, so text is not pixel identical to the buffer resample).
SaveData now stores `Poem`, `AreaModeStats.FullClear`, `BestFullClearTime`, `SingleRunCompleted` (`Profile.extra`, `Profile.poem`; older saves still load) and
`HeartGem` / chapter completion register them like `RegisterPoemEntry` / `RegisterCompletion`. Not stored: `BestDashes` / `Session.Dashes` (the dashes record page is
not part of `OuiJournal`'s page list), checkpoints (every chapter starts from the beginning, so `StartedFromBeginning` is always true).
Chapter complete is ported too (`complete.cpp`): `Level.CompleteArea` -> `SpotlightWipe` -> `LevelExit(Completed)` (snow, 3.3 s) -> `AreaComplete` with `CompleteRenderer`
(all 9 `CompleteScreens.xml` screens; art packed by `tools/complete_assets.py` as ETC1A4, loaded per chapter through `plat_img_*`), `AreaCompleteTitle`, the
speedrun timer; confirm hands the snow to the Overworld (`StartMode.AreaComplete`). Missing: the credits that follow the Summit screen (`CS07_Credits`; that
chapter returns to the map), `SaveLoadIcon`, the assist / variant mode badge, audio. The old `UI_COMPLETE` screen remains behind `-DLEGACY_MENUS`.
Still the old flat state machine in `ui.cpp`: the pause menu.

Missing (not ported, nothing stands in for them):
- Oui classes: `OuiJournalGlobal` (online stats; there will be no online system), `OuiCredits`, `OuiAssistMode` (and with it the Assist Mode /
  Variant Mode buttons of a file slot), `Postcard`, `Overworld.Overlay` (the Xbox / save overlays), the Pico-8 emulator entry.
- `GaussianBlur` pass of `MountainModel` (the mountain draws straight into the 320x180 view), the right-stick camera nudge (`Input.MountainAim`: no 3DS
  binding), the `StarfieldWipe`.
- Options menu entries without a 3DS counterpart (not shown): language, controls (rumble, grab mode, crouch-dash mode, key / button config), PC video
  (fullscreen, window, vsync, viewport), screen shake, music / sound volume (no audio). Shown: Photosensitive Mode, Speedrun Clock.
- `Settings`: everything but SpeedrunClock / DisableFlashes / VariantsUnlocked. `SaveData` is the port's `Profile` (`profile.cpp`); mid-chapter session
  resume (`CurrentSession`, `LevelEnter.Go(session, fromSaveData)`) and `LevelEnter`'s chapter title card are not ported (a slot starts the chapter directly).
- Audio (menu music, ambience, ui sfx, the `moon` music param, `MountainRenderer.PlayWhoosh`), `Settings.ApplyVolumes`, the file load error overlay,
  `OverworldLoader` postcards (C-side unlock / variants), the Japanese kana pages of `OuiFileNaming`, `Settings.DefaultFileName` (keyboard shortcut).
- Rendering: the Overworld UI draws in the real 400x225 screen units () with a 1/4-scale hi-res font page () and art packed at 400/1920; the in-game HUD / textbox stay in the 320x180 view (scaled 1.25).
- Memory: the mountain meshes and textures need ~14 MB of linear memory; `__ctru_linear_heap_size` was raised to 52 MB (not tested on an old 3DS).

### Explicitly missing (left absent on purpose - no stand-ins to be added; port from the decompile when done)

- Birds: BirdTutorialGui rendering (prompt art/text/buttons; its Scale clock is ported), CS00_Ending (0-Intro DashingTutorial bird
  stops at the trigger rect), BirdNPC MoveToNodes/WaitForLightningOff (Farewell), Actor riding, Dust/feather particles, Audio.
  ForsakenCitySatellite: BloomPoints, Displacement bursts, ParticlesBG streaks, the heart-gem Transform image
  (`collectables/heartGem/shape` is not in the Gameplay pack). Satellite textures need `tools/regen.sh` (ENT_TEXTURES) to show.
- Audio (all), particles, lighting/bloom/displacement, wipes beyond the entry spotlight (M3/M4 below).
- Entity types with no dispatch beyond the enum (audit - some are handled through other paths): `altMusicTrigger`, `ambienceParamTrigger`,
  `bloomFadeTrigger`, `bridge`, `cameraAdvanceTargetTrigger`, `cameraOffsetTrigger`, `cameraTargetTrigger`, `checkpoint`,
  `checkpointBlockerTrigger`, `conditionBlock`, `coreMessage`, `creditsTrigger`, `door`, `hahaha`, `interactTrigger` (inert placeholder),
  `introCar`, `introCrusher`, `lightFadeTrigger`, `lookoutBlocker`, `musicFadeTrigger`, `picoconsole`, `playerSeeker`, `roofEnding`,
  `resortMirror`, `respawnTargetTrigger`, `sandwichLava`, `seekerStatue`, `soundSource`, `spawnFacingTrigger`, `templeMirror`,
  `towerViewer`, `whiteBlock`.
- 2026-10-22 audit (branch `audit/decomp-parity`): placeholder shapes were removed everywhere in the second agent's range; entities
  draw their real textures or nothing. Still missing on purpose:
  - 6A: `CS06_BossMid` (boss-14), the MiniTextbox `ch6_boss_tired_*` lines, `ReflectionTentacles` raise/retreat, CameraLocker, TrailManager,
    Glitch/Displacement, `FinalBossStarfield`, music switches, PlayerHair on the NormalSprite (Badeline sits/floats hairless),
    the scaleWiggler on turning. (`CS06_BossIntro` zoom and the `boss_prefight_getup` sfx are ported; BadelineAutoAnimator hair is not.)
  - 6A start (2026-10-28, `campfire.cpp` + `starjump.cpp`, ported from the decompile): `Bonfire`, `Plateau`, `NPC06_Theo_Plateau`, `CS06_Campfire` (carry, fade,
    sleep, chat menu with portraits, selfie, skip), `StarJumpController` + `StarJumpBlock` (rays, edges, railings), `FallEffects` (also used by the
    reflection fall state), `CS06_StarJumpEnd` (split, spin, tentacles, feather minigame, pull, plateau break), `NPC06_Theo_Ending` gravity.
    Ported 2026-10-28 (`fxlevel.cpp`, `reflfall.cpp`, from the decompile): **`OverworldReflectionsFall`** (MountainRenderer + Maddy3D.Falling + Snow3D + HiresSnow,
    camera ease, 30 jitter steps, MaddyFall, FadeWipe out, then room `04` with the fall state; UI mode `UI_REFLFALL`), **`BackgroundFadeIn`** (Black, 2 s delay, 30 s,
    drawn right after the backdrops), **`TrailManager`** (64 snapshots; Badeline circling adds one every 0.1 s in `NormalHairColor`; drawn as the same flat silhouette
    directly, no render target; hair snapshots/MirrorReflection not ported, nothing uses them yet), and as **state only** (nothing is drawn): `Level.Bloom.Base/Strength`
    + `SetBloom` + `Session.BloomBaseAdd` + AreaData.BloomBase, `Session.ColorGrade` (`SnapColorGrade`), `VertexLight` (`player.Light`, driven by
    `PlayerLightApproach` and `CS06_Campfire.OnBegin`), `BloomPoint`, `LightOcclude`, `Distort.Anxiety/GameRate`, `DisplacementRenderer` bursts.
    Pause menu option "Effects: Full / Half / Off" (`settings.FxQuality`, saved in the settings file; `fxEnabled()` / `fxDivisor()` in `fxlevel.cpp`) is in place for the
    full-screen passes; it has no visible effect until a pass exists. DONE (3DS only, emulator-only verified in Azahar, 60 FPS with a 320x180 target blitted every frame): render-target API `plat_rt_create/free/set/clear/draw` in `platform.h` / `main_3ds.cpp`
    (`C3D_RenderTargetCreateFromTex`, VRAM, drawn upright by citro2d; self-test: `EXTRA=-DFX_SELFTEST`); the host harness has no RT path yet. NEXT: LightingRenderer (light buffer + gaussian blur + multiply), BloomRenderer.Apply, Distort, Displacement, ColorGrade, one by one.
    STILL MISSING because the 3DS layer has no render targets / shaders: `LightingRenderer` (darkness + VertexLight + LightOcclude), `BloomRenderer.Apply` (gaussian blur + BloomPoint
    gradients), `Distort.Render` (anxiety/gamerate shader), the displacement buffer, the ColorGrade LUT shader. Frame budget: the ported pieces cost nothing when idle
    (TrailManager <= 64 sprite draws, usually ~10; the rest is arithmetic); the missing passes (full-screen blur/lighting/distort) are the ones that threaten 60 fps on the
    New 2DS XL and need a budget decision (half-res lighting/bloom target, or skip) before they are attempted. Still unported in that block: Bonfire/Theo/Badeline lights
    and bloom points, the Plateau `LightOcclude`, `Input.Rumble`. Not yet run (no assets in this worktree): compile-checked and host-linked only.
    `starClimbController` is in no 6-Reflection map of the user's assets, so only `CS06_Campfire.OnEnd` adds the controller. The Level.CameraOffset.Y that the controller /
    star-jump scene drives is applied by `cameraTargetAt` (`lvCamOffYOn`).
  - 7A: SummitGem wiggle/bounce sfx, BgFlash/SlashFx/AbsorbOrbs/Flash, SummitGemManager bloom and shatter particles, SummitCheckpoint
    confetti/displacement and Session.DashesAtLevelStart/HitCheckpoint, Trapdoor LightOcclude, CoverupWall EffectCutout, Payphone lamp
    light/bloom + `Broken`/"eat" (credits). The summit textures, trapdoor frames, gem-manager nodes, gem/checkpoint ids and the cover-up
    overlay tiles are packed by `tools/convert.py` now and show after the next `tools/regen.sh` (until then those entities draw nothing).
  - Endings: Bonfire.Mode.Lit and the BirdNPC sleep pose (CS01), the player's sleep/bagdown/sitDown/hug/shaking poses, Level.ZoomTo/ZoomBack,
    BadelineAutoAnimator/PlayerHair on the Badeline dummy, ResortRoofEnding wobble/fall + decal images and the AngryOshiro dummy sprite
    (CS03), Oshiro's OshiroSprite side/idle pops (CS03/CS08), the CS06_BossEnd hug pictures + orbs + LevelUpEffect, the CS08 vignette /
    stat counters / version screen, CS02_DreamingPhonecall (still the legacy `csEnd2` path), CS00_Ending, CS07_Credits + Credits.cs.
  - Old Site: chaser TrailManager/LightOcclude/sfx/music, intro Level.ZoomTo + Distort.Anxiety, Memorial looping sfx, ClutterAbsorbEffect's
    flying clutter images + particles + sfx (only the cabinet Open/Close schedule is ported), RidgeGate stone_blockade sfx.
  - HangingLamp (the pendulum): sfx, BloomPoint/VertexLight. ResortLantern: light/bloom pulsing, sfx.
  - `Session.Dreaming` is only modelled for the Old Site start (cleared by the legacy wake path); the dash-count stat is not modelled.
- Approximations still flagged elsewhere and not touched by the audit: `isBG` for tiles-only solids, `ch5_found_theo` (CS05_SaveTheo is M3),
  the car/cabin set pieces (`introCar`) and the block placeholders in game.cpp (older than the audited range).

### Next (proposed order)

1. (done 2026-10-22, see above) Audit the second agent's Oct 17-21 work; remaining audit item: hud/save commits and the Oct 17 deco pass.
2. Prologue + intros: `introCar`, `introCrusher`, `bridge`, `hahaha` -> then CS00_Ending (unblocks the bird DashingTutorial).
3. Trigger batch with no dispatch (camera targets, `musicFade`/`altMusic`/`ambience` once audio exists, `lookoutBlocker`, `spawnFacing`...).
4. Remaining 5A/6A/7A set pieces (`tentacles`, CS05_SaveTheo, `flingBird(+Intro)`, `badelineBoost` check) and Core: `sandwichLava`, `door`, lightning.
5. Regen + on-device pass for the new textures, then M3/M4 (audio, particles, lighting, wipes, tutorial GUI billboards).

## Movie coverage (measured 2026-10-17)

Room coverage per stored ref (`tools/refs/o_*.log` column 2 vs the chapter's converted
room list); ranges from the `romfs/tas_*.bin` CTAS headers.

| segment | movie range | rooms | notes |
|---|---|---|---|
| ch0 | [414,2005) | 4/7 | prologue |
| ch1 | [2664,6071) | 20/38 | |
| ch2 | [7077,13136) | 30/45 | |
| ch3 | [14142,27686) | 52/65 | |
| ch4 | [28741,36554) | 35/49 | |
| ch5a | [37560,41662) | 16/85 | ends at the cassette (b-22); movie splices to 5B |
| ch6a | [50482,54160) | 1/64 | "start" room only |
| ch7 | [69590,97103) | 20/107 | a-00..c-02 |
| ch5b | [42075,49564) | 21/25 | |
| ch1b | [170927,175563) | 16/16 | full chapter |
| ch2b | [175858,181417) | 17/17 | full chapter |
| ch3b | [181712,188096) | 23/24 | |
| ch4b | [188391,197068) | 20/20 | full chapter |
| ch5b2 | [197363,204736) | 21/25 | |
| ch6b | [54573,68934) | 2/28 | replay stalls in a-01 |
| ch7b | [219396,238450) | 27/29 | |
| ch1c..ch7c | [249711,262289) | 3/3 3/3 3/4 3/3 3/3 2/3 3/3 | C-sides are short; near-full |
| corea | [157313,169800) | 2/39 | replay covers rooms 00-01 |
| coreb | [238613,247000) | 2/23 | |
| corec | [265411,267300) | 1/4 | |

- "Frame-exact" means: the port replays the same inputs the oracle did, for the rooms above.
  A-side content beyond this (most of 5A/6A/7A/Core A, ~half of 1A-4A) is verified with
  scenario tests / room boots only until fuller movie coverage is found (`SCOUT.md`).
- The c100 reduction is digital-inputs-only (analog precision dropped), so some oracle
  replays stall or die where the original run did not (e.g. ch6b). Port-vs-oracle equality
  on those frames is still a valid sim regression test.
- Re-measure with the ref/room-list comparison (column 2 vs `convert.read_map` room names).

## M0 — Repo & test backbone

- [x] Merge `playtest-fixes` into master; untrack `tools/__pycache__`; .gitignore it
- [x] Rebase `perf-profile` and `cia-packaging` onto master
- [x] `tools/verify.sh` — one-command regression suite (stored refs; `--oracle` to regenerate)
- [x] `tools/scenario.py` + pilot scenarios (spring, dream dash, wind)
- [x] README + ORACLE.md refresh
- [ ] (optional) fetch v1.3.1.2 100% TAS (TASVideos #6555) as extra corpus

## M1 — Campaign completeness (prologue -> Summit)

- [x] Coroutine/Tween runtime (Monocle), adopted incrementally for new code
      (platform/gate/pickup ported; 7/7 movie segments frame-exact)
- [x] Session/transition fidelity: real intro types (IntroWalk/IntroJump states; wake-up timers per area) — ch1..ch4
      now run frame-exact from cursor 0 (no `pskip`/`from`/`START_REM`); only ch5a keeps `pskip 130` (CS05 entrance cutscene, M3)
- [x] Checkpoint/respawn system: `changeRespawnTrigger`, `respawnTargetTrigger`, `spawnFacingTrigger`, `noRefillTrigger`
      (generic trigger framework in objects.cpp; `checkpointBlockerTrigger`/`checkpoint` have no physics effect)
- [~] 5A remainder (c/d/e zones, `theoCrystalHoldingBarrier`, 5A ending pieces) — in progress (movie covers 16/85 rooms)
- [ ] 6A remainder: `finalBoss` family, `tentacles`, `crushBlock`, `badelineBoost`,
      `reflectionHeartStatue` — movie covers 1/64 rooms
- [x] 6H (Reflection B): frame-exact vs stored ref (14267 frames, verify.sh ch6b)
- [~] 7A Summit: the TAS path is frame-exact (AscendManager launch + cutscene skip, SummitLaunch/IntroJump states,
      BadelineBoost, CrushBlock); still open: `wire`, `flingBird(+Intro)`, `badelineBoost`, `summitcheckpoint`,
      `summitcloud`, `summitgem(+manager)`, `blockField`, `trapdoor`, `coverupWall`,
      `payphone`, `bridgeFixed`, ending/credits hooks — movie covers 20/107 rooms
- [~] Retro-fidelity sweep 1A..4A: done: `wire`, `darkChaser`, `memorial`, `coverupWall`, `payphone`, `triggerSpikes` x4,
      `clutterCabinet`, `trapdoor`, `gondola`, `ridgeGate`, `bird` family (gaps listed above); open: set pieces, intros
- [ ] Prologue + intros: `introCar`, `introCrusher`, `bridge`, `hahaha`, ch1 fall-in,
      ch2 wake state
- [ ] Trigger batch as encountered (camera targets, `interactTrigger`, `eventTrigger`, ...)

## M2 — Remaining content

- [x] Map enablement: all 26 chapters convert/regenerate (`tools/regen.sh`); all 711 rooms
      boot frame-clean (`tools/room_sweep.py`); unported entity types preserved as inert
      placeholders (permanent numbering mirroring `convert.py` ENT_TYPES)
- [~] 1H-4H, 7H (1H frame-exact vs 100% movie; 2H/3H/4H/5H/7H first divergences documented in MERGE_NOTES.md)
- [~] 1X-7X C-sides (1C-5C frame-exact in verify.sh; 6C/7C stubs + first divergences in MERGE_NOTES.md)
- [~] 9/9H/9X Core: done: CoreMode (hot/cold), `coreModeToggle`, `bounceBlock`, `iceBlock`, `fireBarrier`, `fireBall`,
      `wallBooster`, `risingLava`, cold ground friction, ClimbBlocker, `heartGemDoor` collision, pause semantics, WIPE_ENTRY; Core A/B/C (9/9H/9X) frame-exact rows in verify.sh (Core A: granny room-00 cutscene modelled 1:1; movie covers 2/39 rooms); open: `sandwichLava`, `door`, lightning
- [ ] 8-Epilogue
- [x] Analog input fidelity (circle pad read directly, vanilla 0.5 threshold)

## M3 — Systems & sound

- [~] Audio: FMOD -> ndsp (libctru, user's dspfirm.cdc). Pipeline, engine and the first hooks are in (branch `port/audio`); see the "Audio" section below and AUDIO.md.
- [x] Save/profile on SD + `goldenBerry` + `goldenBerryCollectTrigger`
- [x] HUD (strawberries/deaths/timer/hearts/cassette; height display is part of the missing CS07 flight)
- [ ] Cutscenes: the ~57 `CS*` scripts + NPC actors on the coroutine runtime
- [~] Shell: Overworld, Oui, title, main menu, file select (+ naming), options, Mountain*, HiresSnow ported; open: chapter select / panel / icons,
      chapter-complete flow, credits, journal, assist mode, pause parity (the old `ui.cpp` screens remain for those)
- [ ] Tutorials: playback billboards, wavedash machine, `kevins_pc`, bird gui (render only; the gui clock is ported)
  Farewell leftovers (`port/farewell-leftovers`): ported `playbackTutorial` ghosts (`playback.cpp`: PlayerPlayback + PlaybackData, hair sim, `tools/playback_assets.py` -> `romfs/tutorials.bin`),
  the Glider `tutorial_carry` prompt + `Actor.OnSquish` (gliders now ride / are squished by solids), `MoonCreature` (`mooncreature.cpp`), the FlingBird transition fade,
  the CS10_Ending speedrun timer overlay, and the `WaveDashTutorialMachine` building (`wavedashmachine.inc`: roof, front wall, cafe_sign sound, inside-cafe snapshot, zoom).
  **Still missing:** `WaveDashPresentation` (~1800 lines, the cafe computer) and the machine's talk / interaction, `kevins_pc`, `playbackBillboard` (+ `WaveDashPlaybackTutorial`),
  `Puffer` / `PufferCollider` (no `puffer.cpp` at all: its OnSquish is moot), TrailManager (the ghost's dash trail), SurfaceSoundIndex 42 (MoonCafe), `Input.Rumble` (no motor on the 3DS).

## M4 — FX, deco & extras

- [ ] Particles + trails + screen shake
- [ ] Wipes (curtain/dream/fall/mountain/starfield/keydoor/fade/angled/spotlight)
- [ ] Lighting/bloom/godrays/heatwave/displacement/colorgrade (perf-budgeted)
- [ ] Backdrops/parallax/AnimatedTiles/skyboxes/3D bits/decals/MirrorSurface
- [~] Deco entity sweep per chapter: done: torch, lamp, templeEye, cobweb, clothesline, waterfalls, flags, wire, flutterbird, debris;
      open: lightbeam and the rest of the per-chapter sweep
- [ ] Extras: assist, variants, achievements no-ops, rumble semantics, debug map;
      perf hardening; sleep; packaging (CIA/QR)

## First 10 tasks

1. ~~Merge UI; untrack pycache; rebase perf/CIA~~ (done)
2. ~~`verify.sh` + `scenario.py` with pilot scenarios~~ (done)
3. ~~Scope lock (this file)~~ (done)
4. ~~FMOD bank-extraction spike~~ (done: `tools/fmod/BankRender`; real runtime on
   Windows, WSL libs are stubs; see tools/fmod/README.md)
5. ~~Coroutine/Tween runtime~~ (done: `source/core/coroutine.cpp`; platform/gate/pickup
   adopted; 7/7 movie segments frame-exact; 3dsx builds)
6. ~~Session/transition fidelity (kill `START_REM`)~~ (done: IntroWalk/IntroJump/wake in the port)
7. 5A remainder
8. Checkpoint/respawn system
9. 6A boss + remainder
10. 6H convert + diff, then 7A


## Audio (branch `port/audio`, 2026-10-22)

Pipeline and engine are described in AUDIO.md. Backend: plain libctru ndsp with the user-dumped `sdmc:/3ds/dspfirm.cdc` (no file = silent); `make AUDIO=opendsp`
builds the old OpenDSP backend (`-lopendsp`, no dump) as a fallback.

Ported 1:1 (class by class from the decompile): `Audio` (Play/Loop/Stop/Pause/Resume/Position/SetParameter/CreateInstance/IsPlaying, buses, VCAs,
snapshots as state, SetMusic/SetAmbience/SetMusicParam/SetAltMusic, Update), `AudioState` / `AudioTrackState`, `SoundSource`, `SFX.EventnameByHandle`,
`Level.LoadLevel` audio block + `AreaData` per-chapter AudioState, MusicTrigger / AltMusicTrigger / MusicFadeTrigger / AmbienceParamTrigger,
map `soundSource` entities, pause-menu sounds.
SFX wired: Player (jump family, dash, death, land/footstep/handhold with SolidTiles surface index, grab/letgo/ledge, duck/stand, wall slide loop, dream
dash, feather loop), Spring, Refill, CrumblePlatform, DashBlock, FallingBlock, Key, Strawberry, Bumper, FlyFeather, Cassette item, HeartGem, Cloud,
Trapdoor, SummitCheckpoint, TouchSwitch.

Missing / approximated (each is real work still to do):
- **Not yet hooked**: the other ~300 `Audio.Play` call sites (only the entities listed above have sound). Missing groups: ZipMover loop, Booster, DashSwitch,
  SwitchGate, SwingBlock/MoveBlock/CrushBlock, Oshiro, Seeker, bosses and beams, Theo crystal, Granny/NPC voices, cutscene audio, chapter-end audio, HUD
  counters, pause options/submenus, Strawberry wing flap / pulse, berry follower sounds, wind / ambience entity loops, lightning, particles' sounds.
- **Dialogue voices** (`event:/char/dialogue/*`, `dialogue_portrait` / `dialogue_end`) are not rendered/hooked; the textbox is silent.
- **Title screen / overworld / journal / chapter complete audio** lives on `port/overworld-oui`; the music events they use (`menu/*`) are packed, the hooks are not.
- **Music**: cassette songs (hundreds of stems sequenced by `sixteenth_note`) are not reproduced. Layer gains come from matched-filter fits of FMOD
  renders against the exact stems; fades follow a fixed 0.25 s slew and a 1 s stop fade instead of the events' own curves. Stems that never sounded in
  any render window (lvl1 `perc`, lvl4 `winds/bass1`, lvl5/mirror layers, lvl9 stems, lvl3/lvl4 minigame extras) use the event's median gain and no gate.
  `lvl6/starjump` layer 1 (stem 495) and `lvl9` `base1_intro` (stem 264) could not be decoded by the extractor.
- **Parameters** other than the discrete ones in `tools/audio/make_list.py` BRANCH (surface_index, raining, deep, ...) are not reproduced: continuous /
  automatic parameters (distance, `end` of looping SFX, `fade` of SFX) are ignored; looping SFX that rely on `end` simply loop until stopped.
- **FMOD processing**: no reverb/lowpass snapshots (`underwater`, `pause_menu`, `dialogue_in_progress`, `music_mains_mute` is the only snapshot with an effect),
  no event ducking, no randomised takes (one render per variant), 3D attenuation is linear between the event's min/max distance and panning is
  `dx / distance` with the listener 345 px in front of the screen plane (not FMOD's spatializer curves).
- **Event fade-outs / AHDSR release**: stopping a one-shot cuts its tail only where the render already contains it; loops are cut or faded by the engine.
- **Surfaces**: only SolidTiles (+ the default 8 for entity platforms); DreamBlock / JumpThru / moving-platform surface indexes, footstep-on-land muffling,
  `chaser_count` (Badeline chaser state sounds) are not ported.
- **SFX data**: events whose renders were silent without extra input (a few `char/oshiro/*`, `badeline/boss_bullet`, ...) play nothing; 15 stream events are
  rendered without proper looping boundaries (loop length = declared event length).
- **Memory budget not measured on device yet**: SFX cache 3 MB linear heap, music 2 x 9.3 KB per channel; the 24 ndsp channels are shared (music from the
  bottom, SFX from the top).


## Priority 1 port (camera triggers + Mirror Temple), host-verified only
Ported: CameraTarget / CameraAdvanceTarget / CameraOffset triggers, Player.CameraTarget state terms and Killbox clamp, PlayerSeeker (void room), SeekerStatue,
TempleBigEyeballShockwave + shockwave timer, eyeball burst now calls CompleteArea. Needs `tools/regen.sh` (new trigger encoding, `seeker` sprite).
Ported in feat/p2-gameplay-gaps: Level.CameraLockMode + CameraLocker + CameraUpwardMaxY (Player.CameraTarget terms, Level.EnforceBounds lock rect, BadelineBoost.Finish reset) and Player.EnforceLevelBounds (state 9 skips EnforceBounds). Not ported: PlayerSeeker/eyeball presentation
(Glitch, Distort, ColorGrade templevoid, ScreenPadding, shake, rumble, particles, trails, ZoomTo), berries carried into the void, the eyeball burst skip,
Actor.MoveVExact JumpThru check for PlayerSeeker, the WakeUp SpotlightWipe after the seeker kill (approximated by the death wipe-in). TempleMirror is visual only
in the decompile (templeMirrorPortal is the mechanic and was already ported); SeekerBarrierRenderer / TemplePortalTorch are still missing (cosmetic).

## Priority 2 port (gameplay gaps), host-verified only
Ported from the decompile (feat/p2-gameplay-gaps): Level.CameraLockMode + CameraLocker + CameraUpwardMaxY + Player.EnforceLevelBounds (see the priority 1 section),
HeartGemDoor (counter fill by SaveData.TotalHeartGems, unlock routine, TopSolid / BotSolid opening, opened_heartgem_door_N flag, interior / edge / heart icon draw;
heartdoor.cpp), Door (Door.cs: non-solid Actor, PlayerCollider opens it, door / metaldoor sprites; heartdoor.cpp), ConditionBlock (an ExitBlock when the Key / Button /
Strawberry condition holds). Already present and unchanged: mrOshiroDoor (cutscenes/ch3_ch4.cpp), oshiroTrigger, hahaha (cutscenes/ch0_ch2.cpp).
Needs a map regen (tools/convert.py: heartGemDoor requires / startHidden flags, door type, conditionBlock condition + id; textures objects/heartdoor/*; sprite ids door / metaldoor).
Checkpoint + CheckpointBlockerTrigger (checkpoint.cpp): the entity records the room and plays turnOn when the player is not inside a blocker trigger; recorded checkpoints are kept in memory only
(SaveData.Checkpoints is not in the profile format and the chapter panel checkpoint tab / start-from-checkpoint are not ported, so nothing reads them back).
Not ported: HeartGemDoor startHidden (only LostLevels), WhiteLine + P_Slice, CustomBloom, rumble; Level.AutoSave, Checkpoint lights; SandwichLava / CoreMessage (Core), LookoutBlocker, PicoConsole.
Host script commands added for tests: hearts N, eyeball.

### Save / checkpoints (feat/p2-gameplay-gaps, host-verified only)
Ported from the decompile: AreaData checkpoint table (checkpoints.cpp), SaveData.SetCheckpoint / HasCheckpoint / FoundAnyCheckpoints / GetCheckpoints (persisted in Profile::ckpt, insertion ordered;
older save files load with no checkpoints: three load paths, verified with a hand-built pre-ckpt file), Checkpoint entity + Level.AutoSave (profileSave), Session(area, checkpoint) (level, Dreaming, core mode,
flags, CH6End / Default inventory, spawn from the Checkpoint entity), StartedFromBeginning (RegisterCompletion only records best stats for a run from the beginning), OuiChapterPanel checkpoint tab
(Swap, polaroid + preview + strawberries by checkpoint (<map>.sb) + cassette). A debounced save is now flushed on HOME / sleep / exit (3DS, not run on device).
Not ported: checkpoint AudioState / ColorGrade overrides, mirror-mode preview flip, panel sfx. Needs tools/regen.sh (Checkpoints atlas, .sb sidecars, convert changes).

### Core / level gaps (feat/p2-gameplay-gaps, host-verified only)
Ported from the decompile: LevelData.DisableDownTransition (<map>.aud column 11; falling out of 7A g-00..g-03 kills instead of transitioning), SandwichLava + LavaRect (sandwich.cpp: the animated lava
slab as vertex-coloured triangles + bubbles, Waiting / Leave / persistence across transitions; the rise / kill path was not exercised on the host, the draw cost (about 1200 triangles + 800 bubble sprites per
frame) is not measured on a 3DS; the loop sfx and the Invincible assist branch are not ported; RisingLava still has no renderer: it could now reuse LavaRect), CoreMessage (coremessage.cpp, Dialog APP_ENDING).
LookoutBlocker loads as an inert box: its only behaviour is inside Lookout (towerviewer, not ported: HUD arrows, free / tracked camera, Player sprite hide), so porting it alone would change nothing.
PicoConsole (the Pico-8 emulator, Celeste.Pico8) is not ported.

### Gameplay gaps batch 3 (feat/p2-gameplay-gaps, host-verified only)
Lookout (towerviewer, lookout.cpp: talk, walk-to, hidden player, HUD frame/arrows, free and node-tracked camera, summit zoom, LookoutBlocker boxes; light pulse and the summit escape music param not ported),
MiniTextbox + MiniTextboxTrigger (minitextbox.cpp), WhiteBlock (whiteblock.cpp), NPC09_Granny_Inside / NPC07X_Granny_Ending (cutscenes/grannies.cpp; APP_OLDLADY dialog keys now in dialog.txt),
mid-chapter resume (resume.cpp: the Session is written to slot 20 + FileSlot by every save while a chapter runs, pause menu Save & Quit, file select Continue restores level / respawn / flags /
counters / DoNotLoad / berries / time / deaths; a held key and a following berry are not restored, no Audio / ColorGrade state). Needs tools/regen.sh. 3DS file I/O of the resume file not run on device.

## Cosmetics pass (feat/cosmetics, 2026-10-29)
Ported from the decompile (host-verified; device unverified): level-entry SpotlightWipe (hud.cpp entryWipeStart); CrystalStaticSpinner + DustGraphic drawing (spinners.cpp, area-keyed colour, fillers, border, eyes/blink/shake);
AnimatedTiles (animtiles.cpp, <map>.ani); Decal behaviours (decalfx.cpp, <map>.dcl: animation, banners, parallax, core swap). Level.ZoomTo already zooms (game.cpp zoomBegin).
Left missing on purpose (cannot be done with the plat_rt alpha/add/mult blends, no custom shaders, cost not measurable without hardware): LightingRenderer (1024x1024 4-channel min/max-blend shadow buffer + FxLighting + blur + dither),
BloomRenderer.Apply, ColorGrade LUT, Distort / DisplacementRenderer, GaussianBlur, DustEdges (FxDust edge glow), MirrorSurface decals, chimney smoke decals. Pause menu / assist / options rework not started.

## Audit batch 2 (branch port/audit-batch2, off port/audit-rest f1dcf5e)

Ported from the decompile (host-built; not run on a device):
- **Booster / FlyFeather / Cloud** presentation through their Sprites.xml sprites (`source/entities/render_pickups.cpp`; ids in `tools/sprite_ids.d/batch2.txt`, outline textures in `tools/cs_textures.d/batch2.txt`):
  booster loop / inside / spin / pop / appear animations, the sprite following the player, the outline entity, DrawOutline, wigglers; feather loop / flash, bob, moveWiggle, shield circle
  (`Draw.Circle` quarter-arc polygon: the decompile's `Draw.Circle` body is empty, rebuilt from Monocle); cloud scale squash, bob, fade / spawn animations, remix sprites.
  Not ported: VertexLight / BloomPoint (lighting), MirrorReflection, rumble.
- **No-backpack Madeline** (`Session.Inventory.Backpack == false`: Prologue, Summit, Epilogue, Farewell): `player_no_backpack` frames as `nb/<anim>` atlas paths (hair offsets included), `invBackpack` + `apath()` in
  game.cpp, cutscene sprite `player_no_backpack`; `sprite_bank.py` now resolves `copy="..."`. Idle fidgets (idleA/B/C) are not in the port for either sprite.
- **ReturnMapHint polaroid**: checkpoint preview art, baked (polaroid + preview, rotated 0.1 rad) into `gfx/hint_ckpt` + `romfs/hint_ckpt.txt` by `complete_assets.py`, loaded with `plat_img_load` while the hint shows.
- **LevelEnter** (`source/ui/levelenter.cpp`): Postcard (first visit of chapters 1-6; rotated page with the file name and the dialog text), BSideTitle ("music by" card), IntroVignette (Prologue), CoreVignette,
  with the Resume / Skip / Quit menu. QuickResetHint (Level.Pause) is still not ported.
- **SaveLoadIcon**: shown for 0.75 s on every profile save (`gui/save/NN` frames).
- **TempleMirror** frame + fill. **Not ported: MirrorSurface reflections** (render targets MirrorSources / MirrorMasks), kept for a budget decision.
- **Assist mode / variants: done in port/assist-mode** (see "Assist mode / variants" below).
- Skipped on purpose (device / budget decision): Mirror Temple lighting, mountain textures, audio distortion.

## Assist mode / variants (branch port/assist-mode, off port/audit-batch2 fa0f375)

Ported from the decompile (host-built, TAS regression unchanged with assists off; not run on a device):
- **Save layout change**: `Profile` gets `Assists assists` (16 bytes: GameSpeed int16, DashMode, Invincible, DashAssist, InfiniteStamina, MirrorMode, ThreeSixtyDashing, InvisibleMotion, NoGrabbing,
  LowFriction, SuperDashing, Hiccups, PlayAsBadeline) appended right before the CRC; `assistMode` / `variantMode` were already in the header. A save written before it (the CRC sat where `assists`
  now starts) still loads with `Assists.Default` (`profileParse`); the files are rewritten in the new layout on the next save. `SaveData.AssistModeChecks` / `Assists.EnfornceAssistMode` run on load.
- **Settings**: `Settings.VariantsUnlocked` (24 heart gems, set when a file is listed) already existed; unchanged layout.
- **Engine / Level**: `Engine.TimeRateB` (GameSpeed 50..100 %, variants up to 160 %, the VariantMode slider quirk), `Engine.DashAssistFreeze` + `PlayerDashAssist` (aim arrow, bounce-out, aim sfx, only the
  dash button ends it), `Level.HiccupRandom`, the Prologue resets DashMode, Level bottom bounce when Invincible (camera-locked and normal), Level.UpdateTime during the freeze.
- **Player**: Invincible (Die unless evenIfInvincible: Retry, PlayerSeeker; grounded refill over spikes; dream block bounce-out), InfiniteStamina, DashMode (2 / infinite dashes, MaxDashes, Prologue and
  cutscenes excluded), DashAssist (+ CS05_SaveTheo switches it off during the scripted dash), SuperDashing (longer dash, curve, re-dash via ForceState), ThreeSixtyDashing (analog circle pad -> new
  `Input.padAX/padAY`, digital otherwise), NoGrabbing (all five sites), LowFriction (+ lowFrictionStopTimer), Hiccups (HiccupJump), InvisibleMotion (render skip).
- **World**: Solid.Update / `SolidOnInvinciblePlayer` (solids go non-solid under an Invincible player or free Theo, with the dashed outline), Killbox / Lightning / Bumper (fire) / RisingLava / SandwichLava /
  DustGraphic / TheoCrystal (screen bottom, squish) / Bird dash tutorial Invincible variants.
- **UI**: pause menu "Assist Mode" / "Variant Mode" screens (flat list like the rest of the port's pause menu, same rows, values and callbacks as `Level.AssistMode` / `VariantMode`), file select slot
  Assist / Variant buttons + stamps, `OuiAssistMode` (assistoui.cpp: pages, question, dots, Yes/No), chapter select assist skip (lock icon, spotlight unlock routine, `ASSIST_SKIP`), AreaComplete /
  CS08 assist / variant badge. New textures: `util/dasharrow/*` (tools/cs_textures.d/assist.txt), gui `dot`, `dotarrow`, `assistmode`, `cs_assistmode`, `cs_variantmode` (tools/ui_assets.py): run
  `tools/regen.sh` (stale romfs just lacks the arrow / dots / badges). The web converter reads the tools dir at build time, so it picks these up with a rebuild (no source change there).

Left missing on purpose (nothing stands in for them):
- **MirrorMode** (Level.Render flips the gameplay buffer; also Input.MoveX / Aim inversion, SpotlightWipe, Textbox, TalkComponent, MemorialText, CoreMessage, BirdTutorialGui, Lookout, Audio pan,
  OuiChapterPanel / OuiChapterSelectIcon / CompleteRenderer mirrors). It needs a horizontal flip in both platform backends; the row is not offered and a stored flag is ignored (`assistModeChecks`).
- **PlayAsBadeline** (needs the `player_badeline` sprite bank, Badeline hair and sfx set; the row is not offered).
- The assist game-speed FMOD snapshot (`Level.AssistSpeedSnapshot`), rumble (hiccup / dash assist), the hiccup sweat sprite, `CheatMode`, `Commands`, `Everest`-style extras.
- Assist-mode pause menu is the port's flat list, not a `TextMenu` entity (the overworld `TextMenu` is not usable inside a level yet).

## Effects passes (port/effects-passes)
See `EFFECTS.md` (ranking, essential vs cosmetic, settings). Ported: LightingRenderer darkness (dark rooms essential, ambient cosmetic) with Player.Light and Torch lights. Still missing: shadows/LightOcclude, entity lights other than the above, BloomRenderer.Apply, ColorGrade, Distort / Displacement, Glitch, MirrorSurface, DustEdges.

## Farewell completion (port/heat-space, 2026-11-12)
Ported from the decompile (host-compile verified, not yet run on a device / in Azahar):
- `glitch`: `Glitch.Apply` as a CPU pass on the Level target (bloom.cpp `glitchApplyLevel`); `Glitch.Value` is set by Lightning pulse/break, FinalBoss hits, PlayerSeeker (void sleep + end), CS04 (A side), the 5A eyeball (proximity + burst fade), MoonGlitchBackgroundTrigger, the fake heart.
- New map record types (convert.py ENT_TYPES, all uint8 slots are now used up to 255): `moonGlitchBackgroundTrigger` 253, `cutsceneNode` 254, `blackholeStrength` 255; blackGem flags `fake` / `removeCameraTriggers`.
- `moonglitch.cpp`: GlitchRoutine / Toggle / Fade of the "blackhole" backdrops, CS10_MissTheBird flicker + skip teleport + StartMusic, BlackholeStrengthTrigger, CutsceneNode.Find.
- `fakeheart.cpp`: the fake heart (HeartGem IsFake): Awake barriers, collect routine, AbsorbOrb, FormationBackdrop, Poem (MagicGlow smoke decoded and translated), bird fly-by, Textbox CH9_FAKE_HEART / CH9_KEEP_GOING, skip.
- `wavedash.cpp`: the cafe computer: TalkComponent + InteractRoutine/Skip, WaveDashPresentation, pages 0-6, WaveDashPlaybackTutorial (trail, SlashFx, SpeedRing). Rotate3D / Spiral use the original projection / rotation (64-strip piecewise-affine quads, plat_rt_tris).
- `LightningStrike` (moonglitch.cpp: CS10_MissTheBird + the ch9_goto_* events; thick lines are real quads (drawThickLine)).
- Puffer.OnSquish, ghost trail of PlayerPlayback, footstep surface 42, PlaybackBillboard CustomBloom.
Assets: atlas = 13 pages (MAX_PAGES 32; `tools/regen.sh` now fails when atlas pages + 7 style pages > MAX_PAGES). `tools/extra_tex.py` (tex_ids.d) is called again by convert.py (the call had been lost: util/noise, tvSlices, kevinspc, cs_e extras were not packed). New: sprite heartgem3, hg/3 gui frames 0-32, poemside, collectables/heartGem/orb, effects/slash, the WaveDashing atlas (wd/*), WAVEDASH_ dialog keys.
Not ported: Input.Rumble (3DS has none), the FakeHeart class (FakeHeart.cs, unused by any map), the cafe sign SoundSource stop + inside-cafe snapshot.
Atlas residency 2026-11-13 (the gameplay atlas is loaded per area, ASSET_FORMAT_VERSION 2, pagegroups.txt has 3 columns `group height areaMask`): group 0 common, 1 Overworld only, 2 gameplay pages that carry an area bit mask (bit = area 0..10: Prologue, 1-7, Epilogue 8, Core 9, Farewell 10); `plat_pages_area(areaOfMap)` loads the pages of the area before a map starts (startMap), a draw from a page that is not resident loads it before the next frame (`pagesDemand`, log `page N loaded on demand (area A, first drawn texel x,y)`). The need is derived statically, never from a TAS run: (1) map data: tilesets and decals are recorded for every map's area, including ones an earlier map had already packed (`Packer.touch`); (2) code: `tools/page_deps.py` scans source/*.inc + game.cpp (functions, structs, top-level statements; call graph; entity units <= 8 `E_` enums, dispatchers with `case E_X:` spans, fall-through labels; literals that are not draws are skipped: `die("..")`, generated audio tables, Overworld-only files; load tables `dsub.field = findSub(..)` and `texNames[T_COUNT]` belong to the units that mention the field / member; area-specific files and the `e<N>` endings by `FILE_AREAS` / `UNIT_AREAS`; runtime-only entity types (E_PAVEMENT, E_CARPART) go to the entity that spawns them) and writes `tools/page_deps.d/entity_assets.txt` (U = universal, F <areas> = area-specific code, <map entity name> = per entity); rerun it after changing code that draws atlas images; (3) dialogue portraits by the CH<n>_ / EP_ key of the dialogue that uses them; `AREA_OVERRIDES` for pt/credits (7), pt/final (8), ex/, wd/. `Packer._merge_masks` merges area sets while that lowers the sum of the squared per-area resident MB (dozens of tiny sets cost 64-row strips each): 38 pages instead of 68, atlas MB resident per area 16-26 (`romfs/pagebudget.txt`; regen.sh prints atlas + style pages against 52 MB - 14 MB). MAX_PAGES 96 is only the page table size. Style pages: a parallax texture whose opaque pixels are all white (Farewell's `mist`) is stored once and drawn with a flat tint (`_tint` in the .sty record, `Parallax::tintRGB`, additive keeps the squared alpha) instead of one baked 600x600 copy per colour: Farewell's style set went from 28 MB (7 pages) to 6 MB (identical pixels). Linear heap order at a map start (main_3ds.cpp `pagesRelease` / `pagesCommit`): free the previous style pages and the other areas' gameplay pages, import the style pages (4 MB blocks), then the area's atlas pages tallest first (the heap fragments: a 4 MB import failed with 9 MB free). Azahar (OpenGL) 2026-11-13, auto-start of maps 2,1,3,4,5,6,7,22,23,26: no page loaded on demand, no failed import, style skies visible; linear free in the room: Old Site 14.5 MB, Forsaken City 17.5, Temple 10.6, Core 13.0, Farewell 6.4, Summit 2.5 (10.9 MB free right after the atlas pages; area 7 is the tightest: 25.5 MB atlas + 8 MB style, Old 3DS not verified).
Translation details added 2026-11-12: Glitch c6 decoded; MagicGlow.xnb decoded (pre-shader taps (i+1)*pixel.y*direction, 17 bilinear taps, noise-distorted uv); snapshot:/game_10_inside_cafe measured with the real FMOD runtime (audio_render/snapshot_measure: env events 1-pole low-pass ~530 Hz, cafe_sign -20 dB, music/gameplay/ui unchanged) and implemented through the new `plat_snd_lowpass` (ndsp IIR mono filter) + the machine's sign SoundSource stop/play; `plat_rt_tris` (textured quads from a render target) for Rotate3D / Spiral / trail cells / SpeedRing sheet; TrailManager snapshots with a PlayerHair are baked into the 512x512 cell buffer.

Dialogue nodes 2026-11-14 (fix/dialogue-inline-tags, ASSET_FORMAT_VERSION 3): tools/ui_assets.py now ports Language.FromTxt exactly (all lines of a key joined, '[..]' anywhere -> {portrait ..}, {break} rule, whole-key {+KEY} inserts, '\#', text on the '=' line) and pages split at {break} with every command kept inline; textbox.cpp runs Portrait/Anchor/Trigger/Wait nodes in order like Textbox.RunRoutine (mid-line portrait change closes/reopens the box when sprite/side differ, sets voice + phone static) and wraps at the with-portrait width. Fixed: mid-line [PORTRAIT ..] leaking as text (CH2_BADELINE_INTRO, CH2_THEO_A, CH6_BOSS_START, 6 languages), multi-line {+KEY} inserts that were dropped (CH0_GRANNY tail, CH2_THEO_A_EXT, CH3_THEO_NEVER_MET/INTRODUCED/INTRO, CH6_THEO_SAY_SLEEP_CONFIRM, ...), trailing {trigger} events never firing, text on a key's '=' line. tests/dialog_nodes_test.py.

TalkComponent prompt 2026-11-15 (fix/talk-prompt, ASSET_FORMAT_VERSION 4): `source/ui/talkui.cpp` ports TalkComponent.TalkComponentUI (the floating hover/idle pin, hover/highlight and hover/resort pin with the Talk button glyph, slide 4/s, alpha 2/s, Wiggler(0.25, 4), Sin(timer*4)*12 bob, CubeOut/CubeInOut, hotspot_main / hotspot_note sfx), registered from `talkUpdate` (objects.cpp, Ent callers: Lookout, WaveDashTutorialMachine, Oshiro clutter) and the `Talker` table (cutscenes/npc.cpp: NPCs, InteractTriggers, the lobby bell, gravestone, vents) with each component's DrawAt. Art (`tb/hover/idle|highlight|resort`, `tb/controls/ns/*` at 1/6) comes from `tools/ui_assets.py`; the glyph is the first button bound to Talk (default Y). Atlases made before this change lack the art (no prompt), hence the format bump. Web converter: tools unchanged apart from ui_assets.py (already bundled); parity run over all 27 maps + aux.

## Passes that need a read-back of the current frame on the 3DS

citro3d runs its GPU queue at the end of the frame, so on its own `plat_rt_read` inside a frame returns an older transfer, not the picture just drawn. `GPU_READBACK` (on by default) runs the
queue and waits for it around each read-back, so these passes work; it is expensive (Reflection boss-19: the Original colour grade takes 54 ms a frame, 27 without it, New 2DS XL).
A build with `EXTRA=-DNO_GPU_READBACK` makes `plat_rt_read_current()` false again, and then the following are not drawn on the 3DS (the host harness still draws them; `NO_READBACK=1` mimics it):

- (restored 2026-11-26) the MagicGlow smoke of the heart poem and of the BreathingMinigame is drawn on the GPU (`plat_rt_glow`, 17 weighted passes): without the shader's per-pixel noise offset of the sample point; checked in the host and Azahar only.
- Distort: since 2026-11-26 everything runs on the GPU without read-back (`distort.cpp`, EFFECTS.md row 6); only the rect inputs (water, waterfalls, rumble, portal swirl, HeatWave) of a frame needing more than 4000 runs
  are left out. Combined with bursts or anxiety they are drawn as two passes (not the original's single blended map).
- the cross-channel colour grades (`bloom.cpp`: reflection, templevoid, golden, cold, feelingdown, credits, and any blend with one of them) are not applied; none, oldsite, hot and panicattack stay on the GPU.

## Render and loading switches

The Makefile defines `GPU_READBACK`, `TILE_VBO`, `SPINNER_VBO`, `PAGE_PREFETCH` and `WORKERS_CORE2` unless `EXTRA` holds `-DNO_<name>` (owner's choice, on by default since 2026-11-28). If a console build misbehaves, rebuild with `EXTRA="-DNO_GPU_READBACK -DNO_TILE_VBO -DNO_SPINNER_VBO -DNO_PAGE_PREFETCH -DNO_WORKERS_CORE2"` and add them back one at a time. Suspects first: `GPU_READBACK` (runs the GX queue through citro3d's private context in mid-frame), then `WORKERS_CORE2` on a New 3DS (textures, saves).

`GPU_MIDFRAME` (submitting draws to the GPU in the middle of a frame) is **off by default since 2026-12-03** (owner's choice); `EXTRA=-DGPU_MIDFRAME` turns it on. Measured on a New 2DS XL it loses frames in draw-heavy rooms, because the drain at the end of the frame makes the CPU wait for the whole GPU: Summit e-13 takes 26 ms with it and 17 ms without. Until 2026-12-03 this switch also carried the read-back, now `GPU_READBACK`.

## Local build 2 (3DS)

- Simplified Chinese uses the installed Steam dialogue and bitmap font. The small-text atlas stores the additional glyphs in A8 to fit the handheld's texture budget. Rebuild font.bin, font_hi.bin, gfx/font_hi.t3x and dialog_schinese.txt together. New profiles default to Chinese when available. The existing language indices are unchanged.
- The lower screen uses an alpine night scene and fixed map and statistics bands. Retry retains its touch bounds. Stereoscopic rendering is deferred.
- Host checks covered the language switch, dialogue layout, save loading and the initial room of every map. Hardware validation is pending.

## Local V3 test build (3DS)

- In play, the hardware depth slider offsets the backdrop up to three pixels per eye and the rear scenery up to one. The player, collision surfaces and HUD stay at screen depth. The effect reuses one canvas instead of running the game or rendering entities twice. The lower screen, menus and TAS remain monoscopic. Zero depth releases the extra targets. A failed allocation falls back to 2D.
- Lighting, bloom and WhiteBlock can require the scenery to stay on the gameplay plane. In stereo the sky is composited before the level effect pass. Some rooms can look flat (Summit a-00-intro with ambient or bloom on). Validate the actual depth, frame pacing and transitions on hardware.
- Set STEREO_DEPTH=0..1 on the host harness to capture a second eye alongside each gameplay shot as .right.ppm. Checked two frames per map across 27 starting rooms, plus half-depth and effect tests. The local installer and launcher use new banner/icon artwork outside the source tree.

## Local V3.2 test build

- V3.1 added stereo to upper-screen menus. V3.2 keeps the Retry button visually stable during dash hit-stop without allowing touch retries inside a freeze.
- Boot into the menu without preloading a gameplay room (HOST_MENU=1 for the desktop harness). The device loads textures in buffered reads, checks atlas files as needed, reuses identical backgrounds on restarts and allocates style textures before committing the area atlas. The background worker validates and decodes format 6 pages from a single open.
- New levels clear abandoned freeze and cassette states. For corner entries, project the player to the padded room instead of stepping up to 4096 pixels. As a port-specific fallback, after camera completion and 15 consecutive collision-blocked ticks with no progress, end the transition at the current location or use the nearest unblocked spawn if the player is outside or embedded.
- Tested on the host using 27 maps, 4 synthetic corner collisions, cold menu boot, input and stereo captures. Device SD throughput, background thread scheduling and real-world hangs remain unverified. The local oracle and TAS references are unavailable.

## V3.3 Build 10

- Menu text: append unrotated glyph quads directly to citro2d's frame buffers once its cached texture/mode state matches (any state change still goes through `C2D_DrawImage`); cache `TextMenu` layout until a value changes; resolve BMP glyphs through a direct lookup table; measure left-justified labels without a text scan. `activeDraw` uses a four-direction subpixel outline instead of the nine-copy ring. Host Options benchmark: 1639→931 draws, update 60→37 us and software-render time about 40→20 ms; Azahar idle Options build 5.58→2.69 ms, title 2.20→1.73 ms, chapter select 2.03→1.55 ms.
- Menu entry: index the dialogue file once at boot, prewarm portraits and language availability, and check language files by opening them without reading. The file-select load timing is logged as `file: loadSlots` in debug builds.
- Build 9 fixes a Build 8 regression where the save-select page was blank: preloading `OuiFileSelect::loadSlots()` in the Overworld constructor set `Loaded = true`, so `enter()` skipped adding the three slot entities to the scene. The constructor preload is removed; first entry again loads and adds the slots in the original order.
- Audio: reserve eight of the 24 DSP channels for SFX. Events above the 16-channel music budget (Mirror Temple's 12-track mirror theme, Farewell cassette rooms, Core's layered theme) collapse the least important/silent stereo stems to centred mono instead of consuming every channel or failing to start. SFX and music loader threads run on the New 3DS's second application core when available.
- Verified with the PC host build, the Azahar New 3DS profile build, and release 3DSX smoke checks. Build 10 playback was also sampled on hardware.
- Build 10 uses an independent music worker with triple buffering and cached ADPCM history. Normal shutdown writes stream counters to audio-stream.log.
