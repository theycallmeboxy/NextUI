###########################################################

ifeq (,$(PLATFORM))
PLATFORM=$(UNION_PLATFORM)
endif

ifeq (,$(PLATFORM))
$(error please specify PLATFORM, eg. PLATFORM=rgb30 make)
endif

###########################################################

.PHONY: all early clean

all: readmes

# The Files tool (NextCommander), which has no section for this device in its own Makefile, and
# we don't patch it: its Makefile runs with our flags on the command line, which replace its own
# CXXFLAGS and LINKFLAGS (so what it adds for every platform is repeated here). Buttons are SDL
# joystick button numbers; the pad has no hat, so the d-pad is buttons 12-15 (a held d-pad doesn't
# repeat: NextCommander reads keyboard state for that). The screen (1600x1440, PPU a first guess)
# is set at run time, in Files.pak/gkd350hultra.cfg.
REQUIRES_FILEMGR=other/NextCommander
# (-include cstdint: its headers use std::uint32_t without including it, which GCC 14 needs)
FILEMGR_FLAGS = -Os -include cstdint -I$(PREFIX)/include/SDL2 -DUSE_SDL2
FILEMGR_FLAGS += -DPATH_DEFAULT=\"/mnt/SDCARD\" -DPATH_DEFAULT_RIGHT=\"/mnt/SDCARD\" -DFILE_SYSTEM=\"/dev/mmcblk1p1\"
FILEMGR_FLAGS += -DCMDR_KEY_UP=12 -DCMDR_KEY_DOWN=13 -DCMDR_KEY_LEFT=14 -DCMDR_KEY_RIGHT=15
FILEMGR_FLAGS += -DCMDR_KEY_OPEN=1 -DCMDR_KEY_PARENT=0 -DCMDR_KEY_OPERATION=2 -DCMDR_KEY_SYSTEM=3
FILEMGR_FLAGS += -DCMDR_KEY_PAGEUP=4 -DCMDR_KEY_PAGEDOWN=5 -DCMDR_KEY_SELECT=8 -DCMDR_KEY_TRANSFER=9 -DCMDR_KEY_MENU=10
FILEMGR_FLAGS += -DSCREEN_BPP=32
FILEMGR_FLAGS += -DFONTS='{"/mnt/SDCARD/.system/res/font1.ttf",8},{"SourceCodePro-Semibold.ttf",8},{"SourceCodePro-Regular.ttf",8}'
export FILEMGR_FLAGS
FILEMGR_LINK = -s -lSDL2 -lSDL2_image -lSDL2_ttf
export FILEMGR_LINK

# BasedOS provides SDL2 (its own; a preloaded DRM library turns the panel), SDL2_image, SDL2_ttf,
# alsa-lib, curl, evtest and unzip. What's bundled: the time zone database BasedOS lacks, from the
# toolchain (gkd350hultra-toolchain's setup.sh), staged for platform/makefile.copy, and the Files tool.
early: $(REQUIRES_FILEMGR)
	@test -f "$(PREFIX_LOCAL)/share/zoneinfo/zone.tab" || (echo "error: no zoneinfo in PREFIX_LOCAL=$(PREFIX_LOCAL); rerun gkd350hultra-toolchain's setup.sh" >&2; exit 1)
	rm -rf build/zoneinfo
	mkdir -p build
	cp -R "$(PREFIX_LOCAL)/share/zoneinfo" build/zoneinfo
	cd $(REQUIRES_FILEMGR) && make clean PLATFORM=$(PLATFORM) && make -j PLATFORM=$(PLATFORM) CXXFLAGS="$$FILEMGR_FLAGS" LINKFLAGS="$$FILEMGR_LINK"

clean:
	rm -rf build/zoneinfo
	if [ -d $(REQUIRES_FILEMGR) ]; then cd $(REQUIRES_FILEMGR) && make clean PLATFORM=$(PLATFORM); fi

$(REQUIRES_FILEMGR):
	git clone --depth 1 https://github.com/LoveRetro/NextCommander.git $(REQUIRES_FILEMGR)

###########################################################

include ../all/readmes/makefile
