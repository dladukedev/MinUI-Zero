# The optional native player targets H700. The SDK supplies a
# libmpv runtime built for Zero's H700 userland, including its private libraries.
PLATFORM = h700
include ../../h700/platform/makefile.env

MPV_SDK ?= /opt/zero-media-sdk
CC = $(CROSS_COMPILE)gcc
CPPFLAGS += -I../common -I../../h700/platform -I../../h700/libmsettings
CPPFLAGS += -I$(MPV_SDK)/include -DPLATFORM=\"h700\" -DUSE_SDL2
CFLAGS += $(ARCH) -O3 -Wall
LDLIBS += $(LIBS) -L$(PREFIX)/lib -lmsettings -ldl -lpthread -lm -lz
LDLIBS += -lSDL2 -lSDL2_image -lSDL2_ttf
LDLIBS += -L$(MPV_SDK)/runtime -Wl,--allow-shlib-undefined -l:libmpv.so.2
LDLIBS += -Wl,--dynamic-list=alsa.exports

SOURCE = media.c ../common/utils.c ../common/api.c ../common/scaler.c ../../h700/platform/platform.c
PAK = build/h700/Emus/h700/MEDIA.pak
PRODUCT = $(PAK)/media.elf

.PHONY: all
all:
	test -f "$(MPV_SDK)/include/mpv/render.h"
	test -f "$(MPV_SDK)/runtime/libmpv.so.2"
	mkdir -p "$(PAK)/lib"
	$(CC) $(CPPFLAGS) $(CFLAGS) $(SOURCE) -o "$(PRODUCT)" $(LDFLAGS) $(LDLIBS)
	find "$(PAK)/lib" -maxdepth 1 \( -type f -o -type l \) -name '*.so*' -delete
	cp -L "$(MPV_SDK)"/runtime/*.so* "$(PAK)/lib/"
	cp launch.sh "$(PAK)/launch.sh"
	chmod +x "$(PAK)/launch.sh"
