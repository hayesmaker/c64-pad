# C64-Pad for the New 3DS family (homebrew, .3dsx for the Homebrew Launcher).
#
#   make          build build/3ds/C64-Pad.3dsx (in the devkitARM Docker image)
#   make deploy   build, then send it to the console with 3dslink
#                 (Homebrew Launcher open, Y pressed; 3DS_IP=... if the
#                 console isn't found by itself)
#   make test     run the shared core's unit tests (../native)
#   make zip      build/C64-Pad-<Edition>-<version>-3DS.zip: the .3dsx in
#                 3ds/C64-Pad/ (unzip to the SD card's root) and a ReadMe
#   make cia      build/C64-Pad-<Edition>-<version>-3DS.cia, for the HOME menu
#                 (installed with FBI; the tools it needs run on Linux x86-64)
#   make deploy-cia FTP=user:password@address:port
#                 that .cia sent to the SD card's cias/ by FTP (ftpd)
#   make clean    remove build/
#
#   EDITION=free or pro (default pro) picks the edition.

# devkitARM with libctru, citro2d and citro3d, pinned for reproducible builds.
IMAGE ?= devkitpro/devkitarm@sha256:116afba8df8453961de2936ffab20dd441edf4d682856c1ec8b0e53d7ed0bbf5
# The console's address for make deploy; empty lets 3dslink look for it.
3DS_IP ?=

