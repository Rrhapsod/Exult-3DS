/*
 *  n3ds_hud.h - Party, status and shortcut panel for the Nintendo 3DS.
 *
 *  Copyright (C) 2026  The Exult Team
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */

#ifndef N3DS_HUD_H
#define N3DS_HUD_H

#ifdef __3DS__

#	include <SDL3/SDL.h>

// The panel only has something to show between these two calls.
void n3ds_hud_set_playing(bool on);
bool n3ds_hud_playing();

// True if what the panel shows changed since it was last drawn.
bool n3ds_hud_changed();

// Draw it: with buttons on the bottom screen, only the party and the status
// on the top one (which cannot be touched).
void n3ds_hud_draw(SDL_Surface* s, bool with_buttons);
// Draw the bottom screen with the open windows, a dragged item and the pointer
// on top of the panel. Returns false if nothing changed (and 'force' is off),
// else the part that did.
bool n3ds_hud_update(SDL_Surface* s, bool force, SDL_Rect& area);

// While the game is on the top screen, the touch screen is the 'desk' right
// below it, in the same coordinates: windows open there and the pointer and
// dragged things can go from one screen to the other.
constexpr int n3ds_desk_x = 40;
constexpr int n3ds_desk_y = 240;
constexpr int n3ds_desk_w = 320;
constexpr int n3ds_desk_h = 240;
class Gump;
bool n3ds_desk_active();
bool n3ds_gump_below(const Gump* gump);
// Give a window that was just opened a place on the desk, if it belongs there.
void n3ds_place_gump(Gump* gump);
// Is there a window at this point of the desk?
bool n3ds_desk_hit(int x, int y);

// What is at a point of the bottom screen: -1 = nothing.
int  n3ds_hud_item_at(int x, int y);
void n3ds_hud_set_pressed(int item);
// The key that does the job of an item; SDLK_UNKNOWN = open the keyboard,
// SDLK_MOUSE_CLICK = click on the game screen.
constexpr SDL_Keycode SDLK_MOUSE_CLICK = SDLK_SCANCODE_MASK | 0x3d5c;
SDL_Keycode           n3ds_hud_item_key(int item);

#endif    // __3DS__
#endif    // N3DS_HUD_H
