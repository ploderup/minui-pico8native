#!/bin/sh
# Build the P8-NATIVE pak and package it as dist/P8-NATIVE-miyoomini.zip.
# Needs: clang and ld.lld (any recent version; no ARM sysroot), zip.
set -eu
cd "$(dirname "$0")"

mkdir -p P8-NATIVE.pak/bin dist
clang --target=armv7a-linux-gnueabihf -mcpu=cortex-a7 -mfloat-abi=hard \
	-Os -Wall -Wextra -ffreestanding -fno-stack-protector -nostdlib -static \
	-fuse-ld=lld -Wl,--gc-sections -Wl,-e,_start \
	-o P8-NATIVE.pak/bin/p8exit src/p8exit.c
chmod +x P8-NATIVE.pak/launch.sh P8-NATIVE.pak/bin/p8exit

rm -f dist/P8-NATIVE-miyoomini.zip
mkdir -p dist/stage/Emus/miyoomini "dist/stage/Roms/Pico-8 (P8-NATIVE)" dist/stage/Bios/P8-NATIVE
rm -rf dist/stage/Emus/miyoomini/P8-NATIVE.pak
cp -R P8-NATIVE.pak dist/stage/Emus/miyoomini/
cp README.md dist/stage/Bios/P8-NATIVE/README-P8-NATIVE.md
touch "dist/stage/Roms/Pico-8 (P8-NATIVE)/.keep" dist/stage/Bios/P8-NATIVE/.keep
(cd dist/stage && zip -qr ../P8-NATIVE-miyoomini.zip Emus Roms Bios)
rm -rf dist/stage
echo "built dist/P8-NATIVE-miyoomini.zip"
