#!/bin/sh
# Install the RG28XX BaseOS frontend and, optionally, the owner's PICO-8 files.
set -eu

if [ "$#" -lt 2 ] || [ "$#" -gt 3 ]; then
    printf 'Usage: %s BASEOS_MOUNT FRONTEND_ZIP [PICO8_DIRECTORY]\n' "$0" >&2
    exit 2
fi

card=$(CDPATH='' cd -- "$1" && pwd)
if [ "$card" = / ] || [ ! -f "$card/baseos.conf" ] || [ ! -w "$card" ]; then
    printf 'Select the writable BaseOS card root containing baseos.conf.\n' >&2
    exit 1
fi
package=$2
if [ ! -f "$package" ] || [ ! -r "$package" ]; then
    printf 'Select a readable RG28XX BaseOS frontend ZIP.\n' >&2
    exit 1
fi
# Give unzip an absolute path even when the filename starts with a dash.
case "$package" in /*) ;; *) package="$PWD/$package" ;; esac
pico=${3:-}
if [ -n "$pico" ]; then
    if [ -d "$pico/pico-8" ]; then pico="$pico/pico-8"; fi
    if [ ! -r "$pico/pico8_64" ] || [ ! -r "$pico/pico8.dat" ]; then
        printf 'PICO-8 files pico8_64 and pico8.dat are required in %s\n' "$pico" >&2
        exit 1
    fi
fi

stage=$(mktemp -d)
trap 'rm -rf -- "$stage"' EXIT
trap 'exit 1' HUP INT TERM
unzip -q "$package" -d "$stage"
if [ ! -f "$stage/System/launch_frontend.sh" ] ||
    [ ! -f "$stage/.system/h700/bin/minui.exe" ] ||
    [ ! -f "$stage/.system/h700/runtime/zero-loader.exe" ] ||
    [ ! -d "$stage/Emus" ]; then
    printf 'The ZIP does not contain an RG28XX BaseOS frontend.\n' >&2
    exit 1
fi
if [ -n "$pico" ] && { [ ! -f "$stage/.system/h700/pico8/launch.sh" ] ||
    [ ! -f "$stage/.system/h700/pico8/pico8-bridge.so" ]; }; then
    printf 'The frontend ZIP does not include the native PICO-8 bridge.\n' >&2
    exit 1
fi
mkdir -p "$card/.system" "$card/Emus" "$card/System" "$card/Roms/Pico-8 (P8)"
for folder in .system Emus System; do
    cp -R "$stage/$folder/." "$card/$folder/"
done
for system in "$stage/Roms/"*/; do
    [ -d "$system" ] || continue
    mkdir -p "$card/Roms/$(basename "$system")"
done
if [ -f "$stage/README-MinUI-Zero.txt" ]; then
    cp "$stage/README-MinUI-Zero.txt" "$card/"
fi
if [ -n "$pico" ] || [ -f "$card/Bios/P8/zero-loader.exe" ]; then
    mkdir -p "$card/Bios/P8"
    cp "$stage/.system/h700/runtime/zero-loader.exe" "$card/Bios/P8/zero-loader.exe"
fi
if [ -n "$pico" ]; then
    cp "$pico/pico8_64" "$pico/pico8.dat" "$card/Bios/P8/"
fi

if [ ! -e "$card/lists.txt" ]; then
    cat > "$card/lists.txt" <<'LISTS'
# Add one list name per line. Favorites is always available.
# Weekend Picks
# Kids
LISTS
fi

old_music="$card/Tools/h700/Music.pak"
if [ -f "$old_music/launch.sh" ] &&
    grep -Fxq 'exec sh "$SDCARD_PATH/Emus/h700/MEDIA.pak/launch.sh" --music' "$old_music/launch.sh"; then
    rm -- "$old_music/launch.sh"
    rmdir -- "$old_music" 2>/dev/null || :
fi
sync
printf 'Installed MinUI Zero on %s.\n' "$card"
