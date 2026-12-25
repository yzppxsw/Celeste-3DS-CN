// coroutine.cpp - Monocle Ease / Tween / Coroutine for the port.
//
// Ports of Monocle/Ease.cs, Monocle/Tween.cs and Monocle/Coroutine.cs (the
// versions embedded in Celeste 1.4) on top of C++20 coroutines. The exact
// float operation order of the C# code is preserved (the C# code computes
// Math.Cos/Sin/Pow in double and casts back to float).
//
// Semantics notes (all taken from the decomp, do not "simplify"):
// - Coroutine.Update: `ended = false; if (waitTimer > 0) waitTimer -= dt; else
//   MoveNext()`. Yielding a float/int sets waitTimer (seconds). Yielding an
//   IEnumerator pushes it: the child's first step comes the frame after the
//   yield and the parent resumes the frame after the child finished.
//   Update() runs steps once per frame; a coroutine added while its owner is
//   updating first runs the next frame (ComponentList Add-lock).
// - StateMachine uses one persistent Coroutine, Replace()d on state change:
//   Replace() sets ended, so a routine that replaces itself (StateMachine.State
//   set from inside) is discarded after its current step; a Replace from
//   outside runs the new routine the same frame.
// - Tween.Update: TimeLeft -= dt; Percent = max(0,TimeLeft)/Duration; if
//   (!Reverse) Percent = 1 - Percent; Eased = Easer(Percent); OnUpdate; on
//   TimeLeft <= 0: OnComplete + mode switch (Oneshot removes, Looping restarts
//   with the same direction, Yoyo* flip).
//
// Component pools: tweens/coros are owned by rooms (the player owns its own
// via player member slots). componentsClear() frees them on room load. The
// harness snapshot copies Tween state fully; coroutine frames cannot be
// copied, so restored entity coroutines are inert (only the resync search
// tool is affected).
#include "game_internal.h"

// ------------------------------------------------------------------ Ease (Ease.cs)

float easeLinear(float t) { return t; }

float easeSineIn(float t) { return 0.0f - (float)cos((double)((float)M_PI / 2.0f * t)) + 1.0f; } // 1f - Cos(PI/2*t), PI cast to float first
float easeSineOut(float t) { return (float)sin((double)((float)M_PI / 2.0f * t)); }
float easeSineInOut(float t) { return (0.0f - (float)cos((double)((float)M_PI * t))) / 2.0f + 0.5f; }

static float easeQuadIn(float t) { return t * t; }
float easeQuadOut(float t) { float u = 1.0f - t; return 1.0f - u * u; } // Invert(QuadIn)
float easeQuadInOut(float t) { return !(t <= 0.5f) ? easeQuadOut(t * 2.0f - 1.0f) / 2.0f + 0.5f : easeQuadIn(t * 2.0f) / 2.0f; } // Follow

float easeCubeIn(float t) { return t * t * t; }
float easeCubeOut(float t) { float u = 1.0f - t; return 1.0f - u * u * u; }
float easeCubeInOut(float t) { return !(t <= 0.5f) ? easeCubeOut(t * 2.0f - 1.0f) / 2.0f + 0.5f : easeCubeIn(t * 2.0f) / 2.0f; }

static float easeQuintIn(float t) { return t * t * t * t * t; }
static float easeQuintOut(float t) { float u = 1.0f - t; return 1.0f - u * u * u * u * u; }
static float easeQuintInOut(float t) { return !(t <= 0.5f) ? easeQuintOut(t * 2.0f - 1.0f) / 2.0f + 0.5f : easeQuintIn(t * 2.0f) / 2.0f; }

static float easeExpoIn(float t) { return (float)pow(2.0, (double)(10.0f * (t - 1.0f))); }
static float easeExpoOut(float t) { float u = 1.0f - t; return 1.0f - (float)pow(2.0, (double)(10.0f * (u - 1.0f))); } // Invert(ExpoIn)
static float easeExpoInOut(float t) { return !(t <= 0.5f) ? easeExpoOut(t * 2.0f - 1.0f) / 2.0f + 0.5f : easeExpoIn(t * 2.0f) / 2.0f; }

