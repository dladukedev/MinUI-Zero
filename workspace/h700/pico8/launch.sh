#!/bin/sh
set -eu
runtime="$SYSTEM_PATH/runtime"
bridge="$SYSTEM_PATH/pico8"
bios="$BIOS_PATH/P8"
home="$SAVES_PATH/P8/native"
mkdir -p "$home"
cd "$bios"

export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=alsa
export LD_PRELOAD="$bridge/pico8-bridge.so"
exec "$bios/zero-loader.exe" \
    --library-path "$bridge:$runtime:$SYSTEM_PATH/lib:/usr/lib/aarch64-linux-gnu:/usr/lib" \
    "$bios/pico8_64" -home "$home/" -root_path "$ROMS_PATH/Pico-8 (P8)/" \
    -windowed 1 -width 384 -height 384 -software_blit 1 -run "$1"
