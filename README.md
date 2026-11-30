# Duke9500

3D Realms' **Duke Nukem 3D** (1996) on the **Nokia 9500 / 9300 Communicator** (Symbian 7.0s, Series 80 v2.0, ARM925T at 150 MHz, no FPU).

![The first rooftop on the 9500's 640x200 screen, with Duke's ship burning overhead](docs/screenshot.png)

*The first level at the phone's 640x200, rendered by a PC build of the same code (`tools/hostshot`).*

The game runs software rendered on the phone, with sound effects and with the music played by a software FM synth. It is a port of Rockbox's Duke3D, which is Chocolate Duke3D: 3D Realms' GPL game code on Ken Silverman's Build engine.

![An alien trooper sitting on a toilet in the first level](docs/toilet.png)

*Business phone, they said.*

## What's in it

| Path | What |
|---|---|
| `Duke9500/` | The game and the Build engine in one flat folder, with the new drivers (`display_epoc.c`, `sys_epoc.c`), the sound mixer (`fx_epoc.c`), the music synth (`midi_epoc.c`) and the Symbian side (`epocsys.cpp`, `epocaudio.cpp`) |
| `Duke9500/epoc/` | SDK project files, `o2.bat` (recompiles with -O2) and the SIS package (`Duke9500.pkg.txt` is the editable master) |
| `Launcher/` | The Desk application and its icon (`make_icons.py` makes it from the GRP's own art) |
| `tools/` | `check.sh` (host GCC syntax check), `mathtest.c`, `fxtest.c`, `fmtest.c` (renders a GRP's songs to WAV), `hostshot` (the game on a PC, for screenshots), the one-off `port*.py` edits, `make_release.py` |

Rockbox's untouched tree (`upstream\` in `readme.txt`) is not in the repository. It is `apps/plugins/sdl/progs/duke3d` at Rockbox commit `46c888e`.

## Porting notes

- **GCC 2.9 vs. Build.** The SDK's compiler overflowed its own stack on Build's inlined multiply chains, so those go through small non-inlined helpers. The `mulscale` family is `smull`/`smlal` assembly.
- **A register clash.** An unused output of the multiply assembly was given the register that held a pointer, and the game crashed dropping down the first level's shaft. The crash stack, read against the link map, found it.
- **Sound.** Instead of porting the DOS sound library, `fx_epoc.c` is a new mixer: 22050 Hz stereo, 16 voices, with the original pan, pitch and voice-stealing rules. The audio thread never calls the game.
- **Music.** `midi_epoc.c` plays the GRP's MIDI songs on its own 2-operator FM synth with the game's AdLib instruments, so there are no MP3s to fit on the card. It isn't chip-exact.
- **Keys** follow Doom9500: Ctrl fires, Space opens, Shift runs, Alt strafes, and the rocker's middle fires.

`readme.txt` has the details, the keys and the build steps.

## Install

1. Install `Duke9500.sis` from the [releases](../../releases).
2. Copy the game's data, which is not included: `duke3d.grp` to `D:\Duke3D\` (D: is the 9500's memory card) or `C:\Duke3D\`. Keep just one of these folders.
3. Start Duke9500 from the Desk.

It was tested on a Nokia 9500 with the Plutonium 1.4 GRP.

## Build

With the Series 80 v2.0 SDK, with the project at `\Duke9500` on the SDK drive:

- **The game:** in `Duke9500/epoc/`, run `bldmake bldfiles`, `abld build armi urel duke9500`, `o2`, then `abld build armi urel duke9500` again.
- **The launcher:** in `Launcher/`, run `bldmake bldfiles` and `abld build armi urel`.
- **The SIS:** in `Duke9500/epoc/`, run `makesis Duke9500.pkg`.

## Licence

The game code is GPL v2; see `COPYING`. The Build engine is under Ken Silverman's own licence; see `BUILDLIC.TXT`:

```
// "Build Engine & Tools" Copyright (c) 1993-1997 Ken Silverman
// Ken Silverman's official web site: "http://www.advsys.net/ken"
// See the included license file "BUILDLIC.TXT" for license info.
```

Under that licence, Duke9500 may be passed on only over the internet and completely free of charge, with both licence files. The game's data is 3D Realms' and is not covered by either licence; the Desk icon is made from its art.

Thanks to Ken Silverman, 3D Realms, James R. Dose, Fabien Sanglard (Chocolate Duke3D) and the Rockbox project.

Written by Sami Vuori together with Claude (Anthropic).
