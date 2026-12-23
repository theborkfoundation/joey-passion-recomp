# joey-passion-recomp

A native Linux port of **Yu-Gi-Oh! Power of Chaos: Joey the Passion** (Konami, PC 2004), made by **static
recompilation**. The original Win32 x86 executable (`Joey_Pc.exe`) is translated to C, compiled natively and run on
a small reimplementation of the parts of Windows and DirectX the game uses.

It is fully playable: graphics, text, mouse/gamepad, music, voices, LAN duels, and Konami's original rules and duel
AI, unchanged.

> **You need your own copy of the game.** This repository contains no Konami files or code: no executable, no
> `.dat` archives, no music, and none of the C generated from the executable. That code is Konami's code in
> translated form, so it is generated locally in `build/`. For the same reason, no prebuilt binaries are
> published: every build contains the translated game code, so build it from your own copy.
>
> This is an unofficial fan project. It is not affiliated with, endorsed by or sponsored by Konami.
> Yu-Gi-Oh! and Power of Chaos are trademarks of their respective owners.

## How it works

```
Joey_Pc.exe ──► tools/lifter/funcs.py ──► functions (8,651, 96 % of .text)
           └──► tools/lifter/lift.py  ──► build/all/lifted_*.c  (one C function per x86 function)
                                               │
runtime/  (virtual CPU, guest memory, dispatch) ┤
host/     (KERNEL32, USER32, GDI32, DirectDraw, ├──► native binary
           DirectInput, DirectSound, threads…)  ┘
```

- **x86→C translator**: covers the whole binary (integer ALU and flags, x87, MMX, string operations…). Registers
  and flags become C locals, and game memory is a flat 32-bit space.
- **Verification**: `make difftest` runs each function in Unicorn (original x86) and in its translated form
  from the same state, then compares registers and memory. 3,572 functions match with 0 mismatches. The rest call
  into Windows and are validated by playing.
- **Host layer**: implements the ~190 Windows functions the game imports and the DirectX 1–3 interfaces it uses
  (IDirectDraw, IDirectInputA, IDirectSound, DirectPlay 8) on top of SDL2 / SDL2_ttf.

Technical details, file formats and the development log are in [`NOTES.md`](NOTES.md).

## Getting the game files

Extract the game from your installer or CD (the installer is usually Inno Setup):

```sh
innoextract -e -d /tmp/joey "path/to/installer.exe"
mkdir -p game && mv /tmp/joey/app/* game/          # Joey_Pc.exe, Data.dat, Voice.dat, Voice/, ...
# If your Voice.dat has no music (stream\m_*.wav), extract it from one that does:
.venv/bin/python -I tools/extract_music.py "path/to/Voice.dat-with-music" game/Voice/Joey/Spanish/Stream
```

`game/`, `build/` and `work/` are git-ignored. Never commit anything from them.

## Building and playing on Linux

Requirements: a C compiler and SDL2 + SDL2_ttf development packages, Python 3 (and optionally `innoextract` to
unpack the installer). On Debian/Ubuntu:

```sh
sudo apt install build-essential libsdl2-dev libsdl2-ttf-dev python3-venv innoextract
python3 -m venv .venv && .venv/bin/pip install -r requirements.txt
make lift          # analyze and translate the exe (~40 s)
make -j10 host     # compile (~15 s on 10 cores)
make run
```

Useful options:
- `build/all/joey -v game`: verbose API call log.
- `kill -USR1 <pid>`: dumps the screen to `$JOEY_DUMP` (BMP).
- `JOEY_AUDIO_DUMP=f.raw`: records the audio mix.
- `JOEY_LCID`: changes the reported language.
- `JOEY_FONT` / `JOEY_FONT_JP`, or `game/fonts/{regular,jp}.ttf`: change the fonts.

### Cross-compiling for Linux arm64 (zig)

