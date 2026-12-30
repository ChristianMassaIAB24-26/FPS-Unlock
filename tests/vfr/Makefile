# Pruebas del reloj de BotW (src/vfr.cpp) sin consola ni emulador: se compilan con devkitPPC, con las
# mismas opciones de CPU que el plugin, y las ejecuta un interprete en Perl.   make
.SUFFIXES:
TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/wut/share/wut_rules

FLAGS := -Wall -Wextra -Werror -O2 $(MACHDEP) -std=c++20 -I../../src -fno-exceptions -fno-rtti \
         -fno-threadsafe-statics -msdata=none

prueba: vfr.elf
	perl ppc.pl vfr.elf
vfr.elf: prueba.cpp ../../src/vfr.cpp ../../src/vfr.h
	$(CXX) $(FLAGS) -nostdlib -static -Wl,-Ttext=0x02000000 -Wl,-e,_start prueba.cpp ../../src/vfr.cpp -lgcc -o $@

clean:
	@rm -f *.elf
.PHONY: prueba clean
