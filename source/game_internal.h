// game_internal.h - everything the game modules share: the standard headers, the platform layer and every module header,
// in the order the modules build on each other.
#pragma once

#include <ctype.h>
#include <set>
#include <map>
#include <string_view>
#include <unordered_map>
#include <climits>
#include <list>
#include <string>
#include <algorithm>
#include <stdlib.h>
#ifdef __3DS__ // the 3DS has no environment: every getenv() debug hook (a libc call, with a lock, per pixel step / per entity) is always NULL there, so compile it out
#define getenv(n) ((char *)nullptr)
#endif
#include "platform/platform.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <vector>
#include <strings.h>
#include <memory>
#include <coroutine>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <functional>
#include <array>
#include <cstring>
#include <unordered_set>

#include "core/base.h"

#include "entities/clutter.h"
#include "audio/area_music.h"
void registerGameHooks(); // core/hooks.cpp: the cutscene starters / hooks / events of every module (game_init calls it first)