float easeBackIn(float t) { return t * t * (2.70158f * t - 1.70158f); }
float easeBackOut(float t) { float u = 1.0f - t; return 1.0f - u * u * (2.70158f * u - 1.70158f); }
static float easeBackInOut(float t) { return !(t <= 0.5f) ? easeBackOut(t * 2.0f - 1.0f) / 2.0f + 0.5f : easeBackIn(t * 2.0f) / 2.0f; }

float easeBigBackIn(float t) { return t * t * (4.0f * t - 3.0f); }
float easeBigBackOut(float t) { float u = 1.0f - t; return 1.0f - u * u * (4.0f * u - 3.0f); }
static float easeBigBackInOut(float t) { return !(t <= 0.5f) ? easeBigBackOut(t * 2.0f - 1.0f) / 2.0f + 0.5f : easeBigBackIn(t * 2.0f) / 2.0f; }

static float easeElasticIn(float t) { float n = t * t, n2 = n * t; return 33.0f * n2 * n + -59.0f * n * n + 32.0f * n2 + -5.0f * n; }
static float easeElasticOut(float t) { float n = t * t, n2 = n * t; return 33.0f * n2 * n + -106.0f * n * n + 126.0f * n2 + -67.0f * n + 15.0f * t; }
static float easeElasticInOut(float t) { return !(t <= 0.5f) ? easeElasticOut(t * 2.0f - 1.0f) / 2.0f + 0.5f : easeElasticIn(t * 2.0f) / 2.0f; }

static float easeBounceIn(float t) {
	t = 1.0f - t;
	if (t < 0.36363637f) return 1.0f - 7.5625f * t * t;
	if (t < 0.72727275f) return 1.0f - (7.5625f * (t - 0.54545456f) * (t - 0.54545456f) + 0.75f);
	return t < 0.90909094f ? 1.0f - (7.5625f * (t - 0.8181818f) * (t - 0.8181818f) + 0.9375f) : 1.0f - (7.5625f * (t - 21.0f / 22.0f) * (t - 21.0f / 22.0f) + 63.0f / 64.0f);
}
float easeBounceOut(float t) {
	if (t < 0.36363637f) return 7.5625f * t * t;
	if (t < 0.72727275f) return 7.5625f * (t - 0.54545456f) * (t - 0.54545456f) + 0.75f;
	return t < 0.90909094f ? 7.5625f * (t - 0.8181818f) * (t - 0.8181818f) + 0.9375f : 7.5625f * (t - 21.0f / 22.0f) * (t - 21.0f / 22.0f) + 63.0f / 64.0f;
}
static float easeBounceInOut(float t) {
	if (t < 0.5f) {
		t = 1.0f - t * 2.0f;
		if (t < 0.36363637f) return (1.0f - 7.5625f * t * t) / 2.0f;
		if (t < 0.72727275f) return (1.0f - (7.5625f * (t - 0.54545456f) * (t - 0.54545456f) + 0.75f)) / 2.0f;
		if (t < 0.90909094f) return (1.0f - (7.5625f * (t - 0.8181818f) * (t - 0.8181818f) + 0.9375f)) / 2.0f;
		return (1.0f - (7.5625f * (t - 21.0f / 22.0f) * (t - 21.0f / 22.0f) + 63.0f / 64.0f)) / 2.0f;
	}
	t = t * 2.0f - 1.0f;
	if (t < 0.36363637f) return 7.5625f * t * t / 2.0f + 0.5f;
	if (t < 0.72727275f) return (7.5625f * (t - 0.54545456f) * (t - 0.54545456f) + 0.75f) / 2.0f + 0.5f;
	return t < 0.90909094f ? (7.5625f * (t - 0.8181818f) * (t - 0.8181818f) + 0.9375f) / 2.0f + 0.5f : (7.5625f * (t - 21.0f / 22.0f) * (t - 21.0f / 22.0f) + 63.0f / 64.0f) / 2.0f + 0.5f;
}

