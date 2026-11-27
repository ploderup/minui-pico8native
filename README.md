# P8-NATIVE for MinUI (Miyoo Mini Plus)

Run PICO-8 carts in the official PICO-8, rather than an emulator, from stock
[MinUI](https://github.com/shauninman/MinUI) on the Miyoo Mini Plus.

MinUI's own native PICO-8 pak only exists for the RGB30. On the Mini, MinUI
plays carts with fake-08, which is an emulator and doesn't run every cart.
This pak uses the Raspberry Pi build of PICO-8, which runs on the Mini through
the Miyoo-specific SDL2 library that Onion OS uses for its own native PICO-8.

## Install

1. Unzip `P8-NATIVE-miyoomini.zip` and copy its `Emus`, `Roms` and `Bios`
   folders to the root of your MinUI SD card, merging with what's there.
2. Get PICO-8 for Raspberry Pi from your Lexaloffle account or Humble/itch
   library (e.g. `pico-8_0.2.6b_raspi.zip`). Either:
   - copy that zip, as is, into `/Bios/P8-NATIVE/` (it's unpacked on the
     first launch), or
   - copy `pico8_dyn` and `pico8.dat` from inside it into `/Bios/P8-NATIVE/`.
3. Put carts (`.p8` or `.p8.png`) in `/Roms/Pico-8 (P8-NATIVE)/`.

The PICO-8 files aren't included because they're Lexaloffle's to sell.

## Playing

| Mini button | PICO-8 |
|---|---|
| D-pad | arrows |
| A | O (Z) |
| B | X |
| START | pause menu |
| X | Esc |
| **Hold MENU 1 second** | **quit to MinUI** |

Cart save data lives in `/Saves/P8-NATIVE/.lexaloffle/pico-8/cdata/`.
Logs are written to `/.userdata/miyoomini/logs/P8-NATIVE.txt`.

Because PICO-8 runs as its own program, MinUI's in-game menu, save states,
sleep and quicksave/auto-resume aren't available in it.

## How it works

`launch.sh`:

- sends PICO-8's sound through MinUI's own path (the stock audioserver, via
  SDL2's `dsp` driver and MinUI's preloaded libpadsp), so MinUI's volume
  buttons keep working. An empty `/Saves/P8-NATIVE/mmiyoo-audio` file switches
  to Onion's method instead: stop audioserver and let the Miyoo SDL2 driver
  use the audio hardware directly;
- enforces the display settings in PICO-8's `config.txt` that the Miyoo SDL2
  driver needs (wrong ones give a black screen);
- turns on MinUI's swap file and raises the CPU clock, as Onion does;
- runs `pico8_dyn` with the bundled libraries, plus `p8exit`, a small watcher
  that ends PICO-8 when MENU is held.

## Building

`./build.sh` compiles `p8exit` (freestanding, so it only needs `clang` and
`ld.lld`, no ARM toolchain) and writes `dist/P8-NATIVE-miyoomini.zip`.
GitHub Actions runs the same script on every push.

## Credits and licences

The libraries in `P8-NATIVE.pak/lib`, the bezel and digit images in
`P8-NATIVE.pak/res`, the button map and the config values come from
[Onion OS](https://github.com/OnionUI/Onion) (GPL-3.0), in particular its
PICO-8 standalone package and the Miyoo SDL2 port it ships. See
[THIRD-PARTY.md](THIRD-PARTY.md). This repository is GPL-3.0.

PICO-8 is © Lexaloffle Games and is not included.
