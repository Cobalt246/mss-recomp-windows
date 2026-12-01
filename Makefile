# Recompiled Mario Super Sluggers for Linux and Windows.
#   make GAME=<disc.wbfs|.iso>   everything from your disc image: extract it, make symbols, recompile, build
#   make GEN                     redo the setup step only (uses build/disc, or GAME=)
#   make                         build build/mss (build/mss.exe on Windows)
# Windows: build from an MSYS2 UCRT64 shell (gcc, make, SDL2: see README).
CC = gcc
OPT ?= -O2
EXTRA ?=
# `make EXTRA=-DTRACE` builds the debug variant (function tracing, profiles, coverage, call logs)
CFLAGS = $(OPT) -g0 -fno-strict-aliasing -fwrapv -ffp-contract=off -w -Iruntime -Ibuild/gen $(EXTRA)

ifneq ($(filter Windows_NT,$(OS))$(findstring MINGW,$(shell uname -s 2>/dev/null)),)
EXE = .exe
SO = dll
PYTHON ?= python
# the game thread runs guest code on the main thread's stack: give it the 8 MiB Linux gives it, and
# more for deep guest call chains
# (static: no MinGW runtime DLLs needed next to the .exe)
LDFLAGS = -static -Wl,--stack,33554432
LIBS = -lm -lpthread -lopengl32 -lwinmm -lgdi32 -lws2_32 -lsetupapi
MOD_LIBS = -static -lopengl32 -lpthread
# SDL is loaded at run time: MSYS2's SDL2.dll (sdl2-compat) with the SDL3 it forwards to
DLL_DIR = $(dir $(shell which gcc 2>/dev/null))
RUNTIME_DLLS = $(addprefix build/,$(notdir $(wildcard $(addprefix $(DLL_DIR),SDL2.dll SDL3.dll libiconv-2.dll))))
# the launcher (controls and options): Windows Forms, built with the C# compiler that comes with Windows
CSC = $(firstword $(wildcard /c/Windows/Microsoft.NET/Framework64/v4.0.30319/csc.exe /c/Windows/Microsoft.NET/Framework/v4.0.30319/csc.exe))
LAUNCHER = $(if $(CSC),build/Launcher.exe)
else
EXE =
SO = so
PYTHON ?= python3
LDFLAGS =
LIBS = -lm -lpthread -lEGL -lGL -ldl
MOD_LIBS = -lm -lGL
endif

GEN_SRC = $(wildcard build/gen/gen_*.c)
GEN_OBJ = $(GEN_SRC:build/gen/%.c=build/obj/%.o)
RT_SRC = $(wildcard runtime/*.c)
RT_OBJ = $(RT_SRC:runtime/%.c=build/obj/rt_%.o)
# the codes build (Gecko codes that change instructions, compiled in; tools/setup.py): build/gen-gecko has
# only the generated files that differ from build/gen, the rest is the game's own objects
GECKO_SRC = $(wildcard build/gen-gecko/*.c)
GECKO_OBJ = $(GECKO_SRC:build/gen-gecko/%.c=build/obj-gecko/%.o)
GECKO_SAME = $(filter-out $(GECKO_SRC:build/gen-gecko/%.c=build/obj/%.o), $(GEN_OBJ))
GECKO_EXE = $(if $(GECKO_SRC),build/mss-gecko$(EXE))

all: build/mss$(EXE) $(GECKO_EXE) $(RUNTIME_DLLS) $(LAUNCHER)

# one step from a disc image (setup.py skips whatever is already done), then the build itself in a
# fresh make so it sees the generated sources
ifdef GAME
.DEFAULT_GOAL := game
endif
game:
	$(PYTHON) tools/setup.py "$(GAME)"
	$(MAKE) all
.PHONY: game

build/mss$(EXE): $(GEN_OBJ) $(RT_OBJ) build/obj/functab.o
	$(CC) $(LDFLAGS) -o $@ $^ $(LIBS)
build/mss-gecko$(EXE): $(GECKO_SAME) $(GECKO_OBJ) $(RT_OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ $(LIBS)
build/obj-gecko/%.o: build/gen-gecko/%.c runtime/cpu.h
	@mkdir -p build/obj-gecko
	$(CC) $(CFLAGS) -c $< -o $@

build/Launcher.exe: tools/launcher/Launcher.cs tools/launcher/launcher.ico | build/obj
	"$(CSC)" -nologo -target:winexe '-out:build\Launcher.exe' '-win32icon:tools\launcher\launcher.ico' -r:System.Windows.Forms.dll -r:System.Drawing.dll -r:System.Xml.dll 'tools\launcher\Launcher.cs'

# Windows: the SDL DLLs next to the .exe, so build/ runs outside the MSYS2 shell too
build/%.dll: $(DLL_DIR)%.dll
	cp "$<" $@

build/obj/%.o: build/gen/%.c runtime/cpu.h | build/obj
	$(CC) $(CFLAGS) -c $< -o $@
build/obj/rt_%.o: runtime/%.c runtime/cpu.h runtime/runtime.h runtime/gpu.h runtime/platform.h runtime/glapi.h runtime/input.h $(wildcard build/gen/names.h) | build/obj
	$(CC) $(CFLAGS) -W -Wall -c $< -o $@
build/obj:
	mkdir -p $@
# netplay only connects machines built from the same source (line endings don't count)
SOURCE_HASH := $(shell cat runtime/*.c runtime/*.h tools/ppcrecomp.py 2>/dev/null | tr -d '' | cksum | cut -d' ' -f1)
build/obj/rt_net.o: CFLAGS += -DRT_SOURCE_HASH=$(SOURCE_HASH)ull
build/obj/rt_net.o: $(RT_SRC) $(wildcard runtime/*.h) tools/ppcrecomp.py

build/obj/rt_unlock.o: runtime/unlock_picture.h   # the built-in picture (tools/unlock_picture.py)

GEN:
	$(PYTHON) tools/setup.py --force-gen "$(or $(GAME),build/disc)"

.PHONY: all GEN

# example mods (mods/*.c -> build/mods/*.so, or *.dll on Windows); load with RT_MODS=build/mods/x.so
# (on Windows RT_MODS=build/mods/x.dll, several separated by ';') or copy them to the mods folder:
# ~/.local/share/mss-recomp/mods/ (Linux) or %APPDATA%\mss-recomp\mods (Windows)
MOD_SRC = $(wildcard mods/*.c)
mods: $(MOD_SRC:mods/%.c=build/mods/%.$(SO))
build/mods/%.$(SO): mods/%.c runtime/mod_api.h runtime/cpu.h
	@mkdir -p build/mods
	$(CC) -O2 -shared -fPIC -Iruntime -o $@ $< $(MOD_LIBS)
.PHONY: mods
