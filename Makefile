# Schmorph: a game for the Atari STE drawn with xope, a polygon
# filler (src/xope.c, src/xcblit.s). See README.md.
#
#   make          build/SCHMORPH.PRG
#   make run      in Hatari (STE; TOS= a TOS 2.06 image)
#   make bench    build/SCHBENCH.PRG: the demo's pilot flies BENCH frames on
#                 every planet and the program prints how long that took
#                 (make benches: a program for each planet)
#   make route    build/SCHROUTE.PRG: the benchmark: 30 seconds along a fixed
#                 route, prints how many frames were drawn
#   make profile  runs that in Hatari and shows what the time went to
#   make release  build/SCHMORPH.ZIP: the game, the benchmark and a readme
#   make pilot    build/SCHPILOT.PRG: the pilot plays the whole campaign
#   ... EXACT=0   with xope's edge tables: slower here (README.md)
#   make test     host build with xope's software model: the pilot plays every
#                 planet through, with the address and undefined sanitizers;
#                 build/shots/ gets pictures
#
# Needs the m68k-atari-elf toolchain.

CROSS   ?= $(HOME)/toolchain/m68k-atari-elf/bin/m68k-atari-elf-
CC      := $(CROSS)gcc
AS      := $(CROSS)as
ELFTOPRG := $(CROSS)prg
HOSTCC  ?= gcc
TOS     ?= $(HOME)/tos/tos206.img
BENCH   ?= 300

# -mstrict-align -fno-store-merging: gcc otherwise merges byte stores into
# word stores at odd addresses, which a 68000 can't do
CFLAGS  := -g -m68000 -mstrict-align -fno-store-merging -O2 -fomit-frame-pointer \
           -ffreestanding -fno-pic -fno-pie -fno-builtin \
           -fno-tree-loop-distribute-patterns -fno-asynchronous-unwind-tables \
           --param=min-pagesize=0 -Wall -Wextra -Wno-unused-parameter -Isrc
ASFLAGS := -m68000 --register-prefix-optional

# xope's exact edges for all polygons; EXACT=0: its edge tables (make clean
# when changing it)
EXACT   ?= 1
ifeq ($(EXACT),1)
XDEF    := -DXC_EXACT
XASDEF  := --defsym XC_EXACT=1
endif

GAME := math world models render game sound hud
HDRS := src/common.h src/sintab.h src/samples.h src/xope.h src/m68kmath.h
OBJS := $(GAME:%=build/%.o) build/view.o build/samples.o build/xope.o build/xcblit.o

all: build/SCHMORPH.PRG

build build/shots:
	mkdir -p $@

build/%.o: src/%.c $(HDRS) | build
	$(CC) $(CFLAGS) -c $< -o $@
build/%.b.o: src/%.c $(HDRS) | build
	$(CC) $(CFLAGS) -DBENCH=$(BENCH) -c $< -o $@
build/view.o: src/view.s | build
	$(AS) $(ASFLAGS) $< -o $@
build/samples.o: src/samples.s src/samples.bin | build
	$(AS) $(ASFLAGS) $< -o $@
build/xope.o: src/xope.c src/xope.h | build
	$(CC) $(CFLAGS) $(XDEF) -DXC_BLITTER -c $< -o $@
build/xcblit.o: src/xcblit.s | build
	$(AS) $(ASFLAGS) $(XASDEF) $< -o $@

build/SCHMORPH: $(OBJS) build/main.o build/hw_st.o
	$(CC) -m68000 $^ -ltos -o $@
build/SCHBENCH: $(OBJS) build/main.b.o build/hw_st.b.o
	$(CC) -m68000 $^ -ltos -o $@
# the pilot plays the whole campaign, title to ending
build/main.w.o: src/main.c $(HDRS) | build
	$(CC) $(CFLAGS) -DPILOT -c $< -o $@
build/SCHPILOT: $(OBJS) build/main.w.o build/hw_st.o
	$(CC) -m68000 $^ -ltos -o $@
pilot: build/SCHPILOT.PRG

# the benchmark: the same flight at any frame rate
build/%.r.o: src/%.c $(HDRS) | build
	$(CC) $(CFLAGS) -DROUTE -c $< -o $@
build/SCHROUTE: $(OBJS) build/route.o build/main.r.o build/hw_st.r.o
	$(CC) -m68000 $^ -ltos -o $@
route: build/SCHROUTE.PRG
profile: build/SCHROUTE.PRG
	python3 tools/profile.py --nm $(CROSS)nm --tos $(TOS) build/SCHROUTE \
	    $(filter %.o,$(OBJS)) build/route.o build/main.r.o build/hw_st.r.o

build/%.PRG: build/%
	$(ELFTOPRG) $< $@

# one planet each, to run side by side: build/SCHBEN_0.PRG ...
build/main.p%.o: src/main.c $(HDRS) | build
	$(CC) $(CFLAGS) -DBENCH=$(BENCH) -DBENCH_P=$* -c $< -o $@
$(foreach p,0 1 2 3 4 5 6 7,build/SCHBEN_$(p)): build/SCHBEN_%: $(OBJS) build/main.p%.o build/hw_st.b.o
	$(CC) -m68000 $^ -ltos -o $@

bench: build/SCHBENCH.PRG
benches: $(foreach p,0 1 2 3 4 5 6 7,build/SCHBEN_$(p).PRG)

# to hand out; the readme gets the ST's line ends
release: build/SCHMORPH.ZIP
build/SCHMORPH.ZIP: build/SCHMORPH.PRG build/SCHROUTE.PRG release/README.TXT
	sed 's/$$/\r/' release/README.TXT > build/README.TXT
	rm -f $@
	cd build && zip -q -X SCHMORPH.ZIP SCHMORPH.PRG SCHROUTE.PRG README.TXT

build/hosttest: test/host.c $(GAME:%=src/%.c) src/route.c $(HDRS) src/xope.c | build
	$(HOSTCC) $(XDEF) -g -O2 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize=alignment \
	    -Isrc -o $@ test/host.c $(GAME:%=src/%.c) src/route.c src/xope.c

test: $(foreach p,0 1 2 3 4 5 6 7 route,test-$(p))
test-%: build/hosttest | build/shots
	@./build/hosttest $*

run: build/SCHMORPH.PRG
	hatari --machine ste --memsize 1 --tos $(TOS) --harddrive build --auto 'C:\SCHMORPH.PRG'

clean:
	rm -rf build

# keep them for nm
.PRECIOUS: build/SCH% build/%.o
.PHONY: all bench benches route profile release pilot test run clean
