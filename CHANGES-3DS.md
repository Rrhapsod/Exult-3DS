# Changes

This source is a modified version of Exult 1.13.1git (exult/exult, `8b6ab6b43`, September 15,
2026), changed to run on the Nintendo 3DS.

## 1.0.1 (December 2026)

- Menus: A opens the highlighted item, and the D-pad works in the four directions. Before, A only
  worked with the pointer over the item, and the pointer is hidden at the start
- The red X next to the games is gone. It meant that the audio pack was not installed, but looked
  as if the game had not been found
- A also confirms the name and the sex of a new character
- One press of A or B leaves the "You must start a new game first" and "no games found" screens

## 1.0 (December 2026)

- Runs on the whole 3DS family, as one `.cia` package
- The picture is drawn by the graphics chip, and only what changed is sent to it
- Second screen: a panel with the party, shortcuts, bags and conversation answers, and a touch
  keyboard when there is something to type. SELECT swaps the screens
- The circle pad moves the pointer on every model, and the C-stick too on the New ones. The D-pad
  walks, always running
- Files are kept in memory or read in blocks, and the game being played is one file, because
  opening files on the SD card is slow
- The game files, the settings and the audio pack are looked for in `/3ds/exult`
- Sound at 22050 Hz, mixed without resampling, and Ogg music decoded with integers only (Tremor)
- The program closes cleanly from the HOME menu
- Clear message when the game files are missing
- Fixes for the whole of Exult: the music setting was turned off at the first start if no music
  had played, and leaving a new game before the first save made that game fail to open again
