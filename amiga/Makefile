# C64-Pad for AmigaOS 3.1+ (AGA).
#
#   make          build build/amiga/C64-Pad (in the Docker cross-compiler)
#   make test     run the shared core's unit tests (../native)
#   make deploy   build, then copy into Amiberry's Shared: drive
#   make gen      regenerate the core's files mirrored from the TypeScript app
#   make fixtures regenerate the core's test fixtures with the app's own code
#   make check-files  check the Shared: drawer's projects with the app's code
#   make lha      build/C64-Pad-<Edition>-<version>.lha: program, icons, ReadMe, Installer
#                 (EDITION=free or pro, default pro)
#   make deploy-lha  that archive unpacked into Shared:C64-Pad-Install
#   make clean    remove build/

# bebbo's m68k-amigaos-gcc with the OS 3.x NDK, pinned for reproducible builds.
IMAGE ?= sacredbanana/amiga-compiler@sha256:74b9150286ec046db749ac66029c1f7fb08d5f47eb2600b3feaec72f543d6524
# Amiberry mounts this folder as Shared: (DH2:).
SHARED_DIR ?= $(HOME)/Amiberry/HardDrives/Shared/C64-Pad

# The portable core lives in ../native, shared with the 3DS port.
NATIVE := ../native
CORE_SRC := $(wildcard $(NATIVE)/core/*.c)
AMIGA_SRC := src/main.c $(wildcard src/os/*.c)

AMIGA_CC := m68k-amigaos-gcc
AMIGA_CFLAGS := -mcrt=nix20 -m68020 -Os -fomit-frame-pointer -Wall -Wextra -Werror \
	-Wno-unused-parameter -Isrc -I$(NATIVE) -Ibuild/amiga/gen
AMIGA_LDFLAGS := -mcrt=nix20 -Wl,-u,___stkinit -s

AMIGA_OBJ := $(patsubst src/%.c,build/amiga/obj/%.o,$(AMIGA_SRC)) \
	$(patsubst $(NATIVE)/core/%.c,build/amiga/obj/core/%.o,$(CORE_SRC))
CORE_H := $(wildcard $(NATIVE)/core/*.h)

# The version is the app's (package.json, outside the Docker mount, so read
# here on the host); EDITION=free or pro (default pro) picks the edition.
EDITION ?= pro
ifeq ($(IN_DOCKER),)
VERSION := $(shell sed -n 's/^  "version": "\(.*\)",$$/\1/p' ../package.json)
endif
VERSION_H := build/amiga/gen/version.h

.PHONY: all amiga version-h test deploy lha deploy-lha gen fixtures check-files clean

ifeq ($(IN_DOCKER),)
all: version-h
	docker run --rm -u $$(id -u):$$(id -g) -e HOME=/tmp -v "$(abspath ..)":/work -w /work/amiga \
		$(IMAGE) make IN_DOCKER=1 amiga
else
all: amiga
endif

amiga: build/amiga/C64-Pad

# build/amiga/gen/version.h, rewritten only when it changes (so a rebuild
# compiles only what includes it). $VER wants "1.0"; the rc goes after it.
version-h:
	@test -n "$(VERSION)" || { echo "No version in ../package.json"; exit 1; }
	@case "$(EDITION)" in free|pro) ;; *) echo "EDITION must be free or pro"; exit 1;; esac
	@mkdir -p build/amiga/gen
	@printf '%s\n' '/* Written by the Makefile: do not edit. */' \
		'#define APP_VERSION "$(VERSION)"' \
		'#define APP_VER "$(shell echo $(VERSION) | cut -d. -f1-2)"' \
		'#define APP_DATE "$(shell date +%d.%m.%Y)"' \
		'#define APP_EDITION "$(if $(filter free,$(EDITION)),Free,Pro)"' \
		'#define EDITION_PRO $(if $(filter free,$(EDITION)),0,1)' > $(VERSION_H).new
	@if cmp -s $(VERSION_H).new $(VERSION_H); then rm -f $(VERSION_H).new; \
		else mv $(VERSION_H).new $(VERSION_H); echo "$(VERSION_H): C64-Pad $(EDITION) $(VERSION)"; fi

build/amiga/C64-Pad: $(AMIGA_OBJ)
	$(AMIGA_CC) $(AMIGA_LDFLAGS) -o $@ $^ -lm

build/amiga/obj/core/%.o: $(NATIVE)/core/%.c $(CORE_H) $(VERSION_H)
	@mkdir -p $(dir $@)
	$(AMIGA_CC) $(AMIGA_CFLAGS) -c -o $@ $<

build/amiga/obj/%.o: src/%.c $(wildcard src/*.h src/os/*.h) $(CORE_H) $(VERSION_H)
	@mkdir -p $(dir $@)
	$(AMIGA_CC) $(AMIGA_CFLAGS) -c -o $@ $<

test gen fixtures:
	$(MAKE) -C $(NATIVE) $@

deploy: all
	mkdir -p "$(SHARED_DIR)"
	cp build/amiga/C64-Pad "$(SHARED_DIR)/C64-Pad"
	@echo "Deployed: run Shared:C64-Pad/C64-Pad in Amiberry"

# The archive: unpacks to a C64-Pad drawer with its icon, ready to run or to
# install from (dist/Install). Icons are drawn by tools/make-icons.py.
EDITION_NAME := $(if $(filter free,$(EDITION)),Free,Pro)
LHA := build/C64-Pad-$(EDITION_NAME)-$(VERSION).lha
# The ReadMe and Installer script name the version and edition.
DIST_SED := -e 's/@VERSION@/$(VERSION)/g' -e 's/@VER@/$(shell echo $(VERSION) | cut -d. -f1-2)/g' \
	-e 's/@EDITION@/$(EDITION_NAME)/g' -e 's/@DATE@/$(shell date +%d.%m.%Y)/g'
lha: all
	rm -rf build/lha $(LHA)
	python3 tools/make-icons.py build/icons
	mkdir -p build/lha/C64-Pad/Icons build/lha/C64-Pad/Projects
	cp build/icons/drawer.info build/lha/C64-Pad.info
	cp build/amiga/C64-Pad build/lha/C64-Pad/C64-Pad
	cp build/icons/tool.info build/lha/C64-Pad/C64-Pad.info
	sed $(DIST_SED) dist/ReadMe > build/lha/C64-Pad/ReadMe
	cp build/icons/readme.info build/lha/C64-Pad/ReadMe.info
	sed $(DIST_SED) dist/Install > build/lha/C64-Pad/Install
	cp build/icons/install.info build/lha/C64-Pad/Install.info
	cp build/icons/projects.info build/lha/C64-Pad/Projects.info
	cp build/icons/drawer.info build/lha/C64-Pad/Icons/Drawer.info
	cp build/icons/project.info build/lha/C64-Pad/Icons/Project.info
	docker run --rm -u $$(id -u):$$(id -g) -e HOME=/tmp -v "$(CURDIR)":/work -w /work/build/lha \
		$(IMAGE) lha a1o5q ../$(notdir $(LHA)) C64-Pad C64-Pad.info
	@echo "Archive: $(LHA)"

# The archive unpacked into Amiberry's Shared: drive, to try the installer.
deploy-lha: lha
	mkdir -p "$(SHARED_DIR)-Install"
	cp -r build/lha/. "$(SHARED_DIR)-Install/"
	@echo "Unpacked: open Shared:C64-Pad-Install/C64-Pad and double-click Install"

FILES_DIR ?= $(SHARED_DIR)/Projects

check-files:
	$(MAKE) -C $(NATIVE) check-files FILES_DIR="$(FILES_DIR)"

clean:
	rm -rf build
