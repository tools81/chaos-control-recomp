# Chaos Control (CD-i) static recompilation

A native Windows build of *Chaos Control* (Philips CD-i, USA disc, V1.15,
February 1995). The game's 68000 program `cdi_cc` is translated ahead of time
into C and runs on the runtime below, which now also emulates the **Digital
Video (FMV) cartridge** the game requires: MPEG-1 video and MPEG-1 Layer II
audio streamed from the disc.

## Building and playing

1. Put the disc image in `rom/` (`Chaos Control (USA).bin` + `.cue`, raw
   2352-byte sectors). It is not part of this project.
2. Run `build.bat` (Visual Studio 2022, CMake 3.19+, Python 3.8+).
3. Run `chaoscontrol.exe`.

| Action | Mouse | Keyboard | Gamepad |
|--------|-------|----------|---------|
| Aim / move the pointer | move | arrow keys (Shift: faster) | left stick, d-pad |
| Fire / select (button 1) | left button | Z, Space, A | A |
| Button 2 | right button | X, Ctrl, S | B, Y |
| Save state / next slot / load state | | F2 / F3 / F4 (10 slots) | |
| Invincibility (player only) | | F5 | |
| Sprite interpolation on/off | | F6 | |
| Run-ahead 0 / 1 / 2 fields | | F7 | |
| Aspect / filter / fullscreen | | F9 / F10 / F11 (or Alt+Enter) | |
| Quit | | Esc | |

Clicking in the window confines the hidden mouse cursor to it until the window
loses focus (Alt+Tab). The program is portable: settings, NVRAM saves (high
scores), save states and `recomp.log` are kept in `saves/`, and the disc image
path in `chaoscontrol.ini`, both next to the executable. Without a configured
image the game asks for the `.cue`/`.bin` on first start.

## Version 1.0 features

* **Save states** (`runtime/state.c`): the whole machine (CPU, RAM in use,
  kernel, CDFM, display tables, audio, the MPEG decoders mid-stream, sprite
  interpolation) is serialised. F2 saves to `saves/state_N.sav`, F3 picks the
  slot (0-9), F4 loads. A state loaded in a new process reproduces the run
  frame for frame.
* **Run-ahead** (`runtime/frame.c`, default 1 field, F7 for 0/1/2): after each
  field the machine is snapshotted, N more fields are run with the same input
  and shown, then the snapshot is restored, removing N fields of input lag.
  Run-ahead fields are silent, write no files and compose no pixels except the
  one shown. The frame shown at field N is identical to field N+run-ahead of a
  normal run (checked at the intro, menu and in gameplay).
  To make this possible `F$Sleep` no longer blocks inside the kernel: it
  yields to the scheduler and resumes by re-executing its trap (every OS-9
  trap is an entry point), so each field ends with an empty native stack.
* **Invincibility** (F5): sets the game's own option bit (shield cannot drop
  below 1) and keeps the shield full. Enemies are unaffected.
* **Sprite interpolation** (`runtime/sprites.c`, F6): a hook on the game's
  blitter (`AffSprAsm`, via `"hooks"` in `game.json`) eases each sprite toward
  its new position every 60 Hz field instead of jumping when the 25 fps video
  advances, and redirects the game's erase pass to the drawn positions. Only
  the picture changes; the game's positions and hit tests do not.
* **Cartoon HD / Cartoon HD+ filters** (F10): bilateral smoothing with soft
  banding; HD+ adds outlines and saturation.
* **Update check** (`runtime/update.c`): at start-up the latest GitHub release
  of `tools81/chaos-control-recomp` is compared with `APP_VERSION`; if newer,
  the player is asked, the `.zip` is downloaded and a helper replaces the
  program files (keeping `saves/` and the `.ini`) and restarts the game.
  A private repository needs `update_token=` in the `.ini` or
  `CHAOSCONTROL_GH_TOKEN`. Off with `update_check=0` or `--no-update`.

## Packaging and releases

`powershell -ExecutionPolicy Bypass -File tools\package.ps1` builds the game
and writes to `dist/`:

* `ChaosControl-<ver>-win64.zip`: the portable folder (statically linked
  executable, README, third-party notices);
* `ChaosControl-<ver>-Setup.exe`: an Inno Setup installer
  (`installer/chaoscontrol.iss`) that installs per user without administrator
  rights, asks for the disc image and writes it to `chaoscontrol.ini`.

