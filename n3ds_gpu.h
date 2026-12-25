/*
 *  n3ds_gpu.h - Showing the game with the video chip of the Nintendo 3DS.
 *
 *  Copyright (C) 2026  The Exult Team
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */

#ifndef N3DS_GPU_H
#define N3DS_GPU_H

#ifdef __3DS__

#	include <SDL3/SDL_rect.h>

#	include <cstdint>
#	include <vector>

struct N3ds_texture;

// One picture on the screen: the left upper 'w' x 'h' pixels of a texture.
struct N3ds_draw {
	N3ds_texture* texture;
	int           w;
	int           h;
	SDL_FRect     to;
	uint8_t       alpha;
	bool          smooth;

	bool operator==(const N3ds_draw& o) const {
		return texture == o.texture && w == o.w && h == o.h && to.x == o.to.x && to.y == o.to.y && to.w == o.to.w && to.h == o.to.h
			   && alpha == o.alpha && smooth == o.smooth;
	}
};

bool n3ds_gpu_start();
// True once after something else was on the screen, like the HOME menu.
bool n3ds_gpu_lost_screen();

// nullptr if there is no memory for it.
N3ds_texture* n3ds_texture_create(int w, int h);
void          n3ds_texture_free(N3ds_texture* t);

// Start a frame: waits until the last one is on the screen. Textures may only
// be changed between this and n3ds_frame_show().
bool n3ds_frame_begin();
// Copy lines of an 8-bit picture. 'argb' has the 256 colors.
void n3ds_texture_update(N3ds_texture* t, const uint8_t* pixels, int pitch, int y, int h, const uint32_t* argb);
// Draw it all, from the bottom up, on the screen that has the game, and in the
// middle of the top screen too if 'mirror'.
void n3ds_frame_show(const std::vector<N3ds_draw>& draws, bool on_bottom, bool mirror);

void n3ds_gpu_exit();

// For the log: the time since the last call was spent on this.
enum N3ds_work {
	n3ds_work_waiting,
	n3ds_work_events,
	n3ds_work_terrain,
	n3ds_work_flats,
	n3ds_work_objects,
	n3ds_work_painting,
	n3ds_work_showing,
	n3ds_work_count
};
void n3ds_spent(N3ds_work on);

// For the log: frames shown and the time they took, since the last call.
void n3ds_gpu_report();

#endif    // __3DS__
#endif    // N3DS_GPU_H
