# DOSBox-X on the Pandory DX

Port of DOSBox-X 2026.12.01 to the Pandory DX cabinet (RK3128, 32-bit ARM, SDL 2.0.7, 640x480).

Build: `PDX=<toolchain checkout> SDLINC=<SDL 2.0.7 include> sh ports/pandory/build.sh <out dir>`
(see the header of `build.sh`; one core takes a couple of hours).

Pandory changes (all under `PANDORY_DX`, which the build script defines):

| File | Change |
|---|---|
| `src/gui/pandory_sdl207.h` (new) | SDL 2.0.7 stubs: keyboard grab, the alt-tab hint, the audio flag |
| `src/gui/pandory_cabinet.h` (new) | the cabinet layer: key table, Start filter, chord, typing mode, menu keys (pure code, unit tested) |
| `src/gui/sdlmain.cpp` | event hook, profile line (`DOSBOXX_PROFILE=1`), key and startup log lines |
| `src/gui/sdl_gui.cpp` | cabinet keys inside the configuration tool |
| `src/gui/sdl_mapper.cpp` | synthetic key binds for the joystick events; a second emulated joystick without hardware |
| `src/gui/sdlmain_linux.cpp` | no `SDL_GetWindowWMInfo` with a NULL window (the device's SDL asserts) |
| `src/hardware/mixer.cpp` | SDL 2.0.7 audio flag; one `audio:` log line |
| `src/hardware/ide.cpp` | no `constexpr` on members of a non-literal class (GCC 6.3) |
| `src/hardware/RetroWaveLib/Platform/Linux_SPI.c` | stub: the toolchain's kernel headers have no `linux/gpio.h` |
| `src/output/output_surface.cpp` | a log line when a screen mode does not fit 640x480 |

Facts found: `--host=arm-linux-gnueabihf` makes configure pick the 64-bit ARM dynamic core (use `armv7l-...`); configure
strips `-O`; MT-32 is enabled only for host CPU `arm`, so it is off here; `output` has only `surface` without OpenGL.

Tests: `tests/pandory/cabinet_test.cpp` (`g++ -std=c++11 -Isrc/gui tests/pandory/cabinet_test.cpp && ./a.out`).
Files for the card: `ports/pandory/dosbox-x.sh` (to `roms_pandory/scripts/`), `dosbox-x.conf`.
