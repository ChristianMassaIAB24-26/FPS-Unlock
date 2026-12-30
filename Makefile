#-------------------------------------------------------------------------------
# FPS Unlock (plugin de Aroma). Se compila con ./compilar.sh (ver README.md).
#-------------------------------------------------------------------------------
.SUFFIXES:

ifeq ($(strip $(DEVKITPRO)),)
$(error "Falta la variable DEVKITPRO")
endif

TOPDIR ?= $(CURDIR)

# Librerias de plugins compiladas dentro del proyecto (no en la instalacion de devkitPro)
DEPS      := $(TOPDIR)/deps/_sysroot/opt/devkitpro
WUPS_ROOT := $(DEPS)/wups
WUMS_ROOT := $(DEPS)/wums
WUT_ROOT  := $(DEVKITPRO)/wut

include $(WUPS_ROOT)/share/wups_rules

TARGET   := FpsUnlock
BUILD    := build
SOURCES  := src
INCLUDES := src

CFLAGS   := -g -Wall -O2 -ffunction-sections -ffile-prefix-map=$(TOPDIR)=. $(MACHDEP)
CFLAGS   += $(INCLUDE) -D__WIIU__ -D__WUT__ -D__WUPS__
CXXFLAGS := $(CFLAGS) -std=c++20
ASFLAGS  := -g $(ARCH)
LDFLAGS   = -g $(ARCH) $(RPXSPECS) -Wl,-Map,$(notdir $*.map) $(WUPSSPECS)

LIBS    := -lnotifications -lwups -lwut
LIBDIRS := $(PORTLIBS) $(WUPS_ROOT) $(WUMS_ROOT) $(WUT_ROOT)

ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT   := $(CURDIR)/$(TARGET)
export TOPDIR   := $(CURDIR)
export VPATH    := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR  := $(CURDIR)/$(BUILD)

CPPFILES := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))

export LD      := $(CXX)
export OFILES  := $(CPPFILES:.cpp=.o)
export INCLUDE := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
                  $(foreach dir,$(LIBDIRS),-I$(dir)/include) \
                  -I$(CURDIR)/$(BUILD)
export LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

.PHONY: $(BUILD) clean all

all: $(BUILD)

$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

clean:
	@rm -fr $(BUILD) $(TARGET).wps $(TARGET).elf

else

DEPENDS := $(OFILES:.o=.d)

all : $(OUTPUT).wps
$(OUTPUT).wps : $(OUTPUT).elf
$(OUTPUT).elf : $(OFILES)

-include $(DEPENDS)

endif
