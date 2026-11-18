#!/bin/sh
# h700 P8 pak. Standard MinUI boilerplate: the launcher entry point
# (paks/MinUI.pak/launch.sh, or the OS-side minui-frontend.sh on our image) exports every path,
# PATH, LD_LIBRARY_PATH, the measured panel rate and the ALSA driver, so a pak only names its core.
# Normalized 2026-08-26 from bespoke per-pak scripts that re-exported all of it 15 times over.

EMU_EXE=fake08

###############################

EMU_TAG=$(basename "$(dirname "$0")" .pak)
ROM="$1"
mkdir -p "$BIOS_PATH/$EMU_TAG"
mkdir -p "$SAVES_PATH/$EMU_TAG"
# The RG28XX BaseOS development package can use the owner-installed native runtime.
NATIVE="$SYSTEM_PATH/pico8/launch.sh"
if [ "$DEVICE" = rg28xx-h ] && [ -r "$NATIVE" ] &&
	[ -x "$BIOS_PATH/P8/zero-loader.exe" ] &&
	[ -r "$BIOS_PATH/P8/pico8_64" ] && [ -r "$BIOS_PATH/P8/pico8.dat" ]; then
	exec sh "$NATIVE" "$ROM" > "$LOGS_PATH/$EMU_TAG.txt" 2>&1
fi
HOME="$USERDATA_PATH"
cd "$HOME"
minarch.elf "$CORES_PATH/${EMU_EXE}_libretro.so" "$ROM" > "$LOGS_PATH/$EMU_TAG.txt" 2>&1
