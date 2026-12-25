// ch5.h - declarations from cutscenes/ch5.cpp that other modules use.
#pragma once

void theoEntranceRoom();
bool theoMirrorTick();
void theoMirrorRoom();
extern float phonePlayerTarget;
struct EvilSt { std::vector<std::pair<float, float>> nodes; bool moved = false; };
extern std::shared_ptr<EvilSt> evilSt;
void evilRoom();
extern int seeTheoIndex;
Coro cs05Reflection1();
void cs05Reflection1End(bool);
void mpTick();
void mpHud();
void mpSwirlStep();
void mpSwirlReset();
extern float mpDistortionFade;
