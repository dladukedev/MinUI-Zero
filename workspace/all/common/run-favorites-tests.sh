#!/bin/sh
# Host test for Favorites, end to end on a clean card: minarch keys the running game (Game_findM3U),
# utils.c writes and reads the list (Lists_toggle / Favorites_has), the launcher decides whether
# which entries the Favorites list shows (getList). No device, no toolchain, no SDL.
#
# Every piece is EXTRACTED from the shipping sources, never copied, so the test cannot drift. The
# one thing it has to mirror is minarch's key expression; the grep below fails the run if that
# expression or Game_open's use of Game_findM3U ever changes, so the mirror gets revisited.
#
# Why this exists: v1.8.0/v1.8.1 shipped a favorites key that named a file that never exists, so
# every single-disc game in a folder shared one entry and the Favorites row never appeared. Every
# test device already had favorites saved under the older, correct key, so nobody saw it
# (r/trimui, 2026-09-28). This test starts from an empty card on purpose.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
MINARCH="$HERE/../minarch/minarch.c"
MINUI="$HERE/../minui/minui.c"
UTILS="$HERE/utils.c"
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT

grep -qF 'Game_findM3U(game.path, game.m3u_path, sizeof(game.m3u_path));' "$MINARCH" || { echo "Game_open no longer fills game.m3u_path via Game_findM3U: update favorites_test.c"; exit 1; }
grep -qF 'GFX_editLists(screen, game.m3u_path[0] ? game.m3u_path : game.path,' "$MINARCH" || { echo "minarch's favorites key expression changed: update favorites_key() in favorites_test.c"; exit 1; }

{
	grep -E '^#define (MAX_PATH|SHARED_USERDATA_PATH|FAVORITE_PATH|ROMS_PATH|MUSIC_PATH|LEGACY_MUSIC_PATH|FOCUS_LIST_PATH|LIST_CONFIG_PATH|SYSTEM_PATH|PAKS_PATH) ' "$HERE/defines.h"
	awk '/^int (prefixMatch|suffixMatch|exactMatch|hide)\(/,/^}/' "$UTILS"
	awk '/^void getEmuName\(/,/^}/' "$UTILS"
	awk '/^void normalizeNewline\(/,/^}/' "$UTILS"
	awk '/^void trimTrailingNewlines\(/,/^}/' "$UTILS"
	awk '/^int exists\(char\* path\) \{/,/^}/' "$UTILS"
	grep -E '^#define LIST_(LIMIT|NAME_SIZE) |^typedef char ListName' "$HERE/utils.h"
	awk '/^void getFile\(/,/^}/; /^void getDisplayName\(/,/^}/; /^int (isMusicTrack|isMusicAlbumPath|hasMusicTracks)\(/,/^}/; /^const char\* resolveLegacyMusicTrack\(/,/^}/; /^(static const char\* |int |void )Lists_[[:alpha:]]+\(/,/^}/' "$UTILS"
	awk '/^int Favorites_has\(/,/^}/' "$UTILS"
	awk '/^static int Game_findM3U\(/,/^}/' "$MINARCH"
	awk '/^static int hasEmu\(.*\) \{/,/^}/' "$MINUI"
	awk '/^typedef struct Array \{/,/^} Array;/; /^static Array\* Array_new\(/,/^}/; /^static void Array_(push|free)\(/,/^}/; /^enum EntryType \{/,/^};/; /^typedef struct Entry \{/,/^} Entry;/; /^static Entry\* Entry_new\(/,/^}/; /^static void Entry_free\(/,/^}/; /^static int EntryArray_sortEntry\(/,/^}/; /^static void EntryArray_(sort|free)\(/,/^}/' "$MINUI"
	awk '/^static int (isMediaPath|isMovieFile|isTrackPath|contentEntryType|favoriteAvailable)\(/,/^}/; /^static Array\* getList\(.* \{/,/^}/' "$MINUI"
} > "$OUT/favorites_extracted.h"

for SYM in 'define MAX_PATH ' 'define SHARED_USERDATA_PATH ' 'define FAVORITE_PATH ' normalizeNewline trimTrailingNewlines exists Lists_relative Lists_has Lists_toggle getList Favorites_has Game_findM3U hasEmu isMediaPath isMovieFile favoriteAvailable; do
	case "$SYM" in define*) PAT="$SYM" ;; *) PAT="$SYM(" ;; esac
	grep -qF "$PAT" "$OUT/favorites_extracted.h" || { echo "extraction missed $SYM"; exit 1; }
done

# SDCARD_PATH is pasted into string literals (FAVORITE_PATH), so it has to be a literal too: the temp card root.
SD="$OUT/sd"
mkdir -p "$SD"
cc -std=gnu99 -g -fsanitize=address -fno-omit-frame-pointer -Wall -Wno-deprecated-declarations \
   -DPLATFORM=\"h700\" -DSDCARD_PATH="\"$SD\"" -I"$OUT" "$HERE/favorites_test.c" -o "$OUT/favorites_test"
"$OUT/favorites_test"
