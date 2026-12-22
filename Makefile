# Linux host build of the recompiled Joey_Pc.exe.
#   make lift            -> analyze game/Joey_Pc.exe and translate it to build/all/lifted_*.c
#   make -j10 host       -> compile the translated code + Win32 layer into build/all/joey  (separate invocation:
#                           the list of lifted_*.c files is read when make starts)
#   make run             -> play
#   make difftest        -> differential test of every function against the original x86 (Unicorn)
#   make test-lzss       -> needs work/assets/raw (python -I tools/kcej.py game/Data.dat unpack work/assets/raw)

.DEFAULT_GOAL := host
PY      := .venv/bin/python -I
CC      := cc
CFLAGS  := -O2 -Wall -Wno-unused-label -Wno-unused-but-set-variable -Wno-unused-variable \
           -Wno-parentheses -Iruntime -Ibuild/all
OUT     := build/all

LIFTED_C := $(wildcard $(OUT)/lifted_*.c)
LIFTED_O := $(patsubst $(OUT)/%.c,$(OUT)/obj/%.o,$(LIFTED_C))
RUNTIME  := runtime/x86rt.c runtime/hle_crt.c

.PHONY: lift funcs test-lzss

funcs: work/exe/funcs.json
work/exe/funcs.json: game/Joey_Pc.exe tools/lifter/funcs.py
	@mkdir -p $(dir $@)
	$(PY) tools/lifter/funcs.py $< $@

lift: work/exe/funcs.json
	$(PY) tools/lifter/lift.py game/Joey_Pc.exe work/exe/funcs.json $(OUT) --all

$(OUT)/obj/%.o: $(OUT)/%.c $(OUT)/lifted.h runtime/x86rt.h runtime/x86mmx.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(OUT)/lzss_test: tests/lzss_spike.c $(RUNTIME) $(LIFTED_O)
	$(CC) $(CFLAGS) -o $@ $^ -lm

test-lzss: $(OUT)/lzss_test
	$< game/Data.dat work/assets/raw $(OUT)/image.bin

$(OUT)/libdifftest.so: tests/difftest_lib.c $(RUNTIME) $(LIFTED_O)
	$(CC) $(CFLAGS) -shared -fPIC -o $@ $^ -lm

difftest-lib: $(OUT)/libdifftest.so

# Instrumented build (per-instruction register trace) for debugging difftest mismatches
TOUT := build/trace
lift-trace: work/exe/funcs.json
	LIFT_TRACE=1 $(PY) tools/lifter/lift.py game/Joey_Pc.exe work/exe/funcs.json $(TOUT) --all
	$(MAKE) OUT=$(TOUT) $(TOUT)/libdifftest.so

# Differential test vs. Unicorn (original x86) over every function; trace failures to the first bad instruction
difftest: $(OUT)/libdifftest.so
	$(PY) tools/difftest.py work/difftest/all.json --jobs 9 --seeds 4
difftrace: lift-trace
	$(PY) tools/difftrace.py work/difftest/all.json work/difftest/trace.json

# Native Linux host: Win32 emulation layer + recompiled game
HOST_SRC := $(wildcard host/*.c)
$(OUT)/imports.h: game/Joey_Pc.exe tools/gen_imports.py
	$(PY) tools/gen_imports.py $< $@
$(OUT)/joey: $(HOST_SRC) host/host.h $(OUT)/imports.h $(RUNTIME) $(LIFTED_O)
	$(CC) $(CFLAGS) -Ihost $(shell sdl2-config --cflags) -o $@ $(HOST_SRC) $(RUNTIME) $(LIFTED_O) $(shell sdl2-config --libs) -lSDL2_ttf -lm
host: $(OUT)/joey
run: $(OUT)/joey
	$(OUT)/joey game
