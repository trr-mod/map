# Called by build.ps1, which puts the compiler on the PATH and makes the folders.
SHELL := cmd.exe
CXX   := x86_64-w64-mingw32-clang++
FLAGS := -std=c++20 -O2 -Wall -Wextra -fms-extensions -DUNICODE -D_UNICODE -MMD -MP
LINK  := -static -s -Wl,--gc-sections,--no-insert-timestamp
LIBS  := -lgdi32 -luser32
SRC   := $(patsubst src/%.cpp,build/obj/src/%.o,$(wildcard src/*.cpp))

.PHONY: all tests
all: dist/1/mods/map.dll
tests: all build/tests/map_test.exe build/tests/loaded_test.exe

dist/1/mods/map.dll: $(SRC) build/obj/src/map.rc.o
	$(CXX) -shared $(LINK) -o $@ $^ $(LIBS)
build/tests/map_test.exe: $(SRC)
build/tests/map_test.exe: LIBS += -lgdiplus
build/tests/loaded_test.exe: LINK += -municode
build/tests/%_test.exe: build/obj/tests/%_test.o
	$(CXX) $(LINK) -o $@ $^ $(LIBS)

build/obj/%.o: %.cpp
	$(CXX) $(FLAGS) -c $< -o $@
build/obj/%.rc.o: %.rc $(wildcard lang/*.txt)
	x86_64-w64-mingw32-windres $< -o $@

.SECONDARY:
-include $(wildcard build/obj/*/*.d)
