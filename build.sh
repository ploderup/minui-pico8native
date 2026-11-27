#!/bin/sh
# Build the paks and package them:
#   dist/P8-NATIVE-miyoomini.zip  native PICO-8
#   dist/MenuQuit-miyoomini.zip   "hold MENU to quit" for MinUI's own emulators
# Needs: clang and ld.lld (any recent version; no ARM sysroot), zip.
set -eu
cd "$(dirname "$0")"

mkdir -p build dist
clang --target=armv7a-linux-gnueabihf -mcpu=cortex-a7 -mfloat-abi=hard \
	-Os -Wall -Wextra -ffreestanding -fno-stack-protector -nostdlib -static \
	-fuse-ld=lld -Wl,--gc-sections -Wl,-e,_start \
	-o build/menuquit src/menuquit.c

# --- P8-NATIVE ---------------------------------------------------------------
mkdir -p P8-NATIVE.pak/bin
cp build/menuquit P8-NATIVE.pak/bin/menuquit
chmod +x P8-NATIVE.pak/launch.sh P8-NATIVE.pak/bin/menuquit

rm -rf dist/stage dist/P8-NATIVE-miyoomini.zip
mkdir -p dist/stage/Emus/miyoomini "dist/stage/Roms/Pico-8 (P8-NATIVE)" dist/stage/Bios/P8-NATIVE
cp -R P8-NATIVE.pak dist/stage/Emus/miyoomini/
cp README.md dist/stage/Bios/P8-NATIVE/README-P8-NATIVE.md
touch "dist/stage/Roms/Pico-8 (P8-NATIVE)/.keep" dist/stage/Bios/P8-NATIVE/.keep
(cd dist/stage && zip -qr ../P8-NATIVE-miyoomini.zip Emus Roms Bios)
rm -rf dist/stage

# --- MenuQuit: MinUI's stock emulator paks + hold-MENU-to-quit ---------------
rm -rf dist/stage dist/MenuQuit-miyoomini.zip
grep -v '^#' minarch-paks/systems.txt | while read -r tag core; do
	[ -n "$tag" ] || continue
	pak="dist/stage/Emus/miyoomini/$tag.pak"
	mkdir -p "$pak/bin"
	sed -e "s|@TAG@|$tag|g" -e "s|@CORE@|$core|g" minarch-paks/launch.sh.in >"$pak/launch.sh"
	{ cat "minarch-paks/defaults/$tag.cfg"; echo; echo "bind Save & Quit = MENU+L2"; echo "bind Hold FF = MENU+R2"; } >"$pak/default.cfg"
	cp build/menuquit "$pak/bin/menuquit"
	chmod +x "$pak/launch.sh" "$pak/bin/menuquit"
done
(cd dist/stage && zip -qr ../MenuQuit-miyoomini.zip Emus)
rm -rf dist/stage

echo "built dist/P8-NATIVE-miyoomini.zip dist/MenuQuit-miyoomini.zip"
