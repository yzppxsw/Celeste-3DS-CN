#pragma once
#include <stdio.h>

#define PERF_DIR "sdmc:/3ds/celeste3ds/logs"
#define AUDIO_LOG PERF_DIR "/audio-stream.log"
void writePerfHeader(FILE *f);
