# make            macOS build (build/wanderers), SDL2 from Homebrew
# make brick      TrimUI Brick build (build/brick/wanderers) inside an arm64 Debian buster container
# make pak        Brick build plus the MinUI pak in build/pak/
# make bake       regenerate src/gen_table.h and data/audio (scene.bin/art.bin come from bake/scene.html)
SRC := $(wildcard src/*.cpp)
HDR := $(wildcard src/*.h)
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wno-unused-function

build/wanderers: $(SRC) $(HDR)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(shell sdl2-config --cflags) $(SRC) -o $@ $(shell sdl2-config --libs)

IMAGE := tg5040-native
brick: build/brick/wanderers
build/brick/wanderers: $(SRC) $(HDR) docker/Dockerfile
	docker build -q -t $(IMAGE) docker >/dev/null
	@mkdir -p build/brick
	docker run --rm -v "$(CURDIR)":/w -w /w $(IMAGE) sh -c '\
	  g++ -std=c++17 -O2 -mcpu=cortex-a53 -DBRICK -Wall -Wno-unused-function $$(sdl2-config --cflags) $(SRC) \
	    -o build/brick/wanderers -lSDL2 -static-libstdc++ -static-libgcc && strip build/brick/wanderers'

PAK := build/pak/The Three Wanderers.pak
pak: build/brick/wanderers
	rm -rf build/pak && mkdir -p "$(PAK)/data"
	cp build/brick/wanderers pak/launch.sh "$(PAK)/"
	cp -R data/scene.bin data/art.bin data/audio "$(PAK)/data/"
	chmod +x "$(PAK)/launch.sh" "$(PAK)/wanderers"

bake:
	cd .. && node brick/bake/table.mjs && node brick/bake/audio.mjs

.PHONY: brick pak bake
