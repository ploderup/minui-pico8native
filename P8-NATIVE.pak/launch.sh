#!/bin/sh
# Native PICO-8 for MinUI on the Miyoo Mini / Mini Plus.
#
# MinUI runs this with the cart's path as $1. It needs the official
# Raspberry Pi build of PICO-8 (pico8_dyn + pico8.dat), which you supply in
# /Bios/P8-NATIVE/, either as the two files or as Lexaloffle's raspi zip.
#
# Hold MENU for one second to quit back to MinUI.

PAK_DIR="$(cd "$(dirname "$0")" && pwd)"
EMU_TAG="$(basename "$PAK_DIR" .pak)"
ROM="$1"

BIN_DIR="$BIOS_PATH/$EMU_TAG"
HOME_DIR="$SAVES_PATH/$EMU_TAG"
P8_DIR="$HOME_DIR/.lexaloffle/pico-8"
LOG="$LOGS_PATH/$EMU_TAG.txt"

mkdir -p "$BIN_DIR" "$P8_DIR" "$LOGS_PATH"
exec >"$LOG" 2>&1
echo "p8-native: $(date) rom=$ROM"

# --- PICO-8 itself (bring your own) ------------------------------------------

if [ ! -f "$BIN_DIR/pico8_dyn" ] || [ ! -f "$BIN_DIR/pico8.dat" ]; then
	ZIP="$(ls "$BIN_DIR"/pico-8*raspi*.zip 2>/dev/null | tail -n 1)"
	if [ -n "$ZIP" ]; then
		echo "p8-native: unpacking $ZIP"
		TMP="$BIN_DIR/.unpack"
		rm -rf "$TMP" && mkdir -p "$TMP"
		if unzip -o "$ZIP" -d "$TMP" >/dev/null; then
			for f in pico8_dyn pico8.dat; do
				src="$(find "$TMP" -name "$f" | head -n 1)"
				[ -n "$src" ] && cp "$src" "$BIN_DIR/$f"
			done
		fi
		rm -rf "$TMP"
		sync
	fi
fi

if [ ! -f "$BIN_DIR/pico8_dyn" ] || [ ! -f "$BIN_DIR/pico8.dat" ]; then
	echo "p8-native: pico8_dyn and/or pico8.dat missing from $BIN_DIR"
	show.elf "$PAK_DIR/missing.png"
	sleep 5
	exit 1
fi
chmod +x "$BIN_DIR/pico8_dyn" 2>/dev/null

# --- PICO-8 config -----------------------------------------------------------

[ -f "$P8_DIR/sdl_controllers.txt" ] || cp "$PAK_DIR/home/.lexaloffle/pico-8/sdl_controllers.txt" "$P8_DIR/"

# These display settings are the ones the Miyoo SDL2 driver needs; a wrong
# value here gives a black screen, so reset them on every launch (as Onion does).
CFG="$P8_DIR/config.txt"
touch "$CFG"
set_cfg() {
	if grep -q "^$1 " "$CFG"; then
		sed -i "s|^$1 .*|$1 $2|" "$CFG"
	else
		echo "$1 $2" >>"$CFG"
	fi
}
set_cfg window_size "640 480"
set_cfg screen_size "640 480"
set_cfg windowed 0
set_cfg window_position "-1 -1"
set_cfg frameless 1
set_cfg fullscreen_method 2
set_cfg blit_method 0
set_cfg transform_screen 134
set_cfg host_framerate_control 0
set_cfg foreground_sleep_ms 5
set_cfg root_path "$(dirname "$ROM")/"
set_cfg cdata_path "$P8_DIR/cdata/"
mkdir -p "$P8_DIR/cdata"

# The SDL2 driver reads its button map and bezel paths from ./cfg/onioncfg.json.
mkdir -p "$PAK_DIR/cfg"
sed "s|@PAK@|$PAK_DIR|g" "$PAK_DIR/onioncfg.json.in" >"$PAK_DIR/cfg/onioncfg.json"

# --- audio -------------------------------------------------------------------

# MinUI routes sound through the stock audioserver (via libpadsp). The Miyoo
# SDL2 driver talks to the audio hardware directly instead, which it can't do
# while audioserver holds it, so stop it for the session and restart it after.
AO=/proc/mi_modules/mi_ao/mi_ao0
VOL="$(awk '/LineOut/ {gsub(",", "", $8); print $8; exit}' "$AO" 2>/dev/null)"
MUTE="$(awk '/LineOut/ {print $6; exit}' "$AO" 2>/dev/null)"
RESTART_AUDIO=""
if pidof audioserver >/dev/null 2>&1; then
	RESTART_AUDIO=plus
	pkill -9 -f audioserver
elif pidof audioserver.mod >/dev/null 2>&1; then
	RESTART_AUDIO=mini
	killall -q audioserver.mod
fi
unset LD_PRELOAD
if [ -n "$VOL" ] && [ -e "$AO" ]; then
	(
		for _ in 1 2 3 4 5 6 7 8 9 10; do
			echo "set_ao_volume 0 ${VOL}dB" >"$AO"
			echo "set_ao_volume 1 ${VOL}dB" >"$AO"
			[ -n "$MUTE" ] && echo "set_ao_mute $MUTE" >"$AO"
			sleep 0.3
		done
	) &
fi

# --- run ---------------------------------------------------------------------

command -v needs-swap >/dev/null 2>&1 && needs-swap # MinUI turns it off again afterwards
overclock.elf "${CPU_SPEED_PERF:-1488000}"

ORIG_LD_LIBRARY_PATH="$LD_LIBRARY_PATH"
cd "$PAK_DIR"
export LD_LIBRARY_PATH="$PAK_DIR/lib:$LD_LIBRARY_PATH"
export SDL_VIDEODRIVER=mmiyoo SDL_AUDIODRIVER=mmiyoo EGL_VIDEODRIVER=mmiyoo
export HOME="$HOME_DIR"

"$BIN_DIR/pico8_dyn" -preblit_scale 3 -run "$ROM" &
P8_PID=$!
"$PAK_DIR/bin/p8exit" "$P8_PID" &
EXIT_PID=$!
wait "$P8_PID"
echo "p8-native: pico8_dyn exited with $?"
kill "$EXIT_PID" 2>/dev/null

# --- restore -----------------------------------------------------------------

case "$RESTART_AUDIO" in
plus) LD_LIBRARY_PATH="$ORIG_LD_LIBRARY_PATH" /customer/app/audioserver -60 >/dev/null 2>&1 & ;;
mini) LD_LIBRARY_PATH="$ORIG_LD_LIBRARY_PATH" LD_PRELOAD=as_preload.so audioserver.mod >/dev/null 2>&1 & ;;
esac
sync
