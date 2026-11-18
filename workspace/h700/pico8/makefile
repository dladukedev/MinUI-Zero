# Optional BaseOS PICO-8 display and input bridge. SDL 2.28+ with dummy video,
# software rendering and ALSA is supplied by the SDK.
PLATFORM = h700
include ../platform/makefile.env

CC = $(CROSS_COMPILE)gcc
CPPFLAGS += -I../../all/common -I../platform -I../libmsettings -DPLATFORM=\"h700\" -DUSE_SDL2
CFLAGS += $(ARCH) -O3 -fPIC -ffunction-sections -fdata-sections
LDLIBS += -L$(PREFIX)/lib -lmsettings -ldl -lpthread -lm -lz -lSDL2 -lSDL2_image -lSDL2_ttf
SOURCE = bridge.c ../../all/common/api.c ../../all/common/utils.c ../../all/common/scaler.c ../platform/platform.c
PRODUCT = build/pico8-bridge.so

.PHONY: all
all:
	mkdir -p "$(dir $(PRODUCT))"
	$(CC) $(CPPFLAGS) $(CFLAGS) $(SOURCE) -shared -Wl,--gc-sections $(LDFLAGS) $(LDLIBS) -o "$(PRODUCT)"
