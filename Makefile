#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITARM)/3ds_rules

#---------------------------------------------------------------------------------
# TARGET is the name of the output
# BUILD is the directory where object files & intermediate files will be placed
# SOURCES is a list of directories containing source code
# DATA is a list of directories containing data files
# INCLUDES is a list of directories containing header files
# GRAPHICS is a list of directories containing graphics files
# GFXBUILD is the directory where converted graphics files will be placed
#   If set to $(BUILD), it will statically link in the converted
#   files as if they were data files.
#
# NO_SMDH: if set to anything, no SMDH file is generated.
# ROMFS is the directory which contains the RomFS, relative to the Makefile (Optional)
# APP_TITLE is the name of the app stored in the SMDH file (Optional)
# APP_DESCRIPTION is the description of the app stored in the SMDH file (Optional)
# APP_AUTHOR is the author of the app stored in the SMDH file (Optional)
# ICON is the filename of the icon (.png), relative to the project folder.
#   If not set, it attempts to use one of the following (in this order):
#     - <Project name>.png
#     - icon.png
#     - <libctru folder>/default_icon.png
#---------------------------------------------------------------------------------
TARGET		:=	celeste3ds
BUILD		:=	build
# the game modules (one translation unit per .cpp) and the 3DS platform layer; see source/README.md
GAME_MODULES	:=	source/core source/entities source/cutscenes source/ui source/render source/audio
SOURCES		:=	$(GAME_MODULES) source/platform
DATA		:=	data
INCLUDES	:=	include source
GRAPHICS	:=	gfx
#GFXBUILD	:=	$(BUILD)
# make ROMFS= builds the asset-free CIA variant: no RomFs, gfx/ must hold no .t3s
ROMFS		:=	romfs
GFXBUILD	:=	$(if $(ROMFS),$(ROMFS),$(BUILD))/gfx

#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------
ARCH	:=	-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft

# tools/ASSET_LIMITS (KEY=value lines): the page table size and linear heap the game is built with; tools/asset_budget.py checks every converted set against the same numbers
assetlimit = $(shell sed -n 's/^$(1)=\([0-9][0-9]*\).*/\1/p' $(TOPDIR)/tools/ASSET_LIMITS)

CFLAGS	:=	-g -Wall -O2 -fno-math-errno -mword-relocations \
			-ffunction-sections \
			$(ARCH)

# make REMOTE=1: the hardware test build (the ctr-hwtest repo, HWLINK): the debug tooling, the real bottom screen and the network link. Never in a release.
ifeq ($(REMOTE),1)
HWLINK	?=	$(TOPDIR)/../ctr-hwtest
CFLAGS	+=	-DCELESTE_REMOTE -DCELESTE_DEBUG -DCELESTE_REAL_BOTTOM -I$(HWLINK)/console -I$(HWLINK)/out/include
endif

CFLAGS	+=	$(INCLUDE) -D__3DS__ -DASSET_FORMAT_VERSION=$(shell cat $(TOPDIR)/tools/ASSET_FORMAT_VERSION) -DASSET_MAX_PAGES=$(call assetlimit,MAX_PAGES) -DASSET_STYLE_RESERVE=$(call assetlimit,STYLE_RESERVE) -DASSET_LINEAR_MB=$(call assetlimit,LINEAR_HEAP_MB) $(if $(DEBUG),-DCELESTE_DEBUG) $(EXTRA)
# On unless EXTRA holds -DNO_<name>, e.g. EXTRA=-DNO_TILE_VBO (owner's choice 2026-11-28):
# GPU_READBACK read-back of a render target inside a frame, TILE_VBO / SPINNER_VBO static vertex buffers, PAGE_PREFETCH room pages loaded ahead, WORKERS_CORE2 loader / save threads on a New 3DS's core 2
SWITCHES	:=	GPU_READBACK TILE_VBO SPINNER_VBO PAGE_PREFETCH WORKERS_CORE2
CFLAGS	+=	$(foreach s,$(SWITCHES),$(if $(filter -DNO_$(s),$(EXTRA)),,-D$(s)))
# Off unless asked for: EXTRA=-DGPU_MIDFRAME hands draws to the GPU in the middle of a frame. Slower on a New 2DS XL (Summit e-13: 26 ms with it, 17 without; owner's choice 2026-12-03).

