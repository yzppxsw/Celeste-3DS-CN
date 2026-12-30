#pragma once
#include <stdio.h>

#define PERF_DIR "sdmc:/3ds/celeste3ds/logs"
#define AUDIO_LOG PERF_DIR "/audio-stream.log"
#define AUDIO_EXIT_LOG PERF_DIR "/audio-exit.log"
void writePerfHeader(FILE *f);

struct PerfScene {
	unsigned frame, loadSerial;
	int map, room;
	const char *phase;
};
PerfScene perfScene();
