#!/bin/sh
# original.sh LIST LOG PASSES: one run of the original in MAME's 48K Spectrum.
# PINESY is the emulator, BATTY_ROMS the folder of its ROM sets.
: "${PINESY:=/Applications/Pinesy.app/Contents/MacOS/Pinesy}"
: "${BATTY_ROMS:?the folder that has the spectrum ROM set of MAME}"
here=$(cd "$(dirname "$0")" && pwd); mkdir -p "$here/../../build/test"
w=$(mktemp -d "$here/../../build/test/run.XXXXXX")
BATTY_LIST=$1 BATTY_LOG=$2 BATTY_PASSES=$3 BATTY_TAP="$here/../../original/batty.tap" SDL_VIDEODRIVER=dummy \
timeout -k 5 "${BATTY_TIME:-100}" "$PINESY" -- spectrum -rompath "$BATTY_ROMS" -video none -sound none -nothrottle \
 -skip_gameinfo -noplugins -autoboot_script "$here/original.lua" -autoboot_delay 0 -cfg_directory "$w" -nvram_directory "$w" \
 -snapshot_directory "${BATTY_SNAPS:-$w}" > "$w/out" 2>&1
tail -3 "$w/out" | grep -v '^Average' ; rm -r "$w"
