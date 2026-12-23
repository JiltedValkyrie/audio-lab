# Audio Lab: Dreamcast audio demo and test programs; APP picks one (main, t0_lock, knock,
# knock_screen_app, game_app). Build with tools/build.ps1, which sets up the KOS environment from
# config/config.local. No literal paths here.
# Dependencies: python tools/fresh_deps.py --ensure clones SH4ZAM, SH4DER-PVR, KATAM4RI at their pins into third_party/ (git-ignored).
# KOSMOS Maths (third_party/kosmaths, header only, MATHFLAGS adds its include) is not cloned by fresh_deps: it comes from git submodule update --init third_party/kosmaths.
# PROJECT names the ELF (build/$(PROJECT).elf). build.ps1 passes PORT_NAME from config/config.local.
ifndef KOS_BASE
$(error KOS_BASE not set. Use tools/build.ps1)
endif
# ABI guard: environ.sh silently falls back to -m4-single-only when sh-elf-gcc cannot run at source time (MinGW DLLs not on PATH). That build is slower and hid a compiler crash in dc-halo. Refuse it.
ifneq ($(findstring -m4-single-only,$(KOS_CFLAGS)),)
$(error KOS_CFLAGS has -m4-single-only, not the image ABI -m4-single: put MinGW bin and KOS_CC_BASE/bin on PATH before sourcing environ.sh)
endif
# Release KOS: environ.sh should add -DNDEBUG -DDBGLOG_DISABLED (KOS asserts and debug log off) and rebuild KOS once with them (docs/PERFORMANCE.md).
ifeq ($(findstring -DNDEBUG,$(KOS_CFLAGS)),)
$(warning KOS_CFLAGS lacks -DNDEBUG -DDBGLOG_DISABLED: KOS asserts and debug log stay on, slower image. See docs/PERFORMANCE.md)
endif
PROJECT ?= port
SH4ZAM    ?= third_party/sh4zam
KOSMATHS  ?= third_party/kosmaths
SH4DER    ?= third_party/sh4der-pvr
SH4ZAM_LIB = $(SH4ZAM)/build/libsh4zam.a
MATHFLAGS = -I$(SH4ZAM)/include -I$(KOSMATHS)/include -ffast-math -ffp-contract=fast -mfsrra -mfsca -fno-math-errno
# USE_SH4DER=1: build and link the effect library (static archive, only the used parts are pulled in). Off by default. SH4DOW-DC was folded into SH4DER-PVR on 2026-11-30: its header and source come with it.
USE_SH4DER ?= 0
LIBS = $(SH4ZAM_LIB)
# kos-cc already adds KOS_CFLAGS: -O2 -fomit-frame-pointer -m4-single -ml -mfsrra -mfsca -ffunction-sections -fdata-sections (link --gc-sections).
# OPTFLAGS is the game default; per-file EXTRA_CFLAGS come after it, so they win.
OPTFLAGS ?= -O2
CFLAGS_ALL = $(OPTFLAGS) -Wall -Wextra $(MATHFLAGS) -Isrc/core -Isrc/attenuation -Isrc/effects -Isrc/demo/knock -Isrc/demo/walk $(EXTRA_CFLAGS)
# HOT_O3: hot per-frame files (collision, skinning, mesh draw, particles) at -O3, after an A/B on hardware (dc-halo: collision -O3 +18 KB text, real ms win).
# COLD_OS: cold files (save, settings, menu state, loaders) at -Os to pay for the -O3 text. Add files here, never change OPTFLAGS for everything.
HOT_O3  ?=
COLD_OS ?=
ifneq ($(strip $(HOT_O3)),)
$(HOT_O3): EXTRA_CFLAGS += -O3
endif
ifneq ($(strip $(COLD_OS)),)
$(COLD_OS): EXTRA_CFLAGS += -Os
endif
ifeq ($(USE_SH4DER),1)
CFLAGS_ALL += -I$(SH4DER)/include
SH4DER_SRCS = $(wildcard $(SH4DER)/src/*.c)
LIBS += build/libsh4der_pvr.a
endif
TARGET = build/$(PROJECT).elf
# APP picks the program: main (disc streaming check, default) or t0_lock (lock null test). tools/build.ps1 -App t0_lock.
APP ?= main
OBJS = build/$(APP).o
ifeq ($(APP),t0_lock)
OBJS += build/aica_reg.o
LIBS =                          # T0 uses no SH4ZAM and no effect library
endif
# APP=knock_screen_app: the Knock screen preview on its own clock (src/demo/knock/knock_screen_app.c, src/demo/knock/knock_screen.c). make ... EXTRA_CFLAGS=-DKS_HASH adds the blind-frame check.
ifeq ($(APP),knock_screen_app)
OBJS += build/knock_screen.o
endif
ifeq ($(APP),knock)
OBJS += build/aica_reg.o build/al_dsp.o build/al_dsp_data.o build/knock_data.o build/knock_screen.o build/al_shadow.o build/al_mbox.o
endif
ifeq ($(APP),game_app)
# the walkable level: movement, collision, view, PVR, mailbox producer. GAME_AUDIO=1 (default) links the audio thread (al_audio_start, al_audio_stop, al_spike_run: Senior); GAME_AUDIO=0 builds the silent walk.
OBJS += build/game_move.o build/game_view.o build/game_render.o build/game_gun.o build/gun_data.o build/level_data.o build/al_mbox.o
CFLAGS_ALL += -I$(SH4DER)/include   # game_nmap.c calls the pinned sh4der_normalmap.h (header only: no library to link)
OBJS += build/game_nmap.o build/game_ao.o build/game_storm.o build/game_flick.o build/game_echo.o
# the puddles' reflection: SH4DER-PVR's pl4nar target and its pvrx scene end only (not the whole library); this KallistiOS has pvr_scene_begin_rtt
OBJS += build/game_mirror.o build/lib/sh4der/sh4der_pl4nar.o build/lib/sh4der/sh4der_pvrx.o
CFLAGS_ALL += -DSH4DER_PL4NAR_HAVE_RTT
# GAME_TORCH=1 (default): the hand torch on D-pad up (game_torch.c, SH4DER-PVR's torch mesh only); GAME_TORCH=0 builds without it
GAME_TORCH ?= 1
ifeq ($(GAME_TORCH),1)
CFLAGS_ALL += -DGAME_TORCH=1
OBJS += build/game_torch.o build/lib/sh4der/sh4der_torch.o
endif
# GAME_BARREL=1 (default): four barrels that blow up when shot (game_barrel.c); GAME_BARREL=0 builds without them
GAME_BARREL ?= 1
ifeq ($(GAME_BARREL),1)
CFLAGS_ALL += -DGAME_BARREL=1
OBJS += build/game_barrel.o
endif
# GAME_WETWALL=1: the yard walls the flood touches darken and carry a droplet pass (game_wetwall.c); GAME_WETWALL=0 (default) builds without it
GAME_WETWALL ?= 0
ifeq ($(GAME_WETWALL),1)
CFLAGS_ALL += -DGAME_WETWALL=1
OBJS += build/game_wetwall.o
endif
GAME_AUDIO ?= 1
# GAME_GUST=1 (default): the outdoor beds follow the baked gust schedule (walk_gust.c, gust_data.c).
GAME_GUST ?= 1
ifeq ($(GAME_AUDIO),1)
CFLAGS_ALL += -DGAME_AUDIO
OBJS += build/aica_reg.o build/al_shadow.o build/al_pool.o build/al_bed.o build/walk_bed.o build/walk_audio.o build/al_rooms_data.o build/knock_lib.o build/al_dsp.o build/al_dsp_data.o build/knock_data.o build/knock_screen.o
ifeq ($(GAME_GUST),1)
CFLAGS_ALL += -DGAME_GUST
OBJS += build/walk_gust.o build/gust_data.o
endif
endif
endif
all: $(TARGET)
# knock_lib.o: src/demo/knock/knock.c without its main and KOS init (KS_LIB): the walk demo takes al_spike_run from it
build/knock_lib.o: src/demo/knock/knock.c
	@mkdir -p build
	kos-cc $(CFLAGS_ALL) -DKS_LIB -c $< -o $@
# sources: src/core (engine), src/demo/knock, src/demo/walk, src/apps; object names are unique, so build/ stays flat
vpath %.c src/core src/demo/knock src/demo/walk src/apps
build/%.o: %.c
	@mkdir -p build
	kos-cc $(CFLAGS_ALL) -c $< -o $@
build/lib/sh4der/%.o: $(SH4DER)/src/%.c
	@mkdir -p $(dir $@)
	kos-cc $(CFLAGS_ALL) -c $< -o $@
build/libsh4der_pvr.a: $(patsubst $(SH4DER)/src/%.c,build/lib/sh4der/%.o,$(SH4DER_SRCS))
	rm -f $@ && sh-elf-ar rcs $@ $^
$(TARGET): $(OBJS) $(LIBS)
	kos-cc -o $@ $(OBJS) $(LIBS)
clean:
	rm -rf build/*.o build/lib build/*.a $(TARGET)
-include tools/sh4zam_lib.mk