CXXFLAGS	:= $(CFLAGS) -fno-exceptions -std=gnu++20 -fcoroutines

ASFLAGS	:=	-g $(ARCH)
LDFLAGS	=	-specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)
ifeq ($(REMOTE),1)
LDFLAGS	+=	-Wl,--wrap=svcBreak,--wrap=abort
endif

# Audio backend: default is plain libctru ndsp with the user's own sdmc:/3ds/dspfirm.cdc (dump it with DSP1 homebrew).
# AUDIO=opendsp builds against the OpenDSP replacement firmware instead (no dump needed; the old default, kept as a fallback).
ifeq ($(AUDIO),opendsp)
CFLAGS	+= -DAUDIO_OPENDSP
CXXFLAGS += -DAUDIO_OPENDSP
LIBS	:= -lcitro2d -lcitro3d -lopendsp -lctru -lm
else
LIBS	:= -lcitro2d -lcitro3d -lctru -lm
endif

#---------------------------------------------------------------------------------
# list of directories containing libraries, this must be the top level containing
# include and lib
#---------------------------------------------------------------------------------
LIBDIRS	:= $(PORTLIBS) $(CTRULIB)


#---------------------------------------------------------------------------------
# no real need to edit anything past this point unless you need to add additional
# rules for different file extensions
#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export OUTPUT	:=	$(CURDIR)/$(TARGET)
export TOPDIR	:=	$(CURDIR)

export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
			$(foreach dir,$(GRAPHICS),$(CURDIR)/$(dir)) \
			$(foreach dir,$(DATA),$(CURDIR)/$(dir))

export DEPSDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
# The game modules come from source/modules.txt (their dependency order; the host build and JUMBO=1 use the same list).
# Link order = static construction order (destruction runs backwards): audio_3ds, the game modules, main_3ds, as in the
# old audio_3ds / game / main_3ds build, so no game global outlives the platform objects its destructor uses.
GAME_CPPFILES	:=	$(notdir $(shell grep -v '^\#' $(TOPDIR)/source/modules.txt))
# JUMBO=1 (release builds: packaging/ passes it): every game module in one translation unit, game_jumbo.cpp (generated in
# build/ from modules.txt), so the compiler can inline across modules as the old single-file build did
ifeq ($(JUMBO),1)
GAME_CPPFILES	:=	game_jumbo.cpp
endif
CPPFILES	:=	$(filter audio_3ds.cpp,$(CPPFILES)) $(GAME_CPPFILES) $(filter main_3ds.cpp,$(CPPFILES))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
PICAFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.v.pica)))
ifneq ($(MTN_DIAG_BUILD),1)
PICAFILES	:=	$(filter-out mountain_diag.v.pica mountain_diag2.v.pica,$(PICAFILES))
endif
SHLISTFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.shlist)))
GFXFILES	:=	$(foreach dir,$(GRAPHICS),$(notdir $(wildcard $(dir)/*.t3s)))
BINFILES	:=	$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))

#---------------------------------------------------------------------------------
# use CXX for linking C++ projects, CC for standard C
#---------------------------------------------------------------------------------
ifeq ($(strip $(CPPFILES)),)
#---------------------------------------------------------------------------------
	export LD	:=	$(CC)
#---------------------------------------------------------------------------------
else
#---------------------------------------------------------------------------------
	export LD	:=	$(CXX)
#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------

#---------------------------------------------------------------------------------
ifeq ($(GFXBUILD),$(BUILD))
#---------------------------------------------------------------------------------
export T3XFILES :=  $(GFXFILES:.t3s=.t3x)
#---------------------------------------------------------------------------------
else
#---------------------------------------------------------------------------------
export ROMFS_T3XFILES	:=	$(patsubst %.t3s, $(GFXBUILD)/%.t3x, $(GFXFILES))
export T3XHFILES		:=	$(patsubst %.t3s, $(BUILD)/%.h, $(GFXFILES))
#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------

export OFILES_SOURCES 	:=	$(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)

export OFILES_BIN	:=	$(addsuffix .o,$(BINFILES)) \
			$(PICAFILES:.v.pica=.shbin.o) $(SHLISTFILES:.shlist=.shbin.o) \
			$(addsuffix .o,$(T3XFILES))

export OFILES := $(OFILES_BIN) $(OFILES_SOURCES)

export HFILES	:=	$(PICAFILES:.v.pica=_shbin.h) $(SHLISTFILES:.shlist=_shbin.h) \
			$(addsuffix .h,$(subst .,_,$(BINFILES))) \
			$(GFXFILES:.t3s=.h)

export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
			$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
			-I$(CURDIR)/$(BUILD)

export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)

export _3DSXDEPS	:=	$(if $(NO_SMDH),,$(OUTPUT).smdh)

ifeq ($(strip $(ICON)),)
	icons := $(wildcard *.png)
	ifneq (,$(findstring $(TARGET).png,$(icons)))
		export APP_ICON := $(TOPDIR)/$(TARGET).png
	else
		ifneq (,$(findstring icon.png,$(icons)))
			export APP_ICON := $(TOPDIR)/icon.png
		endif
	endif
else
	export APP_ICON := $(TOPDIR)/$(ICON)
endif

ifeq ($(strip $(NO_SMDH)),)
	export _3DSXFLAGS += --smdh=$(CURDIR)/$(TARGET).smdh
endif

ifneq ($(ROMFS),)
	export _3DSXFLAGS += --romfs=$(CURDIR)/$(ROMFS)
endif

.PHONY: all clean

#---------------------------------------------------------------------------------
all: $(BUILD) $(GFXBUILD) $(DEPSDIR) $(ROMFS_T3XFILES) $(T3XHFILES)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

$(BUILD):
	@mkdir -p $@

ifneq ($(GFXBUILD),$(BUILD))
$(GFXBUILD):
	@mkdir -p $@
endif

ifneq ($(DEPSDIR),$(BUILD))
$(DEPSDIR):
	@mkdir -p $@
endif

#---------------------------------------------------------------------------------
clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).3dsx $(OUTPUT).smdh $(TARGET).elf $(GFXBUILD)

#---------------------------------------------------------------------------------
$(GFXBUILD)/%.t3x	$(BUILD)/%.h	:	%.t3s
#---------------------------------------------------------------------------------
	@echo $(notdir $<)
	@tex3ds -i $< -H $(BUILD)/$*.h -d $(DEPSDIR)/$*.d -o $(GFXBUILD)/$*.t3x

#---------------------------------------------------------------------------------
else

#---------------------------------------------------------------------------------
# main targets
#---------------------------------------------------------------------------------
$(OUTPUT).3dsx	:	$(OUTPUT).elf $(_3DSXDEPS)

$(OFILES_SOURCES) : $(HFILES)

# ASSET_FORMAT_VERSION / ASSET_MAX_PAGES / ... reach the compiler as -D flags read from these files at make time; without this dependency an incremental build keeps the
# old values compiled in (the released CIA then asks for an outdated asset format). Any change to them rebuilds every object.
$(OFILES_SOURCES) : $(TOPDIR)/tools/ASSET_FORMAT_VERSION $(TOPDIR)/tools/ASSET_LIMITS

# The release script supplies the title label and CIA build number as compiler definitions.
game_jumbo.o main_3ds.o : $(TOPDIR)/packaging/build.sh

$(OUTPUT).elf	:	$(OFILES)

# JUMBO=1: the game modules included one after the other, in source/modules.txt order
game_jumbo.cpp	:	$(TOPDIR)/source/modules.txt
	@sed -e 's/\r$$//' -e '/^#/d' -e 's|.*|#include "&"|' $< > $@

#---------------------------------------------------------------------------------
# you need a rule like this for each extension you use as binary data
#---------------------------------------------------------------------------------
%.bin.o	%_bin.h :	%.bin
#---------------------------------------------------------------------------------
	@echo $(notdir $<)
	@$(bin2o)

#---------------------------------------------------------------------------------
.PRECIOUS	:	%.t3x %.shbin
#---------------------------------------------------------------------------------
%.t3x.o	%_t3x.h :	%.t3x
#---------------------------------------------------------------------------------
	$(SILENTMSG) $(notdir $<)
	$(bin2o)

#---------------------------------------------------------------------------------
%.shbin.o %_shbin.h : %.shbin
#---------------------------------------------------------------------------------
	$(SILENTMSG) $(notdir $<)
	$(bin2o)

-include $(DEPSDIR)/*.d

#---------------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------------
