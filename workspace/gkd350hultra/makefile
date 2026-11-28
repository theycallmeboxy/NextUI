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
# evtest and unzip, so there is nothing to build or bundle beside NextUI's own programs.
early:
	@echo "gkd350hultra: no early dependencies (BasedOS provides them)"

clean:
	@true

###########################################################

include ../all/readmes/makefile
