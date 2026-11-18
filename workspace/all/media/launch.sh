#!/bin/sh
PAK_DIR=$(dirname "$0")
export LD_LIBRARY_PATH="$PAK_DIR/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec "$PAK_DIR/media.elf" "$@" > "$LOGS_PATH/Media.txt" 2>&1
