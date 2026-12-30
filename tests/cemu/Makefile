# fpsplugin.rpx: el plugin entero (src/main.cpp) con un Aroma simulado (stubs/), para Cemu.
.SUFFIXES:
TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/wut/share/wut_rules

SRC      := ../../src
CXXFLAGS  = -g -Wall -O2 $(MACHDEP) -D__WIIU__ -D__WUT__ -Istubs -I$(SRC) -I$(WUT_ROOT)/include -std=c++20

all: fpsplugin.rpx

plugin.o: plugin.cpp $(SRC)/main.cpp $(SRC)/frametime.h $(SRC)/vfr.h $(wildcard stubs/*.h stubs/*/*.h stubs/*/*/*.h)
	$(CXX) $(CXXFLAGS) -c $< -o $@
vfr.o: $(SRC)/vfr.cpp $(SRC)/vfr.h
	$(CXX) $(CXXFLAGS) -c $< -o $@
fpsplugin.elf: plugin.o vfr.o
	$(CXX) -g $(ARCH) $(RPXSPECS) $^ -L$(WUT_ROOT)/lib -lwut -o $@

clean:
	@rm -f *.o *.elf *.rpx