The version is `APP_VERSION` in `runtime/version.h`. The generated C (`gen/`)
and the disc data are never committed: they are produced from your own disc
image at build time.

## What was added for this game

* **FMV cartridge** (`runtime/fmv.c`): the `/mv` and `/ma` devices (CSD types
  90 and 91), decoding with the bundled `runtime/third_party/pl_mpeg.h`
  (MIT licence, Dominic Szablewski; one local fix for 33-bit timestamps).
  Pictures and audio frames are presented on the MPEG system clock, tied to
  the emulated time at which CDFM delivered each sector. The video plane is
  composited behind UCM planes A and B. See `docs/CDI_NOTES.md` for the API.
* **UCM drawmaps**: `DM_Creat` (the game draws into the returned buffers).
* **CDFM**: `SS_Pause` / `SS_Cont` / `SS_CChan`, and 2324-byte MPEG audio sectors.
* **Tools**: `cdi_extract.py` detects real-time files by sector submode (every
  file on this disc has file number 1); `analyze.py` reads the Microware `.stb`
  symbol file shipped on the disc, so every function has its real name and is
  an entry point, and recognises the `moveq #N,dK / cmp.l dK,dX` switch bound.
  `gen.py` compiles functions over 3000 lines without MSVC's global optimizer
  (one function otherwise took over ten minutes to compile).
* **Runtime**: code inside the module that the analyzer missed now runs in the
  interpreter (logged once per address) instead of stopping the game.
* **Mouse input** for aiming.

The disc's boot program `cdi_change_driver` only swaps the player's audio
driver and then runs `cdi_cc`, so the build starts `cdi_cc` directly.

Checked so far: attract sequence, menus, a new game through the first three
levels and their transition clips, death, the credits and quitting; an
11-minute random-input run; and a frame-exact match between the recompiled
build and `--interp` over 5000 fields.

---

The rest of this file is the original template documentation.

## CD-i static recompilation template

This is a starting point for turning a Philips CD-i game into a native Windows
program. The game's 68000 code is translated ahead of time into C. A runtime
provides the parts of the CD-i the code expects: the CD-RTOS (OS-9) kernel, the
CD file manager, the video decoder (with a Direct3D 11 presenter at any
resolution) and the ADPCM audio processor.

It was extracted from the *Link: The Faces of Evil* project. That build is
bit-identical to a pure-interpreter run of the same game, and this template
reproduces it exactly.

## Starting a new game

1. Copy this folder to a new project folder.
2. Put the disc image (`.bin` + `.cue`, raw 2352-byte sectors) in `rom/`.
3. Edit `game.json`: set `title`, `exe_name`, and the modules to recompile (see
   below).
4. Run `build.bat`. It extracts the program modules from the disc, recompiles
   them into `gen/`, builds with MSVC and copies `<exe_name>.exe` to the project
   root.
5. Run the game, and use the debugging workflow below for anything that breaks.

Requirements: Windows 10+, Visual Studio 2022 (C compiler), CMake 3.19+ and
Python 3.8+. The only third-party code is the bundled single-header pl_mpeg.

### game.json

```json
{
  "title": "My CD-i Game",
  "exe_name": "mygame",
  "modules": [
    {"file": "auto", "base": "0x100000", "extra_entries": [], "a5_table": "auto"},
    {"file": "cdi_bumper", "base": "0xE0000", "a5_table": "auto"}
  ]
}
```

* The **first module** is the program the player boots. `"auto"` reads its name
  from the disc label's application identifier (`extracted/_app.txt`).
* **Other modules** are programs the game loads at run time with F$Load or
  F$Fork, for example the Philips logo "bumper". Each one is recompiled for its
  `base` address, and the runtime places it there. Ranges must not overlap and
  must stay below `0x140000`, where the heap starts. Program modules the game
  loads that are *not* listed still run, slowly, in the built-in interpreter.
* **`extra_entries`** are code addresses the analyzer can't discover, as
  absolute hex values (`base + offset`). The analyzer already finds:
  * call and branch targets;
  * switch tables;
  * MPW A5 jump tables;
  * Microware `move.l #off,dN / jsr (pc,dN.l)` calls;
  * F$Icpt handlers;
  * `lea`/`pea` function pointers that start with `link` or `movem`.
* **`a5_table`**: `"auto"` detects programs built with Apple MPW-style
  toolchains, whose calls go through `jsr N(a5)`.

To see what the analyzer found, run `python tools/analyze.py [module index]`.
It writes a disassembly with recovered function names, from MacsBug symbols if
present, to `build/listing_<module>.asm`.

