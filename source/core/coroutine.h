// coroutine.h - declarations from core/coroutine.cpp that other modules use.
#pragma once

typedef float (*EaseFn)(float);
float easeLinear(float t);
float easeSineIn(float t);
float easeSineOut(float t);
float easeSineInOut(float t);
float easeQuadOut(float t);
float easeQuadInOut(float t);
float easeCubeIn(float t);
float easeCubeOut(float t);
float easeCubeInOut(float t);
float easeBackIn(float t);
float easeBackOut(float t);
float easeBigBackIn(float t);
float easeBigBackOut(float t);
float easeBounceOut(float t);
extern int updatingEnt;
enum { TW_PERSIST, TW_ONESHOT, TW_LOOPING, TW_YOYO_ONESHOT, TW_YOYO_LOOPING };
struct Tween {
	int mode = TW_PERSIST; EaseFn easer = easeLinear;
	float duration = 1.0f, timeLeft = 0, percent = 0, eased = 0;
	bool reverse = false, startedReversed = false, useRawDT = false;
	bool active = false, inList = false, pendingFirst = false;
	int lastUpdateFrame = -1; // one component update per frame (pool slots can be referenced by several owners)
	std::function<void(Tween &)> onUpdate, onComplete, onStart;

	void init(int m, EaseFn e, float dur, bool start); // Tween.Create
	void start(bool rev);                                // Component.Add runs separately (add below)
	void start() { start(false); }
	void stop() { active = false; }
	void add(int owner); // ComponentList.Add: added during the owner's update -> first update next frame
	void update();
};
extern std::deque<Tween> tweens;
int tweenAlloc();
struct Coro {
	struct promise_type {
		float wait = 0;
		bool useRawDT = false;
		int waitTweenIdx = -1; // Coroutine peeking `tween.Wait()` (an IEnumerator child)
		Coro *nested = nullptr; // a pushed child enumerator (sub coroutine)
		std::suspend_always initial_suspend() noexcept { return {}; }
		std::suspend_always final_suspend() noexcept { return {}; }
		void return_void() {}
		void unhandled_exception() {}
		Coro get_return_object();
	};

	std::coroutine_handle<promise_type> h{}, pendingDestroy{}, executing{};
	bool active = false, finished = false, discardNext = false; // 'ended'

	Coro() = default;
	Coro(std::coroutine_handle<promise_type> hh): h(hh) {}
	Coro(Coro &&o) noexcept : h(o.h), active(o.active), finished(o.finished), discardNext(o.discardNext) { o.h = {}; o.active = false; }
	Coro &operator=(Coro &&o) noexcept {
		if (this == &o) return *this;
		destroy();
		h = o.h; active = o.active; finished = o.finished; discardNext = o.discardNext;
		o.h = {}; o.active = false;
		return *this;
	}
	// copy = inert: coroutine frames cannot be duplicated (harness snapshots)
	Coro(const Coro &) {}
	Coro &operator=(const Coro &) { destroy(); return *this; }
	~Coro() { destroy(); }

	static void destroyFrame(std::coroutine_handle<promise_type> hh) {
		if (hh.promise().nested) { delete hh.promise().nested; hh.promise().nested = nullptr; }
		hh.destroy();
	}
	void destroy() {
		if (h) {
			if (h == executing) pendingDestroy = h; // destroying the frame that is running: after it suspends
			else destroyFrame(h);
			h = {};
		}
		active = false; finished = false; discardNext = false;
	}
	void start(Coro &&next) { // Add(new Coroutine(handler()))
		*this = std::move(next);
		if (h) { h.promise().wait = 0; h.promise().useRawDT = false; h.promise().waitTweenIdx = -1; h.promise().nested = nullptr; }
		active = true;
	}
	void cancel() { // Coroutine.Cancel
		destroy();
		active = false; finished = true; discardNext = true;
	}
	void replace(Coro &&next) { // Coroutine.Replace: active, not finished, waitTimer 0, ended
		destroy();
		h = next.h; next.h = {};
		active = true; finished = false; discardNext = true;
		if (h) { h.promise().wait = 0; h.promise().useRawDT = false; h.promise().waitTweenIdx = -1; h.promise().nested = nullptr; }
	}
	void update() {
		if (!h || h.done()) return;
		discardNext = false; // ended = false at the top of Update
		promise_type &pr = h.promise();
		if (pr.nested) { // enumerators.Peek() is a pushed child: step it; the parent resumes the frame after it ends
			pr.nested->update();
			if (pr.nested->finished) { delete pr.nested; pr.nested = nullptr; }
			return; // (whether the child is done or not, the parent does not run this frame)
		}
		if (pr.waitTweenIdx >= 0) { // the child is `Tween.Wait()`: while (tween.Active) yield null
			if (tweens[pr.waitTweenIdx].active) return;
			pr.waitTweenIdx = -1;
			return; // the child pops this frame; the parent resumes next frame
		}
		if (pr.wait > 0.0f) { pr.wait -= (pr.useRawDT ? RAW_DT : DT); return; }
		executing = h;
		h.resume(); // MoveNext
		executing = {};
		if (pendingDestroy) { if (pendingDestroy != h) destroyFrame(pendingDestroy); pendingDestroy = {}; }
		if (discardNext) return; // replaced/cancelled from inside this step
		if (h.done()) { active = false; finished = true; destroyFrame(h); h = {}; } // Finished + RemoveSelf
	}
};
extern std::deque<Coro> coros;
int coroAlloc();
void componentsClear();
struct FrameAwaiter { // yield return null
	bool await_ready() const noexcept { return false; }
	void await_suspend(std::coroutine_handle<Coro::promise_type>) const noexcept {}
	void await_resume() const noexcept {}
};
FrameAwaiter waitFrame();
struct SecondsAwaiter { // yield return <float>
	float t;
	bool await_ready() const noexcept { return false; }
	void await_suspend(std::coroutine_handle<Coro::promise_type> h) const noexcept { h.promise().wait = t; if (getenv("GATEDBG")) fprintf(stderr, "cwait f%d t=%.3f\n", frameCounter + 59, t); }
	void await_resume() const noexcept {}
};
SecondsAwaiter waitSeconds(float t);
struct TweenWaitAwaiter { // yield return tween.Wait()
	int idx;
	bool await_ready() const noexcept { return false; }
	void await_suspend(std::coroutine_handle<Coro::promise_type> h) const noexcept { h.promise().waitTweenIdx = idx; }
	void await_resume() const noexcept {}
};
TweenWaitAwaiter tweenWait(int twIdx);
Coro tweenWaitRoutine(int twIdx);
struct SubAwaiter { // yield return <IEnumerator>
	Coro child;
	bool await_ready() noexcept { return false; }
	void await_suspend(std::coroutine_handle<Coro::promise_type> h) noexcept { h.promise().nested = new Coro(std::move(child)); }
	void await_resume() noexcept {}
};
SubAwaiter sub(Coro &&c);
