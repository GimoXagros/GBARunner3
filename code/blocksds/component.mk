.SUFFIXES:
.DEFAULT_GOAL := all
.DELETE_ON_ERROR:
.PHONY: all
CPU := $(if $(filter twl7 core7,$(PART)),7,9)
ARCH := -marm -mcpu=$(if $(filter 7,$(CPU)),arm7tdmi,arm946e-s+nofp)
TW := $(ROOT)/libs/libtwl
NDS := $(BLOCKSDS)/libs/libnds
FLAGS := -g -O2 -ffast-math -fomit-frame-pointer -ffunction-sections -fdata-sections \
         -Wall -Werror=return-type $(ARCH) -DGBAR3_BLOCKDS -DLIBTWL_ARM$(CPU) \
         -specs=$(BLOCKSDS)/sys/crts/ds_arm$(CPU).specs
LIB := $(OUT)/twl$(CPU)/libtwl$(CPU).a
INCS := . $(NDS)/include
FLAGS += -isystem $(TW)/libtwl$(CPU)/include -isystem $(TW)/common/include
LINK := $(ARCH) -Wl,--gc-sections,--no-warn-rwx-segments -L$(NDS)/lib
LDLIBS := -Wl,--start-group $(LIB) -lnds$(CPU) -lc -lgcc -Wl,--end-group

ifeq ($(PART),twl$(CPU))
DIRS := $(TW)/libtwl$(CPU)/source $(TW)/common/source
TARGET := $(LIB)
$(LIB):
	@arm-none-eabi-ar rcs $@ $(OBJECTS)
else ifeq ($(PART),bootstrap)
DIRS := $(ROOT)/bootstrap/arm9/source
INCS += $(DIRS) $(ROOT)/bootstrap/arm9/include
GFX := $(ROOT)/bootstrap/arm9/gfx
ART := $(notdir $(basename $(wildcard $(GFX)/*.png)))
EXTRA := gbarunner9_bin.o $(addsuffix .o,$(ART))
TARGET := boot.elf
boot.elf: $(LIB)
	@arm-none-eabi-gcc -o $@ $(OBJECTS) $(LINK) -Wl,-Map,boot.map -specs=$(BLOCKSDS)/sys/crts/ds_arm9.specs $(LDLIBS)
main.o: gbarunner9_bin.h $(addsuffix .h,$(ART))
gbarunner9_bin.c gbarunner9_bin.h &: ../core9/gbarunner9.bin
	$(BLOCKSDS)/tools/bin2c/bin2c $< .
%.s %.h &: $(GFX)/%.png $(GFX)/%.grit $(ROOT)/blocksds/component.mk
	$(BLOCKSDS)/tools/grit/grit $< -fts -pn16 -o$*
else
CORE := $(ROOT)/core/arm$(CPU)
DIRS := $(CORE)/source
INCS += $(CORE)/include $(CORE)/source $(ROOT)/core/common
ifeq ($(CPU),9)
SCRIPT := $(CORE)/gbarunner9.ld
LINK += -specs=picolibc.specs -nostdlib -Wl,-T,$(SCRIPT),-Map,arm$(CPU).map
# The non-returning core supplies its own heap and unsized delete.
CXXFLAGS := -fno-use-cxa-atexit -fno-sized-deallocation
DIRS += $(ROOT)/libs/mini-printf
INCS += $(ROOT)/libs/mini-printf
FLAGS += -DGBAR3_HICODE_CACHE_MAPPING
LINK += -Wl,--use-blx
RomGpioRtc.o RtcFault.o JsonAppSettingsSerializer.o GbaBorderService.o tlsf.o: FLAGS += -Os
# Keep DMA at -O2 within 32 KiB ITCM by limiting helper inlining.
DmaTransfer.o: FLAGS += --param=max-inline-insns-single=10
TARGET := arm9.elf
all: gbarunner9.bin
gbarunner9.bin: arm9.elf
	arm-none-eabi-objcopy -O binary $< $@
else
SCRIPT := $(CORE)/blocksds7.ld
LINK += -specs=$(BLOCKSDS)/sys/crts/ds_arm7.specs -Wl,-T,$(SCRIPT),--nmagic,-Map,arm7.map
TARGET := arm7.elf
endif
arm$(CPU).elf: $(SCRIPT) $(LIB)
	arm-none-eabi-gcc -o $@ $(OBJECTS) $(LINK) $(LDLIBS)
endif

# Keep flat names for the CPU-specific linker scripts.
VPATH := $(shell find $(DIRS) -type d | sort)
FILES := $(foreach ext,cpp c s,$(foreach d,$(VPATH),$(wildcard $(d)/*.$(ext))))
OBJECTS := $(EXTRA) $(addsuffix .o,$(basename $(notdir $(FILES))))
ifneq ($(words $(OBJECTS)),$(words $(sort $(OBJECTS))))
$(error Duplicate object names in $(PART))
endif
all: $(TARGET)
$(TARGET): $(OBJECTS)
$(OBJECTS): $(ROOT)/blocksds/component.mk $(ROOT)/Makefile.blocksds
FLAGS += -MD -MP $(addprefix -I,$(INCS))
%.o: %.cpp
	@arm-none-eabi-g++ $(FLAGS) $(CXXFLAGS) -std=gnu++23 -Wno-volatile -fno-rtti -fno-exceptions -fno-threadsafe-statics -c $< -o $@
%.o: %.c
	@arm-none-eabi-gcc $(FLAGS) -std=gnu17 -c $< -o $@
%.o: %.s
	@arm-none-eabi-gcc $(FLAGS) -x assembler-with-cpp -c $< -o $@
-include $(OBJECTS:.o=.d)
