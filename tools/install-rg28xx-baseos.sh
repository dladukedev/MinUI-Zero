#!/bin/sh
# Install the RG28XX BaseOS frontend to the mounted card, including its owner's PICO-8 files.
set -eu

if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
    printf 'Usage: %s BASEOS_MOUNT [PICO8_DIRECTORY]\n' "$0" >&2
    exit 2
fi

repo=$(CDPATH='' cd -- "$(dirname "$0")/.." && pwd)
artifacts="$repo/.notes/2026-11-17-baseos-zip"
package=MinUI-Zero-RG28XX-BaseOS-playtest-dev.zip
pico=${2:-"$HOME/Downloads/pico-8_0.2.7a6_raspi/pico-8"}
if [ -d "$pico/pico-8" ]; then pico="$pico/pico-8"; fi
card=$(CDPATH='' cd -- "$1" && pwd)
if [ "$card" = / ] || [ ! -f "$card/baseos.conf" ] || [ ! -w "$card" ]; then
    printf 'Select the writable BaseOS card root containing baseos.conf.\n' >&2
    exit 1
fi
if [ ! -r "$pico/pico8_64" ] || [ ! -r "$pico/pico8.dat" ]; then
    printf 'PICO-8 files pico8_64 and pico8.dat are required in %s\n' "$pico" >&2
    exit 1
fi
(cd "$artifacts" && sha256sum -c playtest-artifact.sha256)

stage=$(mktemp -d)
trap 'rm -rf -- "$stage"' EXIT
trap 'exit 1' HUP INT TERM
unzip -q "$artifacts/$package" -d "$stage"
mkdir -p "$card/.system" "$card/Emus" "$card/System" "$card/Tools" \
    "$card/Bios/P8" "$card/Saves/P8" "$card/Music" \
    "$card/Roms/Movies (MEDIA)" "$card/Roms/Pico-8 (P8)"
for folder in .system Emus System Tools; do
    cp -R "$stage/$folder/." "$card/$folder/"
done
for system in "$stage/Roms/"*/; do
    [ -d "$system" ] || continue
    mkdir -p "$card/Roms/$(basename "$system")"
done
cp "$stage/README-MinUI-Zero.txt" "$card/"
cp "$stage/.system/h700/runtime/zero-loader.exe" "$card/Bios/P8/zero-loader.exe"
cp "$pico/pico8_64" "$pico/pico8.dat" "$card/Bios/P8/"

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
