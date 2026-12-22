# C64-Pad's portable C core, shared by the Amiga (../amiga) and 3DS (../3ds)
# ports. No OS calls: each port's os/ layer does files, screens and input.
#
#   make test         build and run the core unit tests with the host compiler
#   make gen          regenerate files mirrored from the TypeScript app
#   make fixtures     regenerate test fixtures with the app's own code
#   make check-files FILES_DIR=...  check saved projects with the app's code
#   make clean        remove build/
#
# Ports compile core/*.c themselves, with -I pointing here so that
# #include "core/model.h" works.

CORE_SRC := $(wildcard core/*.c)
TEST_SRC := $(wildcard tests/*.c)

HOST_CC ?= cc
HOST_CFLAGS := -std=c99 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g -fsanitize=address,undefined -I.

.PHONY: test gen fixtures check-files clean

# A fixture run that fails part way must not leave an index.txt that looks
# up to date.
.DELETE_ON_ERROR:

build/host/tests: $(TEST_SRC) $(CORE_SRC) $(wildcard tests/*.h core/*.h)
	@mkdir -p $(dir $@)
	$(HOST_CC) $(HOST_CFLAGS) -o $@ $(TEST_SRC) $(CORE_SRC) -lm

test: build/host/tests tests/fixtures/index.txt
	./build/host/tests

gen:
	node tools/gen-palette.mjs
	node tools/gen-chargen.mjs
	node tools/gen-stubs.mjs

FIXTURE_DEPS := tools/gen-fixtures.ts $(wildcard ../src/editor/tracing/*.ts ../src/c64/*.ts ../src/storage/*.ts ../src/editor/charset/*.ts* ../src/editor/map/map-shift.ts ../src/export/*.ts ../src/import/charpad/*.ts ../src/import/koala/*.ts ../src/emulator/*.ts ../src/emulator/stubs/*.ts)

fixtures: tests/fixtures/index.txt

tests/fixtures/index.txt: $(FIXTURE_DEPS)
	cd .. && JITI_JSX=1 JITI_ALIAS='{"@/":"'"$$PWD"'/src/"}' npx jiti native/tools/gen-fixtures.ts

check-files:
	@test -n "$(FILES_DIR)" || { echo "Usage: make check-files FILES_DIR=<folder of .c64pad files>"; exit 1; }
	cd .. && JITI_ALIAS='{"@/":"'"$$PWD"'/src/"}' npx jiti native/tools/check-files.ts "$(abspath $(FILES_DIR))"

clean:
	rm -rf build