# The portable core lives in ../native, shared with the Amiga port.
NATIVE := ../native
CORE_SRC := $(wildcard $(NATIVE)/core/*.c)
CORE_H := $(wildcard $(NATIVE)/core/*.h)
APP_SRC := $(wildcard src/*.c src/os/*.c)
# Third-party code, built without -Werror (stb_image for tracing pictures).
THIRD_SRC := $(wildcard third_party/*.c)

APP_TITLE := C64-Pad
APP_DESCRIPTION := C64 sprite, charset and screen editor
APP_AUTHOR := hayesmaker64

OUT := build/3ds
OBJ := $(patsubst src/%.c,$(OUT)/obj/%.o,$(APP_SRC)) \
	$(patsubst $(NATIVE)/core/%.c,$(OUT)/obj/core/%.o,$(CORE_SRC)) \
	$(patsubst third_party/%.c,$(OUT)/obj/third_party/%.o,$(THIRD_SRC))

# The version is the app's (package.json, outside the Docker work dir's
# subfolder but inside the mount; read on the host so it's checked early).
EDITION ?= pro
ifeq ($(IN_DOCKER),)
VERSION := $(shell sed -n 's/^  "version": "\(.*\)",$$/\1/p' ../package.json)
endif
VERSION_H := $(OUT)/gen/version.h

.PHONY: all 3ds version-h deploy zip cia deploy-cia test clean

ifeq ($(IN_DOCKER),)
all: version-h
	docker run --rm -u $$(id -u):$$(id -g) -e HOME=/tmp -v "$(abspath ..)":/work -w /work/3ds \
		$(IMAGE) make IN_DOCKER=1 VERSION="$(VERSION)" EDITION=$(EDITION) 3ds
else
all: 3ds
endif

# Inside the image: $DEVKITPRO and $DEVKITARM are set by it.
CTRULIB := $(DEVKITPRO)/libctru
TOOLS := $(DEVKITPRO)/tools/bin
CC := $(DEVKITARM)/bin/arm-none-eabi-gcc
ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS := -std=gnu99 -g -O2 -mword-relocations -ffunction-sections $(ARCH) -D__3DS__ \
	-Wall -Wextra -Werror -Wno-unused-parameter \
	-DDEFAULT_PROJECTS_DIR='"sdmc:/3ds/C64-Pad/Projects"' \
	-Isrc -I$(NATIVE) -Ithird_party -I$(OUT)/gen -I$(CTRULIB)/include
LDFLAGS := -specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(OUT)/C64-Pad.map -L$(CTRULIB)/lib
LIBS := -lcitro2d -lcitro3d -lctru -lm
# The Homebrew Launcher's icon (48 px, from electron/icon.png). The
# banner is only for the .cia.
ICON := assets/icon.png
EDITION_NAME := $(if $(filter free,$(EDITION)),Free,Pro)

3ds: $(OUT)/C64-Pad.3dsx

$(OUT)/C64-Pad.3dsx: $(OUT)/C64-Pad.elf $(OUT)/C64-Pad.smdh
	$(TOOLS)/3dsxtool $< $@ --smdh=$(OUT)/C64-Pad.smdh

$(OUT)/C64-Pad.smdh: $(ICON) $(VERSION_H)
	$(TOOLS)/smdhtool --create "$(APP_TITLE)" "$(APP_DESCRIPTION) ($(EDITION_NAME) $(VERSION))" \
		"$(APP_AUTHOR)" $(ICON) $@

$(OUT)/C64-Pad.elf: $(OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ $(LIBS)

$(OUT)/obj/core/%.o: $(NATIVE)/core/%.c $(CORE_H) $(VERSION_H)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

$(OUT)/obj/third_party/%.o: third_party/%.c $(wildcard third_party/*.h)
	@mkdir -p $(dir $@)
	$(CC) $(filter-out -Wall -Wextra -Werror,$(CFLAGS)) -w -c -o $@ $<

$(OUT)/obj/%.o: src/%.c $(wildcard src/*.h src/os/*.h) $(CORE_H) $(VERSION_H)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

# $(OUT)/gen/version.h, rewritten only when it changes (so a rebuild compiles
# only what includes it).
version-h:
	@test -n "$(VERSION)" || { echo "No version in ../package.json"; exit 1; }
	@case "$(EDITION)" in free|pro) ;; *) echo "EDITION must be free or pro"; exit 1;; esac
	@mkdir -p $(OUT)/gen
	@printf '%s\n' '/* Written by the Makefile: do not edit. */' \
		'#define APP_VERSION "$(VERSION)"' \
		'#define APP_EDITION "$(if $(filter free,$(EDITION)),Free,Pro)"' \
		'#define EDITION_PRO $(if $(filter free,$(EDITION)),0,1)' > $(VERSION_H).new
	@if cmp -s $(VERSION_H).new $(VERSION_H); then rm -f $(VERSION_H).new; \
		else mv $(VERSION_H).new $(VERSION_H); echo "$(VERSION_H): C64-Pad $(EDITION) $(VERSION)"; fi

# 3dslink from the same image; host networking so it can find the console.
deploy: all
	docker run --rm -u $$(id -u):$$(id -g) --network host -v "$(CURDIR)":/work -w /work \
		$(IMAGE) sh -c '$$DEVKITPRO/tools/bin/3dslink $(if $(3DS_IP),-a $(3DS_IP)) $(OUT)/C64-Pad.3dsx'

# The download: unzipped at the SD card's root, the Homebrew Launcher finds
# 3ds/C64-Pad/C64-Pad.3dsx, and the app keeps its folders beside it.
ZIP := build/C64-Pad-$(EDITION_NAME)-$(VERSION)-3DS.zip
DIST_SED := -e 's/@VERSION@/$(VERSION)/g' -e 's/@EDITION@/$(EDITION_NAME)/g'
zip: all
	rm -rf build/zip $(ZIP)
	mkdir -p build/zip/3ds/C64-Pad/Projects build/zip/3ds/C64-Pad/Pictures build/zip/3ds/C64-Pad/Imports
	cp $(OUT)/C64-Pad.3dsx build/zip/3ds/C64-Pad/C64-Pad.3dsx
	sed $(DIST_SED) dist/ReadMe.txt > build/zip/ReadMe-C64-Pad-3DS.txt
	cd build/zip && zip -qr ../$(notdir $(ZIP)) .
	@echo "Archive: $(ZIP)"

# The HOME menu version: the same program as a .cia. makerom and bannertool
# aren't in the image (and need a newer glibc than its), so their releases are
# fetched, checked and run on the host.
CIA := build/C64-Pad-$(EDITION_NAME)-$(VERSION)-3DS.cia
CIA_TOOLS := build/tools
MAKEROM_URL := https://github.com/3DSGuy/Project_CTR/releases/download/makerom-v0.19.0/makerom-v0.19.0-ubuntu_x86_64.zip
MAKEROM_SHA := 287b809dec064e0ad597e3d272c49ecb7eed41693d5ee6fef9d8a8aa24c2497e
BANNERTOOL_URL := https://github.com/carstene1ns/3ds-bannertool/releases/download/1.2.3/bannertool-1.2.3-linux.tar.gz
BANNERTOOL_SHA := 748519d200519db18e9fd00c332ac32f5411e41230258291e89953a76c1f7155
# 1.0.0-rc.1 is 1 0 0 to the console
CIA_VER := $(subst ., ,$(firstword $(subst -, ,$(VERSION))))

$(CIA_TOOLS)/makerom:
	@mkdir -p $(CIA_TOOLS)
	curl -fsSL -o $@.zip $(MAKEROM_URL)
	echo "$(MAKEROM_SHA)  $@.zip" | sha256sum -c -
	unzip -qo $@.zip makerom -d $(CIA_TOOLS)
	chmod +x $@ && touch $@

$(CIA_TOOLS)/bannertool:
	@mkdir -p $(CIA_TOOLS)
	curl -fsSL -o $@.tar.gz $(BANNERTOOL_URL)
	echo "$(BANNERTOOL_SHA)  $@.tar.gz" | sha256sum -c -
	tar xzf $@.tar.gz -C $(CIA_TOOLS) --strip-components=1 bannertool-1.2.3-linux/bannertool
	chmod +x $@ && touch $@

# assets/banner.* are drawn by tools/make-banner.py.
cia: all $(CIA_TOOLS)/makerom $(CIA_TOOLS)/bannertool
	$(CIA_TOOLS)/bannertool makebanner -i assets/banner.png -a assets/banner.wav -o $(OUT)/C64-Pad.bnr
	$(CIA_TOOLS)/makerom -f cia -target t -exefslogo -rsf cia/C64-Pad.rsf \
		-elf $(OUT)/C64-Pad.elf -icon $(OUT)/C64-Pad.smdh -banner $(OUT)/C64-Pad.bnr \
		-major $(word 1,$(CIA_VER)) -minor $(word 2,$(CIA_VER)) -micro $(word 3,$(CIA_VER)) -o $(CIA)
	@echo "HOME menu title: $(CIA)"

# FTP is given each time: the console's address changes, and it's a login.
deploy-cia: cia
	@test -n "$(FTP)" || { echo "Give the console's ftpd: make deploy-cia FTP=user:password@address:port"; exit 1; }
	@curl -sS --ftp-create-dirs -T $(CIA) "ftp://$(FTP)/cias/C64-Pad.cia"
	@echo "Sent: install cias/C64-Pad.cia with FBI"

test:
	$(MAKE) -C $(NATIVE) test

clean:
	rm -rf build
