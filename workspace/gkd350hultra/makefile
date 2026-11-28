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

# BasedOS provides SDL2 (its own, which turns the panel), SDL2_image, SDL2_ttf, alsa-lib, curl,
# evtest and unzip. The one thing bundled is the time zone database BasedOS lacks, from the
# toolchain (gkd350hultra-toolchain's setup.sh), staged for platform/makefile.copy.
early:
	@test -f "$(PREFIX_LOCAL)/share/zoneinfo/zone.tab" || (echo "error: no zoneinfo in PREFIX_LOCAL=$(PREFIX_LOCAL); rerun gkd350hultra-toolchain's setup.sh" >&2; exit 1)
	rm -rf build/zoneinfo
	mkdir -p build
	cp -R "$(PREFIX_LOCAL)/share/zoneinfo" build/zoneinfo

clean:
	rm -rf build/zoneinfo

###########################################################

include ../all/readmes/makefile
