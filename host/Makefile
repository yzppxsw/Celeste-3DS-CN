# host/Makefile - the PC test harness (host/host): the game modules + host/main_host.cpp, built like the 3DS game
# but against the host platform layer in main_host.cpp. Incremental: only changed modules are recompiled.
#   make -C host -j8            build host/host
#   make -C host OUT=/tmp/h     build somewhere else
#   make -C host OPT=-O0        other optimisation level (objects go to their own folder)
#   make -C host JUMBO=1        all game modules as one translation unit (like the 3DS release build)
OPT	?= -O1
OUT	?= host
CXXFLAGS := $(OPT) -std=gnu++20 -fcoroutines -I../source
empty	:=
space	:= $(empty) $(empty)
OBJDIR	:= obj$(subst -,_,$(subst $(space),,$(OPT)))$(if $(filter 1,$(JUMBO)),_jumbo)
ifeq ($(JUMBO),1)
SRCS	:= $(OBJDIR)/game_jumbo.cpp
GAME_OBJS := $(OBJDIR)/game_jumbo.o
else
SRCS	:= $(addprefix ../source/,$(shell grep -v '^\#' ../source/modules.txt))   # the module list, in dependency order
GAME_OBJS := $(patsubst ../source/%.cpp,$(OBJDIR)/%.o,$(SRCS))
endif
# main_host.o links first: its globals (render targets, textures) are constructed before the game's and destroyed after
# them, as in the old two-file build (game globals such as the backdrops free render targets in their destructors).
OBJS	:= $(OBJDIR)/main_host.o $(GAME_OBJS)

$(OUT): $(OBJS)
	$(CXX) -o $@ $^

$(OBJDIR)/game_jumbo.cpp: ../source/modules.txt
	@mkdir -p $(OBJDIR)
	sed -e '/^#/d' -e 's|.*|#include "&"|' $< > $@

$(OBJDIR)/game_jumbo.o: $(OBJDIR)/game_jumbo.cpp
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(OBJDIR)/%.o: ../source/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(OBJDIR)/main_host.o: main_host.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

clean:
	rm -rf obj_* host

.PHONY: clean
-include $(OBJS:.o=.d)