Requirements: [zig](https://ziglang.org/download/) in `PATH` (tested with 0.17.1), plus `pkg-config`, `curl` and `dpkg-deb`. No arm64 C toolchain or SDL2 development packages are needed.

```sh
make lift
make -j10 arm64          # -> build/arm64/joey (aarch64 ELF)
```

`make arm64` compiles the lifted code and host layer with `zig cc -target aarch64-linux-gnu.2.39`
and links against an arm64 SDL2/SDL2_ttf sysroot. If `.sysroot-arm64` is missing, the build fetches it
automatically using `tools/fetch-arm64-sysroot.sh`; you can also run `make sysroot` yourself. The script
downloads pinned Ubuntu 24.04 arm64 SDL2/SDL2_ttf development packages (verified by SHA-256) into
`.sysroot-arm64/` (git-ignored). zig supplies the C compiler and glibc; the sysroot only provides arm64 SDL2
headers, link libraries and pkg-config files.

Override the target glibc or point at an existing sysroot:

```sh
make -j10 arm64 ZIG_TARGET=aarch64-linux-gnu.2.39 SYSROOT=/path/to/arm64-sysroot
```

The default target matches Ubuntu 24.04 (glibc 2.39). On the arm64 target, install the SDL2 runtime packages
(`libsdl2-2.0-0` and `libsdl2-ttf-2.0-0` on Debian/Ubuntu) and run `build/arm64/joey game` with the game files
in `game/` (or pass another game directory).

### PortMaster package (arm64)

```sh
make -j10 portmaster        # builds build/arm64/joey and runs packaging/package-portmaster.sh
# or, to reuse an existing arm64 build:
packaging/package-portmaster.sh --no-build
```

Outputs `dist/joey-portmaster/` and `dist/joey-portmaster.zip`. The zip contains the PortMaster launcher
`Yu-Gi-Oh! Power of Chaos - Joey the Passion.sh` and a `joey/` folder (`joey`, `joey.ini`, `fonts/Arimo.ttf`,
licenses). No game data is included. On the device, extract the zip to the PortMaster `ports/` directory and copy
your game files into `ports/joey/gamedata/` (`Joey_Pc.exe`, `Data.dat`, `Voice.dat`; `Region.dat` is optional).
The bundled `joey.ini` maps a gamepad through PortMaster's `gptokeyb2` (A/B click, right stick moves the cursor,
D-pad/left stick arrows, L1/R1 scroll).

## Controls

You play with mouse and keyboard as on the original PC game. A connected gamepad moves the cursor and clicks.

| Gamepad | Action |
|---|---|
| Left stick or D-pad | move the cursor |
| Cross / A | left click |
| Circle / B | right click |
| START | Esc (menu / cancel) |

## LAN duels

"Duel mode → LAN duel" works between any copies of this port on the same network. It does not work with the original
Windows game, because the network protocol is the port's own.
1. One player picks Host and the other picks Guest.
2. The host shows up in the guest's list on its own.

It uses UDP and TCP on port 2573. The firewall may ask for permission the first time.

## Changes from the original game

- **Cross-game Power of Chaos features** (`host/hle_game.c`). The "All cards" list and the "Complete Power of
  Chaos card game" option (Options → Set deck) normally require having played Yugi or Kaiba. Here they are always
  available, and post-duel reward cards come from the whole trilogy's collection (771 cards), not only Joey's. No
  cards are granted and the save is not modified.

## Extra tools

**Card art addon** (for example the "AIO anime style cards" pack): writes a copy of `Data.dat` with the
addon's `card/*.bmp` and `mini/*.bmp` images. The original is not modified.

```sh
.venv/bin/python -I tools/apply_card_addon.py game/Data.dat path/to/addon build/Data_anime.dat
```

Then use `build/Data_anime.dat` as `Data.dat`.

## Layout

| Path | Contents |
|---|---|
| `tools/lifter/` | function discovery, the x86→C translator, and the list of functions replaced by native code (`hle.txt`) |
| `tools/` | `Data.dat`/`Voice.dat` extractors (KCEJYUGI + LZSS), `.yga` sprites, card database, differential tests, card art addon, arm64 sysroot fetch |
| `runtime/` | guest CPU and memory, call dispatch, MMX, native CRT implementations |
| `host/` | Windows and DirectX on SDL2. `hle_game.c` holds game logic changes, `prof.c` a profiler |
| `packaging/` | PortMaster launcher, gptokeyb2 profile and zip packager (`dist/joey-portmaster.zip`) |
| `tests/` | translated LZSS test and the differential-test library |

## Known limitations

- The window can't be resized.

## License

The source code in this repository is released under the [MIT License](LICENSE). The license does not cover the
game itself or any code generated from its executable. The bundled Arimo font is under the SIL Open Font License
(`assets/fonts/OFL-Arimo.txt`).
