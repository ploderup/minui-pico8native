# MinUI add-ons for the Miyoo Mini Plus

Two add-ons for stock [MinUI](https://github.com/shauninman/MinUI):

- **P8-NATIVE**: native PICO-8.
- **MenuQuit**: hold MENU for a second to quit any of MinUI's own emulators
  (GB, GBC, GBA, NES, SNES, Genesis, PlayStation) back to the menu, and stop
  a MENU tap from opening the in-game menu.

## P8-NATIVE

Run PICO-8 carts in the official PICO-8, rather than an emulator, from stock
[MinUI](https://github.com/shauninman/MinUI) on the Miyoo Mini Plus.

MinUI's own native PICO-8 pak only exists for the RGB30. On the Mini, MinUI
plays carts with fake-08, which is an emulator and doesn't run every cart.
This pak uses the Raspberry Pi build of PICO-8, which runs on the Mini through
the Miyoo-specific SDL2 library that Onion OS uses for its own native PICO-8.

### Install

1. Unzip `P8-NATIVE-miyoomini.zip` and copy its `Emus`, `Roms` and `Bios`
   folders to the root of your MinUI SD card, merging with what's there.
2. Get PICO-8 for Raspberry Pi from your Lexaloffle account or Humble/itch
   library (e.g. `pico-8_0.2.6b_raspi.zip`). Either:
   - copy that zip, as is, into `/Bios/P8-NATIVE/` (it's unpacked on the
     first launch), or
   - copy `pico8_dyn` and `pico8.dat` from inside it into `/Bios/P8-NATIVE/`.
3. Put carts (`.p8` or `.p8.png`) in `/Roms/Pico-8 (P8-NATIVE)/`.

The PICO-8 files aren't included because they're Lexaloffle's to sell.

### Playing

| Mini button | PICO-8 |
|---|---|
| D-pad | arrows |
| A | O (Z) |
| B | X |
| START, X, Y, SELECT, L, R | nothing |
| **Hold MENU 1 second** | **quit to MinUI** |

Cart save data lives in `/Saves/P8-NATIVE/.lexaloffle/pico-8/cdata/`.
Logs are written to `/.userdata/miyoomini/logs/P8-NATIVE.txt`.

Because PICO-8 runs as its own program, MinUI's in-game menu, save states,
sleep and quicksave/auto-resume aren't available in it.

### How it works

`launch.sh`:

- sends PICO-8's sound through MinUI's own path (the stock audioserver, via
  SDL2's `dsp` driver and MinUI's preloaded libpadsp), so MinUI's volume
  buttons keep working. An empty `/Saves/P8-NATIVE/mmiyoo-audio` file switches
  to Onion's method instead: stop audioserver and let the Miyoo SDL2 driver
  use the audio hardware directly;
- enforces the display settings in PICO-8's `config.txt` that the Miyoo SDL2
  driver needs (wrong ones give a black screen);
- turns on MinUI's swap file and raises the CPU clock, as Onion does;
- runs `pico8_dyn` with the bundled libraries, plus `menuquit kill`, a small
  watcher that ends PICO-8 when MENU is held.

## MenuQuit

MinUI's emulator frontend (minarch) has a **Save & Quit** shortcut, unbound
by default, which can only be a MENU+button combo. MenuQuit's paks are
MinUI's stock emulator paks with two changes:

- `launch.sh` binds Save & Quit to MENU+L2 and Hold FF to MENU+R2 in the
  core's user config (`/.userdata/miyoomini/<TAG>-<core>/minarch.cfg`, plus
  any per-game `.cfg` there), leaving other settings as they are. (minarch
  reads shortcut bindings only from those files; `bind` lines in a pak's
  `default.cfg` define game buttons.) Per-system extras from
  `minarch-paks/systems.txt` go there too: GBA is set to Fullscreen scaling.
  It then runs `menuquit` next to minarch. When MENU has been held on
  its own for a second, it presses L2, so minarch writes the game's save
  data and a save state and exits the normal way.

By default a MENU tap no longer opens minarch's in-game menu: on every MENU
press, `menuquit` taps R2 (pressed and released together, so Hold FF turns
fast-forward on and straight off), which makes minarch treat the press as a
combo and ignore the release that would open its menu. To get the in-game
menu back (save states, options), create an empty file named
`enable-game-menu` in `/.userdata/miyoomini/`.

MENU combos (MENU + volume for brightness, other shortcuts) cancel the hold.

**MENU+A resets the game** (minarch's Reset Game shortcut, bound by
`launch.sh`), and **MENU+START opens the in-game menu** even with it
otherwise blocked: `menuquit` sends a MENU release and press, so minarch
sees a fresh MENU press that isn't marked as a combo.

Pressing MENU+L2 yourself does the same thing.

### Install

Unzip `MenuQuit-miyoomini.zip` and copy its `Emus` folder to the root of the
card, merging with what's there. Paks in `/Emus/miyoomini/` take priority
over MinUI's built-in ones in `/.system/`, so nothing in MinUI is changed;
delete them to go back.

Save & Quit saves a state in the in-game menu's current save slot,
replacing what was there.

## Both: getting back to the menu cleanly

MinUI's menu opens its info screen on a quick MENU tap, and a held MENU
still sends events as the menu starts. So once `menuquit` triggers, it takes
the buttons for itself (EVIOCGRAB) until MENU is released (up to 5 s).
MinUI's keymon saw MENU go down but not up, and the kernel won't replay a
release for a key that's already up, so `launch.sh` then restarts keymon;
otherwise it would keep treating the volume buttons as brightness.

## Building

`./build.sh` compiles `menuquit` (freestanding, so it only needs `clang` and
`ld.lld`, no ARM toolchain) and writes `dist/P8-NATIVE-miyoomini.zip` and
`dist/MenuQuit-miyoomini.zip`.
GitHub Actions runs the same script on every push.

## Credits and licences

The libraries in `P8-NATIVE.pak/lib`, the bezel and digit images in
`P8-NATIVE.pak/res`, the button map and the config values come from
[Onion OS](https://github.com/OnionUI/Onion) (GPL-3.0), in particular its
PICO-8 standalone package and the Miyoo SDL2 port it ships. See
[THIRD-PARTY.md](THIRD-PARTY.md). The emulator paks' `launch.sh` and `default.cfg` start from MinUI's own
(`skeleton/SYSTEM/miyoomini/paks/Emus/`). This repository is GPL-3.0.

PICO-8 is © Lexaloffle Games and is not included.
