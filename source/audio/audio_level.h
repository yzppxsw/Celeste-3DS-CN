// audio_level.h - declarations from audio/audio_level.cpp that other modules use.
#pragma once

void prepareAmbience(int idx);
float clampedMap(float v, float a, float b, float lo = 0, float hi = 1);
