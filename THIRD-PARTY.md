# Third-party files

Everything in `P8-NATIVE.pak/lib` and `P8-NATIVE.pak/res` is redistributed
unmodified from [Onion OS](https://github.com/OnionUI/Onion) (GPL-3.0),
commit 07505ea:

| File | Onion path | Upstream project and licence |
|---|---|---|
| `libSDL2-2.0.so.0` | `static/packages/RApp/PICO-8 (PICO-8 standalone)/RApp/PICO-8/lib/` | SDL2 with the Miyoo Mini "mmiyoo" video/audio driver (sdl2_miyoo, by steward-fu, XK9274 and others). zlib licence |
| `libSDL2_image-2.0.so.0`, `libSDL2_ttf-2.0.so.0` | same | SDL_image / SDL_ttf. zlib licence |
| `libEGL.so` | same | EGL shim for the mmiyoo driver |
| `libjson-c.so.5` | same | json-c. MIT |
| `libneon.so` | same | NEON helper library from the Miyoo Mini community toolchain |
| `libz.so.1` | same | zlib. zlib licence |
| `libGLESv2.so`, `libglapi.so.0`, `libpng16.so.16` | `static/build/.tmp_update/lib/parasyte/` | Mesa (MIT); libpng (libpng licence) |
| `libfreetype.so.6`, `libbz2.so.1.0`, `libshmvar.so` | `static/build/miyoo/lib/` | FreeType (FTL/GPL-2.0); bzip2 (BSD-style); Miyoo vendor library |
| `res/` | `static/packages/RApp/PICO-8 (PICO-8 standalone)/RApp/PICO-8/res/` | Onion OS bezel and digit art |

`P8-NATIVE.pak/home/.lexaloffle/pico-8/sdl_controllers.txt` and the values in
`P8-NATIVE.pak/onioncfg.json.in` and `launch.sh`'s display settings also come
from Onion's PICO-8 package.

Source for these components is available from the Onion OS repository and the
upstream projects listed above.