// ------------------------------------------------------------------ component pools
// The entity component lists are flat structs updated explicitly by each
// entity's update function, in the order the C# components were added. Pool
// slots keep addresses stable (deque) and are referenced by index.
int updatingEnt = -1; // entity whose update is running (-1: none, -2: the player)

std::deque<Tween> tweens;

int tweenAlloc() {
	for (size_t i = 0; i < tweens.size(); i++)
		if (!tweens[i].inList && !tweens[i].active) { tweens[i] = Tween(); return (int)i; }
	tweens.emplace_back();
	return (int)tweens.size() - 1;
}

void Tween::init(int m, EaseFn e, float dur, bool start) {
	if (dur <= 0.0f) dur = 1E-06f;
	useRawDT = false; mode = m; easer = e; duration = dur;
	timeLeft = 0; percent = 0; active = false; inList = false; pendingFirst = false;
	reverse = false; startedReversed = false;
	if (start) this->start();
}

void Tween::add(int owner) {
	inList = true;
	pendingFirst = (updatingEnt == owner);
}

void Tween::start(bool rev) {
	reverse = rev; startedReversed = rev;
	timeLeft = duration;
	percent = rev ? 1.0f : 0.0f;
	eased = percent;
	active = true;
	if (onStart) onStart(*this);
}

void Tween::update() {
	if (lastUpdateFrame == frameCounter) return; // the slot may still be referenced by a previous owner: update once per frame
	lastUpdateFrame = frameCounter;
	if (pendingFirst) { pendingFirst = false; return; } // added during this component pass: first update next frame
	if (!active) return;
	timeLeft -= (useRawDT ? RAW_DT : DT);
	percent = fmaxf(0.0f, timeLeft) / duration;
	if (!reverse) percent = 1.0f - percent;
	eased = easer ? easer(percent) : percent;
	if (onUpdate) onUpdate(*this);
	if (!(timeLeft <= 0.0f)) return;
	timeLeft = 0.0f;
	if (onComplete) onComplete(*this);
	switch (mode) {
	case TW_PERSIST: active = false; break;
	case TW_ONESHOT: active = false; inList = false; break; // RemoveSelf
	case TW_LOOPING: start(reverse); break;
	case TW_YOYO_ONESHOT:
		if (reverse == startedReversed) { start(!reverse); startedReversed = !reverse; }
		else { active = false; inList = false; }
		break;
	case TW_YOYO_LOOPING: start(!reverse); break;
	}
}

Coro Coro::promise_type::get_return_object() {
	// The frame's memory can be recycled by the allocator: do not rely on the
	// member initializers of promise_type, zero the fields explicitly here
	// (this runs once per created frame, before any body code).
	wait = 0; useRawDT = false; waitTweenIdx = -1; nested = nullptr;
	return Coro(std::coroutine_handle<promise_type>::from_promise(*this));
}

std::deque<Coro> coros;

int coroAlloc() {
	for (size_t i = 0; i < coros.size(); i++) if (!coros[i].h && !coros[i].active) {
		if (getenv("GATEDBG")) fprintf(stderr, "calloc f%d ret=%d size=%d (reuse h=0 act=0)\n", frameCounter + 59, (int)i, (int)coros.size());
		return (int)i;
	}
	coros.emplace_back();
	if (getenv("GATEDBG")) fprintf(stderr, "calloc f%d ret=%d size=%d (new)\n", frameCounter + 59, (int)coros.size() - 1, (int)coros.size());
	return (int)coros.size() - 1;
}

void componentsClear() { coros.clear(); tweens.clear(); } // room load (the player's slots live in player)

// ------------------------------------------------------------------ coroutine awaits
FrameAwaiter waitFrame() { return {}; }

SecondsAwaiter waitSeconds(float t) { return {t}; }

TweenWaitAwaiter tweenWait(int twIdx) { return {twIdx}; }
Coro tweenWaitRoutine(int twIdx) { while (twIdx >= 0 && tweens[twIdx].active) co_await waitFrame(); } // Tween.Wait()

SubAwaiter sub(Coro &&c) { return SubAwaiter{std::move(c)}; }
