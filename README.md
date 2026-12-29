# Exult for Nintendo 3DS

Play **Ultima VII: The Black Gate** and **Ultima VII Part Two: Serpent Isle** on the whole
Nintendo 3DS family, with one single `.cia`. *([Em português](LEIA-ME-3DS.txt))*

This is an unofficial port of [Exult](https://exult.info), the open source Ultima VII engine.
It has no game files: you need your own copy of the games.

![The two screens: exploring, inventory, conversation, stats and swapped screens](3ds/screenshots.png)

## Features

- One package for every model. The New ones use the faster processor, the larger memory,
  ZL / ZR and the C-stick
- Picture drawn by the graphics chip, in 24-bit color and at the original size of the pixels
- Second screen with the party, health, gold, load, shortcut buttons, bags and conversation
  answers, all by touch. The keyboard only shows up when there is something to type
- SELECT swaps the screens, to play straight on the game with the stylus
- Both games, their expansions, and Exult mods
- Speech, and music by the built-in AdLib synthesizer. With the optional Exult audio pack,
  also sound effects and music recorded from a Roland MT-32
- Savegames are the same as on a computer
- English, with the panel also in Portuguese

## Installing

1. Download `exult.cia` from the [releases page](../../releases) and install it with FBI.
   Your 3DS must run homebrew (Luma3DS).
2. Copy the `STATIC` folder of your game to the SD card:
   - `/3ds/exult/blackgate/static/`
   - `/3ds/exult/serpentisle/static/`
3. Open Exult, pick the game with the D-pad and press A. The first time, choose
   "Start New Game" in the next menu.

The controls, the audio pack, the other files on the SD card and what to do when there is no sound are in
[README-3DS.txt](README-3DS.txt).

## What was tested

Played on a New 3DS, also with the processor and memory limited to those of the original
models. It was not tried yet on a real original 3DS or 2DS: reports are welcome in
[Issues](../../issues). Please do not send them to the Exult team.

## Building

See [BUILDING-3DS.md](BUILDING-3DS.md). What was changed is in [CHANGES-3DS.md](CHANGES-3DS.md).

## Credits

- [Exult](https://github.com/exult/exult): the Exult Team
- SDL 3, libctru, citro2d, citro3d and devkitARM: their authors

GNU General Public License, version 2 or later. See [COPYING](COPYING).
Ultima VII is a trademark of Electronic Arts, which has no part in this port.
