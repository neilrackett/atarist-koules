# Koules for Atari ST

<img src="./doc/atarist-koules.gif" alt="Push them out before they push you" width="640" height="400"/>

Ported to Atari ST by [Neil Rackett](https://neilrackett.com/atarist).

## Push them out before they push you

Koules is a fast, frictionless arcade game: you are a rocket in a box full of
red spheres, and everything bounces. Push the koules into the walls before
they push you, and try not to be shoved into a black hole while you do it.

Written by Jan Hubicka in 1995 for Linux and SVGAlib, it never appeared on the
Atari ST. This is a native port built on
[STDL](https://github.com/neilrackett/atarist-stdl), drawing in ST interleaved
planar with no chunky backbuffer and no c2p pass anywhere.

The game logic, level generator and physics model are upstream's. What the
port replaces is the arithmetic - the simulation was float, which on an FPU-less
68000 ran 18-45x over its frame budget, and is now 16.16 fixed point - along
with the palette (256 colours to 16 on an ST; a TT or a Falcon keeps all 256)
and the compositor (a full repaint every frame to dirty rectangles).

## Controls

| Key            | Joystick | Action                        |
| -------------- | -------- | ----------------------------- |
| ↑ ↓ ← →        | ↑ ↓ ← →  | Thrust (player 1)             |
| W A S D        |          | Thrust (player 2)             |
| I J K L        |          | Thrust (player 3)             |
| Keypad 8 4 5 6 |          | Thrust (player 4)             |
| Return         | Fire     | Select menu item              |
| Esc            |          | Back to menu / quit           |
| H              |          | Help                          |
| P              |          | Pause                         |
| F              |          | Toggle the frame-timing panel |

The joystick in port 1 drives player one and the menus. Keys are rebindable
from CONTROL on the main menu and are remembered between sessions. In a
network game Esc leaves the game, and P does nothing.

## System requirements

- Atari ST, STE, Mega STE, TT or Falcon, 512KB minimum, on a colour monitor
- TOS or EmuTOS
- One program for every machine: on a TT or a Falcon it shows upstream's own
  256 colours on the display's whole 240 lines, the arena taller to fill
  them, and on an ST, STE or Mega STE the port's sixteen on its 200
- 1MB gets pre-shifted sprites, which make unaligned blits free; on 512KB the
  game detects the shortfall and falls back to plain sprites automatically
- Sound effects play through the DMA sound of an STE, a Mega STE, a TT or a
  Falcon where there is the RAM to hold the samples, and on the YM2149
  everywhere else
- `KOULVGA.TOS` plays at Koules's own 640x480 in 16 colours on a TT or a
  Falcon with a colour monitor, and about 1MB of free ST RAM (below)

## Building

STDL is a submodule, so clone with it:

```
git clone --recurse-submodules https://github.com/neilrackett/atarist-koules.git
```

In a clone that already exists, `git submodule update --init` fetches it. Then
cross-compile with `m68k-atari-mint-gcc` via
[atarist-toolkit-docker](https://github.com/sidecartridge/atarist-toolkit-docker)

- the library is built from the submodule as part of it:

```
stcmd make
```

That produces `dist/KOULES.TOS` and the converted sound assets. The game links
[libcmini](https://github.com/freemint/libcmini), which the toolkit container
carries, rather than mintlib: it is about 100K smaller, which is what lets one
program carry a TT's and a Falcon's 256 colours and still leave a 512KB ST
room to play. `dist/` doubles as a Hatari GEMDOS drive:

```
hatari --machine st dist/KOULES.TOS
```

It also writes `dist/KOULES.ST`, a 720K floppy image of the same build with
the game in the `AUTO` folder, so it starts by itself on power-up — for
Hatari, for a Gotek, or for a real disk:

```
hatari --machine st --disk-a dist/KOULES.ST
```

`make help` lists the other targets. See
[src/stdl/README.md](src/stdl/README.md) for how the port works, and `README` for
upstream's original documentation.

### KOULVGA.TOS: 640x480 on a TT or a Falcon

`KOULVGA.TOS` is Koules at its own size: upstream's full-size mode, a
640x460 arena and a 20-row status bar, a logical pixel a pixel where the ST
draws every other one, in the port's sixteen colours. It runs on STDL's
640x480 screen (`STDL_RESPONSIVE_WIDE`): TT Medium on a TT, a Falcon's own
640x480 in 16 colours on VGA, and on an RGB monitor or a TV 640x400
interlaced opened to 480 lines. An ST, STE or Mega STE has no such screen,
and the program says so and stops.

- It draws into three pages, each restored from a background only where
  something moved, as `KOULES.TOS` does in two.
- It is compiled for the 68020 without FPU instructions and linked against
  the 68000 libraries, so it runs on a stock Falcon.
- It needs about 1MB of free ST RAM: three 153.6K pages, the background and
  the sprites.
- In Hatari, ten seconds of level 60 took 130-250ms of drawing a second on a
  TT, all 25 frames drawn, and 135-435ms on a Falcon on VGA, 22-25 frames
  drawn. A real TT takes 2.3-3 times as long as Hatari's, and no real
  machine has run it yet.

It also sits in the root of `dist/KOULES.ST`, beside `KOULSFP4.TOS`.

### KOULSFP4.TOS: the FPU build

The port's simulation is 16.16 fixed point because the 68000 has no FPU. But
some STs _do_ have one — a Mega STE with a 68881/2 fitted, or a Mega ST with
an SFP-004 card — reached through memory-mapped registers at `$FFFA40` rather
than coprocessor instructions. `stcmd make` also produces `dist/KOULSFP4.TOS`,
which puts upstream's original floating-point physics back and hands every
`sqrt()` in the simulation — one per `normalize()`, so several per object per
frame — to the coprocessor as a single FSQRT through
[atarist-sfp004](https://github.com/neilrackett/atarist-sfp004) (also a
submodule). Without the FPU it detects the absence via the `_FPU` cookie and
falls back to soft float, which is exactly the upstream physics the 16.16
conversion replaced — charming, and about as slow as the 68000 gets. Not
faster than the fixed-point build. Not the point.

It also sits in the root of `dist/KOULES.ST`, so on a machine with the
coprocessor it can be run from the desktop after quitting the `AUTO` folder
build.

## Network play

Up to five players on up to five machines, over
[STinG](https://github.com/th-otto/STinG): one machine hosts and plays, the
others join it. `KOULES.TOS` and `KOULVGA.TOS` both have it, under NETWORK
GAME on the main menu.

- Each machine needs STinG 1.20 or later, loaded and working - over an
  Ethernet cartridge such as MD/Net, a network card, or a serial line - and,
  with STinG resident, about 1MB of memory. Without STinG the menu says so.
- **Hosting**: HOST A GAME. The lobby shows this machine's address for the
  others to type, then every player: this machine's own (as many as PLAYERS
  on the main menu says, with their usual controls) and each joiner's, READY
  once they have set up. START GAME takes everyone into the first level;
  nobody can join after that. Game mode, difficulty and the starting level
  are the host's.
- **Joining**: select JOIN, type the host's address (digits and dots,
  Backspace to correct; it is remembered), and press Return; Esc gives up.
  This machine's players (PLAYERS on the main menu) get the rockets after the
  host's, and the first of them steers with this machine's player one keys
  and joystick. Set the controls up if need be, choose READY, and wait for
  the host.
- The host runs the game: every koule and every rocket moves there, and the
  others draw what it sends them, 25 times a second, so everyone plays at
  the host's speed. Hosting costs an 8MHz STE a few milliseconds of each
  40ms frame.
- Everyone plays the host's arena. An ST's is the smallest, so any machine
  can join an ST (a TT or a Falcon shows it in the top of its screen); a TT's
  or a Falcon's `KOULES.TOS` takes joiners on a TT or a Falcon, and
  `KOULVGA.TOS` only others running `KOULVGA.TOS`. A host too big for a
  joiner's screen says so when it tries.
- A joiner that leaves, or is silent for 30 seconds, drops out and its rocket
  drifts; the host leaving ends the game for everyone, who are told why.
- On one network there is nothing to set up. Through a router, the host's
  must pass UDP ports 12345 (joining) and 23000-23003 (one for each joiner)
  to it.
- The messages are upstream's own, so a Linux Koules may well join an Atari
  host or host an Atari; nobody has tried it.

It has been tested in Hatari, two and three machines at once with MD/Net's
emulated cartridge, STEs, a TT and `KOULVGA.TOS` among them
([tests/net/README.md](tests/net/README.md)); no real machines yet.

## To do

- Five players on one keyboard, which needs around 24 distinguishable hues

## Original Koules

Copyright (C) 1995-1998 Jan Hubicka and Kamil Toman, under the
[GNU General Public License version 2 or later](https://www.gnu.org/licenses/old-licenses/gpl-2.0.html);
see `COPYING`. The Atari ST changes are under the same terms.

This port is (C) 2026 Neil Rackett, based on [lkundrak/koules](https://github.com/lkundrak/koules),
whose `lr-sdl` branch carries the pristine tree and the X11, SVGAlib, SDL,
HP-UX and OS/2 backends that are not built here.
