# Chip Wave - build with `make`. Uses devkitPro's rules, but only relative paths,
# so it also works in folders with spaces in their name (the stock template does not).
ifeq ($(strip $(DEVKITARM)),)
$(error Please install devkitPro's 3ds-dev group and set DEVKITARM)
endif

APP_TITLE       := Chip Wave
APP_DESCRIPTION := A pocket chiptune studio
APP_AUTHOR      := Shaky Rattle Team
APP_ICON        := icon.png
OUTPUT          := chipwave
BUILD           := build

include $(DEVKITARM)/3ds_rules

SOURCES := $(wildcard source/*.cpp source/*/*.cpp)
OFILES  := $(SOURCES:%.cpp=$(BUILD)/%.o)

ARCH     := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CXXFLAGS := -g -Wall -Wextra -O2 -mword-relocations -ffunction-sections $(ARCH) \
            -D__3DS__ -I$(CTRULIB)/include -std=gnu++20 -fno-rtti -fno-exceptions -Wframe-larger-than=4096 -MMD -MP
LDFLAGS   = -specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(BUILD)/$(OUTPUT).map -Wl,--gc-sections
LIBS     := -lcitro2d -lcitro3d -lctru -lm

# For the HOME Menu version; see README.md
MAKEROM    := $(firstword $(wildcard tools/bin/makerom) $(shell command -v makerom))
BANNERTOOL := $(firstword $(wildcard tools/bin/bannertool) $(shell command -v bannertool))
# The HOME Menu remembers an app's name and icon by this version, even after deleting it:
# add 1024 whenever either changes.
CIA_VERSION := 1024

.PHONY: all clean check send cia banner release
.DEFAULT_GOAL := all
all: $(OUTPUT).3dsx

$(OUTPUT).3dsx: $(BUILD)/$(OUTPUT).elf $(OUTPUT).smdh
	@3dsxtool $< $@ --smdh=$(OUTPUT).smdh
	@echo built $@

$(BUILD)/$(OUTPUT).elf: $(OFILES)
	@echo linking
	@$(CXX) $(LDFLAGS) $(OFILES) -L$(CTRULIB)/lib $(LIBS) -o $@

$(BUILD)/%.o: %.cpp Makefile
	@mkdir -p $(@D)
	@echo $<
	@$(CXX) $(CXXFLAGS) -c $< -o $@

cia: $(OUTPUT).cia

$(OUTPUT).cia: $(BUILD)/$(OUTPUT).elf $(APP_ICON) meta/banner.png meta/banner.wav meta/chipwave.rsf Makefile
	@test -n "$(MAKEROM)" && test -n "$(BANNERTOOL)" || { echo "make cia needs makerom and bannertool in tools/bin (see README.md)"; exit 1; }
	@$(BANNERTOOL) makebanner -i meta/banner.png -a meta/banner.wav -o $(BUILD)/$(OUTPUT).bnr
	@smdhtool --create "$(APP_TITLE)" "$(APP_TITLE)" "$(APP_AUTHOR)" $(APP_ICON) $(BUILD)/$(OUTPUT)-home.smdh
	@$(MAKEROM) -f cia -target t -exefslogo -ver $(CIA_VERSION) -o $@ -elf $< -rsf meta/chipwave.rsf \
		-icon $(BUILD)/$(OUTPUT)-home.smdh -banner $(BUILD)/$(OUTPUT).bnr
	@echo built $@

# The files to attach to a GitHub release, in release/
release: all cia
	@mkdir -p release
	@cp $(OUTPUT).3dsx $(OUTPUT).cia release/
	@ls -l release

# Redraw the HOME Menu banner and replay its jingle, with the app's own art and synth
banner:
	@mkdir -p $(BUILD)
	c++ -std=c++20 -O2 -DCHIPWAVE_ROOT='"sd"' -DFIXTURES='""' tools/host/shots.cpp source/core/*.cpp source/ui/*.cpp source/platform/storage.cpp -lz -o $(BUILD)/banner
	$(BUILD)/banner --banner meta/banner.png meta/banner.wav

# Desktop checks (needs clang++ and zlib): core tests, UI screenshots, random input
check:
	@tools/host/run.sh $(BUILD)/check

# Send to a console running the Homebrew Launcher (press Y there first).
# If it isn't found automatically: make send IP=192.168.1.23
send: all
	3dslink $(if $(IP),-a $(IP)) $(OUTPUT).3dsx

clean:
	@rm -rf $(BUILD) $(OUTPUT).3dsx $(OUTPUT).cia $(OUTPUT).smdh

-include $(OFILES:.o=.d)
