# THE THREE WANDERERS for the New 3DS.
#   make            3DS build (.3dsx) inside the devkitpro/devkitarm container
#   make cia        installable CIA (needs red_3ds/.ext makerom and bannertool)
#   make host       headless host build (build/host/wanderers3ds) for shots and bot runs
#   make bake       table.bin from the browser game (headless Chrome), lite scene.bin, art.bin
BRICK := ../brick/src
CORE := $(BRICK)/physics.cpp $(BRICK)/game.cpp $(BRICK)/dmd.cpp $(BRICK)/scene.cpp
SRC := source/view.cpp source/panel.cpp
HDR := $(wildcard source/*.h) $(wildcard $(BRICK)/*.h)

host: build/host/wanderers3ds
build/host/wanderers3ds: $(SRC) $(CORE) host/main_host.cpp host/audio_stub.cpp $(HDR)
	@mkdir -p build/host
	$(CXX) -std=c++17 -O2 -Wall -Wno-unused-function -Isource -I$(BRICK) $(SRC) $(CORE) host/main_host.cpp host/audio_stub.cpp -o $@

bake:
	bake/run.sh
	node tools/lite_scene.mjs
	cp ../brick/data/art.bin data/

3ds:
	docker run --rm -v "$(CURDIR)/..":/src -w /src/3ds devkitpro/devkitarm make -f Makefile.3ds CFLAGS_EXTRA="$(CFLAGS_EXTRA)"

cia:
	docker run --rm -v "$(CURDIR)/..":/src -v "$(CURDIR)/../../red_3ds/.ext":/ext -w /src/3ds devkitpro/devkitarm make -f Makefile.3ds cia MAKEROM=/ext/Project_CTR/makerom/bin/makerom BANNERTOOL=/ext/bannertool/out/bannertool

.PHONY: host bake 3ds cia
