Exult for Nintendo 3DS 1.0.1
============================

Play Ultima VII: The Black Gate and Ultima VII Part Two: Serpent Isle on a
3DS, 3DS XL, 2DS, New 3DS, New 3DS XL or New 2DS XL. One package serves every
model; the New ones use their faster processor, larger memory, ZL / ZR and
the C-stick.

This is an unofficial port. It has no game files: you need your own copy of
the games (GOG sells them). Please do not send reports about this version to
the Exult team.

Installing
----------
You need a 3DS that runs homebrew (Luma3DS) and the FBI installer.

  1. Copy exult.cia to the SD card and install it with FBI.
  2. Copy the STATIC folder of your game to the SD card:

       /3ds/exult/blackgate/static/     The Black Gate (with or without
                                        Forge of Virtue)
       /3ds/exult/serpentisle/static/   Serpent Isle (with or without
                                        Silver Seed)

     One game is enough. Only the STATIC folder is needed.
  3. Open Exult, pick the game with the D-pad and press A. The first time,
     choose "Start New Game" in the next menu. SELECT brings these menus
     down, so that you can touch them.

With the expansions, as sold by GOG, the games are listed as "The Forge of
Virtue" and "The Silver Seed": they include the main games.

You do not have to take the SD card out: the ftpd homebrew sends files over
Wi-Fi.

No sound at all? Homebrew needs the sound firmware of your own console, in
/3ds/dspfirm.cdc. Open the Luma3DS menu (L + Down + SELECT) and choose
"Miscellaneous options", "Dump DSP firmware". Then open Exult again.

Other files Exult keeps on the SD card
--------------------------------------
  /3ds/exult/exult.cfg             settings
  /3ds/exult/exult_log.txt         logs: send both when you report a problem
  /3ds/exult/exult_err.txt
  /3ds/exult/args.txt              optional; start options, for example
                                   "--bg" to open The Black Gate directly
  /3ds/exult/<game>/mods/          mods, the same as on a computer. "Show
                                   mods" under the name of the game lists them

Sound effects and digital music (optional, recommended)
-------------------------------------------------------
Speech and the synthesizer music work without anything else, but the sound
effects need the Exult audio pack: exult_audio.zip, at https://exult.info.
Extract all of it into /3ds/exult/data/, so that you have:

  /3ds/exult/data/sqsfxbg.flx      sound effects of The Black Gate
  /3ds/exult/data/sqsfxsi.flx      sound effects of Serpent Isle
  /3ds/exult/data/music/*.ogg      music recorded from a Roland MT-32

The effects are found by themselves. For the recorded music, choose Start ->
Audio Options and turn on "digital music".

Saves
-----
Saves are written next to the game (or inside the mod), and are the same as
on a computer: copy the .sav files to carry on there.

Saving: Start -> Save Game. "Quick Save" keeps only the current state
(that is what Journey Onward loads); use a numbered slot for a real save.
The game being played is kept in one file, gamedat/all.dat; the savegames
(.sav) are the same as on a computer.

Screens
-------
  Normal:   game on the TOP screen, a panel on the BOTTOM screen: day, gold,
            load, the party (tap a portrait for the inventory) and shortcut
            buttons. The panel becomes a touch keyboard while there is
            something to type (names, notes, cheats). Tap the top strip of
            the panel to open the keyboard at any time, BACK to close it.
            Bags, inventories and menus open on the bottom screen: use the
            stylus on them as if it were the hand (drag to move things,
            double-tap = use). In a conversation the answers are buttons
            there. The pointer goes down to that screen and back: hold L on
            something in a bag and move up to drop it in the world.
  Swapped:  press SELECT — the game moves to the bottom screen so you can
            tap and drag on it directly with the stylus (tap = click,
            double-tap = use, hold = walk / drag). The top screen shows
            the party and its status while you do this. Press SELECT again
            to move the game back up.

Starting a new game: type the name on the touch keyboard (Shift = ^ for
capitals), then press A (or tap ENTER) three times: name, sex, Journey Onward.

Controls
--------
  D-pad          walk (always runs, except in combat or near enemies)
  Circle pad     move the mouse pointer, on both screens
  C-stick        the same (New models only)
  L              left mouse button: tap = look at what is under the pointer,
                 hold + move = pick up / drag
  R              right mouse button: tap = one step toward the pointer,
                 hold = keep walking (farther from you = faster),
                 tap twice = walk to that spot
  A              "do it": use / open / talk to the thing under the pointer,
                 press a button, pick a conversation answer, cast a spell;
                 in the menus, open the highlighted item
  B              back (close what is open); else combat on/off
  X              inventory
  Y              stats
  ZL             eat (New models only; also on the panel)
  ZR             use keys (New models only; also on the panel)
  Start          Esc: close the top window, or open the game menu
  Select         swap the game between the two screens
  Touch keyboard F1-F12, letters, numbers, Esc, Shift (^), Space,
                 Backspace (<), Enter. Shift applies to the next key only.
  Home           quit

Touch (when the game is on the bottom screen): tap an object for a small
menu (Use / Look / Get), double-tap = use, press and hold = walk, drag to
move items. Buttons and conversation answers are single taps.

Same idea as the original game's mouse: L is the hand (look, pick up,
use), R is the feet (walk). When the pointer turns into crosshairs
(using one thing on another), press L on the target.

Credits
-------
  Exult: the Exult Team, https://exult.info
  SDL 3, libctru, citro2d and citro3d: their authors.

Exult is free software under the GNU General Public License, version 2 or
later (see COPYING). The source code of this version comes with the release.
Ultima VII is a trademark of Electronic Arts, which has no part in this port.