## Layout

| Path | Contents |
|------|----------|
| `tools/cdi_extract.py` | Green Book filesystem reader. Writes program files and `_app.txt` (`--all` also dumps the real-time streams). |
| `tools/m68k.py` | MC68000 decoder |
| `tools/os9mod.py` | OS-9 module header, idata and irefs |
| `tools/analyze.py` | Code discovery (recursive descent plus the patterns above) |
| `tools/gen.py` | 68000→C generator, flag liveness, dispatch tables, `gen/game_config.h` |
| `tools/config.py` | `game.json` loader |
| `tools/gen_tests.py` | Per-instruction differential tests |
| `tools/bmp2png.py` | Converts frame dumps to PNG |
| `runtime/cpu.c` | Dispatcher and run loop |
| `runtime/interp.c` | 68000 interpreter, for RAM code and the `--interp` reference mode |
| `runtime/alu.c` | Shifts, division and BCD with exact flags |
| `runtime/os9.c` | OS-9 kernel: memory, processes (fork/wait/exit), signals, alarms, paths, NVRAM, CSD |
| `runtime/cdfm.c` | CD file manager: reads, and real-time SS_Play with PCB/PCL/CIL |
| `runtime/video.c` | UCM display control (FCT/LCT), MCD212-style renderer, cursor, pointer |
| `runtime/audio.c` | ADPCM levels A/B/C, sound maps with gapless SM_Out, attenuation |
| `runtime/render_d3d11.c` | GPU presenter: aspect modes and sharp/smooth/CRT filters |
| `runtime/host_win32.c` | Window, input (keyboard and XInput), waveOut, pacing, scripted and fuzz input |
| `test/` | Instruction differential tester and ALU reference vectors |
| `docs/CDI_NOTES.md` | CD-i facts and API codes worked out during the first port |

## Debugging workflow

* **Find what fails.** Unimplemented OS calls and SetStat/GetStat codes are
  logged to `saves/recomp.log`. Fatal errors also show a 68k register dump and a
  stack backtrace with function names.
* **Debug options:**
  * `--trace` / `--trace3` log syscalls with callers, signals and disc activity.
  * `--headless --frames N --dump K` runs fast without a window and writes every
    Kth frame as a BMP.
  * `--script "field:key:dur,..."` scripts input (keys `1 2 L R U D`).
  * `--fuzz SEED` drives the game with random input.
  * `--wav out.wav` records the audio.
* **Check the translation.** Run the same headless session twice, once with
  `--interp`, which executes everything in the interpreter, and compare the
  frame dumps and WAVs. Headless runs are deterministic: emulated time is
  counted in instructions, and the clock uses a fixed epoch. Any difference
  points to a translation bug.
* **Unit-level checks.** `python tools/gen_tests.py` and
  `python test/gen_alu_vectors.py` generate test sources. Then build the
  `insn_test` and `alu_test` targets:

  ```
  cmake --build build\cmake --config Release --target insn_test alu_test
  build\cmake\Release\insn_test.exe rom\<image>.bin 200
  build\cmake\Release\alu_test.exe
  ```

* Code that jumps into RAM is not an error. It runs in the interpreter. Jumps to
  *undiscovered* addresses inside a recompiled module are fatal. Add those
  addresses to `extra_entries`, or teach `analyze.py` the pattern.

## Things a new game may need

* **More CD-RTOS calls.** The runtime implements what the first game used. See
  `docs/CDI_NOTES.md` for what's known and what isn't. The CD-i Full Functional
  Specification (Green Book, May 1994) documents the calls but gives no numeric
  function codes. Infer those from the game's library wrappers: look at the
  `d2` values passed with `os9 I$SetStt`.
* **UCM drawing functions** (DM_/DP_/DR_/RG_ and text). These aren't implemented
  yet because the first game drew everything itself.
* **PAL games.** The CSD in `os9.c` (`write_csd`) advertises a 525-line NTSC
  player and the video runs 240 lines at 60 Hz. A 625-line title needs
  `LI="625"`, 280 lines (`SCREEN_LINES` in `video.c`) and `FIELD_RATE` 50.
* **Full Motion Video** (MPEG cartridge) is supported for the way Chaos Control
  uses it (`mv_cdplay`/`ma_cdplay` from PCL rings filled by CDFM). Host-memory
  play, looping, speed changes and multiple streams are logged as not
  implemented.
