# MIDI MONITOR — bureau (démo, sans ALSA) et RG 40XX V (aarch64, ALSA)
CC     ?= cc
CFLAGS ?= -O2
CFLAGS += -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function $(shell sdl2-config --cflags)
SRC     = src/main.c src/midi.c

build/midimon: $(SRC) src/midi.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ $(SRC) $(shell sdl2-config --libs) -lm -lpthread

shots: build/midimon
	@mkdir -p shots && build/midimon --shots shots && for f in shots/*.bmp; do sips -s format png $$f --out $${f%.bmp}.png >/dev/null 2>&1 && rm $$f; done; ls shots

# Machine: flux tar vers Docker arm64 (le montage du Bureau est refusé par macOS)
arm64:
	@mkdir -p build-arm64
	tar c src Makefile | docker run -i --rm --platform linux/arm64 debian:bookworm-slim sh -c \
	 "mkdir /w && cd /w && tar x && apt-get update -qq && apt-get install -y -qq build-essential libsdl2-dev libasound2-dev >/dev/null && \
	  mkdir -p build && cc -O2 -std=gnu11 -DHAVE_ALSA -Wall -Wno-unused-function \$$(sdl2-config --cflags) -o build/midimon src/main.c src/midi.c \$$(sdl2-config --libs) -lasound -lm -lpthread && tar c -C build midimon" | tar x -C build-arm64

clean:
	rm -rf build build-arm64 shots
