// input.h - declarations from core/input.cpp that other modules use.
#pragma once

extern float inPadX , inPadY;
struct Buttons {
	int moveX = 0, moveY = 0;
	bool jumpCheck = false, grabCheck = false;
	float talkBuffer = 0; bool talkNow = false, prevT = false;
	bool talkPressed() const { return talkBuffer > 0 || talkNow; }
	float jumpBuffer = 0, dashBuffer = 0, crouchBuffer = 0; // VirtualButton buffer, 0.08s (cleared on release)
	bool jumpNow = false, dashNow = false, crouchNow = false, dashHeld = false, crouchHeld = false; // dashHeld: Input.Dash.Check, crouchHeld: Input.CrouchDash.Check
	bool prevJ = false, prevD = false, prevJ2 = false, prevD2 = false, prevC = false;
	bool jumpPressed() const { return jumpBuffer > 0 || jumpNow; }
	bool dashConsumed = false, demoLast = false;
	bool dashPlain() const { return dashBuffer > 0 || dashNow; }   // Dash.Pressed
	bool crouchPlain() const { return crouchBuffer > 0 || crouchNow; } // CrouchDash.Pressed
	// Input.DashPressed / CrouchDashPressed (CrouchDashModes: Press = each button on its own, Hold = Dash while the Crouch Dash button is held)
	bool basicPressed() const { return !dashConsumed && (crouchDashModeSetting() == 1 ? dashPlain() && !crouchHeld : dashPlain()); }
	bool demoPressed() const { return !dashConsumed && (crouchDashModeSetting() == 1 ? dashPlain() && crouchHeld : crouchPlain()); }
	bool dashPressed() const { return basicPressed() || demoPressed(); } // the dash states test CrouchDashPressed || DashPressed
	void update(const Input &in0) {
		Input in = in0; if (in0.hasRaw) bindsApply(in); // gameplay actions from the binding table (TAS playback / the host have no raw buttons)
		moveX = (in.right ? 1 : 0) - (in.left ? 1 : 0); if (assists().MirrorMode) moveX = -moveX; // Input.MoveX.Inverted (MirrorMode)
		moveY = (in.down ? 1 : 0) - (in.up ? 1 : 0);
		jumpCheck = in.jump || in.jump2; grabCheck = grabModeCheck(in.grab); dashHeld = in.dash || in.dash2; crouchHeld = in.crouch;
		jumpBuffer -= DT; dashBuffer -= DT; crouchBuffer -= DT; dashConsumed = false;
		jumpNow = (in.jump && !prevJ) || (in.jump2 && !prevJ2); dashNow = (in.dash && !prevD) || (in.dash2 && !prevD2 && !in.hasRaw); crouchNow = in.crouch && !prevC;
		if (jumpNow) jumpBuffer = 0.08f;
		if (dashNow) dashBuffer = 0.08f;
		if (crouchNow) crouchBuffer = 0.08f;
		if (!in.jump && !in.jump2) jumpBuffer = 0;
		if (!in.dash && !in.dash2) dashBuffer = 0;
		if (!in.crouch) crouchBuffer = 0;
		bool tk = in.hasRaw ? in.talk : in.dash2; // Talk: Y by default (the TAS bit 128 is Talk / the second dash)
		talkBuffer -= DT; talkNow = tk && !prevT; if (talkNow) talkBuffer = 0.08f; if (!tk) talkBuffer = 0; prevT = tk;
		inPadX = in0.padAX; inPadY = in0.padAY;
		prevJ = in.jump; prevD = in.dash; prevJ2 = in.jump2; prevD2 = in.dash2; prevC = in.crouch;
	}
	void consumeJump() { jumpBuffer = 0; jumpNow = false; }
	void consumeDash() { dashBuffer = 0; dashNow = false; crouchBuffer = 0; crouchNow = false; } // Input.Dash.ConsumeBuffer + Input.CrouchDash.ConsumeBuffer
	void consumeDashPress() { demoLast = demoPressed(); dashConsumed = true; }
};
extern Buttons input;
extern float inLastAimX , inLastAimY;
void aimValue(float *ax, float *ay);
void getAimVector(int defaultFacing, float *ox, float *oy);
extern bool engDashAssistFreeze , engDashAssistFreezePress;
