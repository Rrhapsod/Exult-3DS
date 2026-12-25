/*
 *  n3ds_gpu.cc - Showing the game with the video chip of the Nintendo 3DS.
 *
 *  Copyright (C) 2026  The Exult Team
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */

#ifdef __3DS__

#	include "n3ds_gpu.h"

extern "C" {
#	include <3ds.h>
#	include <citro2d.h>
}

#	include <algorithm>
#	include <iostream>

/*
 *  Exult paints with 8 bits per pixel and a palette, which this chip does not
 *  know. So the processor turns the pixels that changed into colors, once,
 *  straight into the order the chip wants (tiles of 8 x 8), and the chip does
 *  the rest: the screens are mounted sideways, windows and pointer go on top
 *  of the game, and the new frame has to appear between two refreshes.
 */

struct N3ds_texture {
	C3D_Tex tex;
	int     w;
	int     h;
};

namespace {

	bool                       started = false;
	bool                       failed  = false;
	C3D_RenderTarget*          targets[2];
	std::vector<N3ds_texture*> unused;    // To free when the chip is done.
	u32                        last_refresh = 0;

	aptHookCookie              hook;
	bool                       lost_screen = false;

	constexpr u64 tenth_ms     = SYSCLOCK_ARM11 / 10000;
	unsigned      frames       = 0;
	unsigned      late[3]      = {0, 0, 0};    // More than 2, 3 and 6 refreshes after the last.
	u64           frame_start  = 0;
	u64           frame_end    = 0;
	u64           time_waited  = 0;
	u64           time_spent   = 0;
	u64           time_longest = 0;

	void apt_event(APT_HookType type, void*) {
		if (type == APTHOOK_ONRESTORE || type == APTHOOK_ONWAKEUP) {
			lost_screen = true;
		}
	}

	int texture_side(int n) {
		int side = 8;
		while (side < n) {
			side *= 2;
		}
		return side;
	}

	// Position inside a tile of 8 x 8 of the pixel that is stored at 'i'.
	constexpr int tile_x(int i) {
		return (i & 1) | ((i >> 1) & 2) | ((i >> 2) & 4);
	}

	constexpr int tile_y(int i) {
		return ((i >> 1) & 1) | ((i >> 2) & 2) | ((i >> 3) & 4);
	}

	void convert(u32* to, int side, const uint8_t* pixels, int pitch, int w, int h, int first, int last, const u32* colors) {
		int offset[64];
		for (int i = 0; i < 64; i++) {
			offset[i] = tile_y(i) * pitch + tile_x(i);
		}
		for (int y = first & ~7; y < last; y += 8) {
			u32* out = to + y * side;
			for (int x = 0; x < w; x += 8) {
				const uint8_t* in = pixels + y * pitch + x;
				if (x + 8 <= w && y + 8 <= h) {
					for (int i = 0; i < 64; i += 4) {
						const u32 a = colors[in[offset[i]]];
						const u32 b = colors[in[offset[i + 1]]];
						const u32 c = colors[in[offset[i + 2]]];
						const u32 d = colors[in[offset[i + 3]]];
						out[0]        = a;
						out[1]        = b;
						out[2]        = c;
						out[3]        = d;
						out += 4;
					}
				} else {
					for (int i = 0; i < 64; i++) {
						*out++ = x + tile_x(i) < w && y + tile_y(i) < h ? colors[in[offset[i]]] : 0;
					}
				}
			}
		}
	}

}    // namespace

bool n3ds_gpu_start() {
	if (started || failed) {
		return started;
	}
	failed = true;
	if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) {
		return false;
	}
	if (!C2D_Init(256)) {
		C3D_Fini();
		return false;
	}
	C2D_Prepare();
	targets[0] = C3D_RenderTargetCreate(GSP_SCREEN_WIDTH, GSP_SCREEN_HEIGHT_TOP, GPU_RB_RGBA8, GPU_RB_DEPTH16);
	targets[1] = C3D_RenderTargetCreate(GSP_SCREEN_WIDTH, GSP_SCREEN_HEIGHT_BOTTOM, GPU_RB_RGBA8, GPU_RB_DEPTH16);
	if (targets[0] == nullptr || targets[1] == nullptr) {
		C2D_Fini();
		C3D_Fini();
		return false;
	}
	aptHook(&hook, apt_event, nullptr);
	started = true;
	std::cout << "3DS video: chip ready, " << (linearSpaceFree() >> 10) << " KB left for pictures" << std::endl;
	return true;
}

bool n3ds_gpu_lost_screen() {
	const bool lost = lost_screen;
	lost_screen     = false;
	return lost;
}

N3ds_texture* n3ds_texture_create(int w, int h) {
	if (!started || w <= 0 || h <= 0 || w > 1024 || h > 1024) {
		return nullptr;
	}
	auto* t = new N3ds_texture;
	t->w    = w;
	t->h    = h;
	if (!C3D_TexInit(&t->tex, texture_side(w), texture_side(h), GPU_RGBA8)) {
		std::cerr << "3DS video: no memory for a picture of " << w << " x " << h << std::endl;
		delete t;
		return nullptr;
	}
	return t;
}

void n3ds_texture_free(N3ds_texture* t) {
	if (t != nullptr) {
		unused.push_back(t);
	}
}

bool n3ds_frame_begin() {
	if (!started) {
		return false;
	}
	const u64 before = svcGetSystemTick();
	// One frame for each refresh of the screen, no more.
	if (C3D_FrameCounter(0) == last_refresh) {
		C3D_FrameSync();
	}
	if (!C3D_FrameBegin(0)) {
		return false;
	}
	frame_start = svcGetSystemTick();
	time_waited += frame_start - before;
	for (N3ds_texture* t : unused) {
		C3D_TexDelete(&t->tex);
		delete t;
	}
	unused.clear();
	return true;
}

void n3ds_texture_update(N3ds_texture* t, const uint8_t* pixels, int pitch, int y, int h, const uint32_t* argb) {
	u32 colors[256];
	for (int i = 0; i < 256; i++) {
		colors[i] = (argb[i] << 8) | (argb[i] >> 24);
	}
	convert(static_cast<u32*>(t->tex.data), t->tex.width, pixels, pitch, t->w, t->h, y, std::min(y + h, t->h), colors);
}

void n3ds_frame_show(const std::vector<N3ds_draw>& draws, bool on_bottom, bool mirror) {
	for (int screen = 0; screen < 2; screen++) {
		const bool bottom = screen == 1;
		if (bottom != on_bottom && !(mirror && !bottom)) {
			continue;
		}
		C3D_RenderTarget* target = targets[screen];
		const auto        output = bottom ? GFX_BOTTOM : GFX_TOP;
		C3D_RenderTargetSetOutput(
				target, output, GFX_LEFT,
				GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0)
						| GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(gfxGetScreenFormat(output))
						| GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO));
		C2D_TargetClear(target, C2D_Color32(0, 0, 0, 255));
		C2D_SceneBegin(target);
		const float left = bottom == on_bottom ? 0 : (GSP_SCREEN_HEIGHT_TOP - GSP_SCREEN_HEIGHT_BOTTOM) / 2;
		for (const N3ds_draw& d : draws) {
			if (d.texture == nullptr) {
				continue;
			}
			C3D_Tex*                  tex = &d.texture->tex;
			const Tex3DS_SubTexture   sub = {static_cast<u16>(d.w), static_cast<u16>(d.h), 0.f, 1.f,
											 static_cast<float>(d.w) / tex->width, 1.f - static_cast<float>(d.h) / tex->height};
			const GPU_TEXTURE_FILTER_PARAM filter = d.smooth ? GPU_LINEAR : GPU_NEAREST;
			C3D_TexSetFilter(tex, filter, filter);
			C2D_ImageTint tint;
			C2D_AlphaImageTint(&tint, d.alpha / 255.f);
			C2D_DrawImageAt({tex, &sub}, left + d.to.x, d.to.y, 0.f, d.alpha == 255 ? nullptr : &tint, d.to.w / d.w, d.to.h / d.h);
		}
	}
	C3D_FrameEnd(0);
	last_refresh           = C3D_FrameCounter(0);
	const u64 now          = svcGetSystemTick();
	const u64 spent        = now - frame_start;
	const u64 since        = now - frame_end;
	constexpr u64 refresh  = SYSCLOCK_ARM11 / 60;
	late[0] += since > refresh * 5 / 2;
	late[1] += since > refresh * 7 / 2;
	late[2] += since > refresh * 13 / 2;
	frame_end = now;
	time_spent += spent;
	time_longest = std::max(time_longest, spent);
	frames++;
}

void n3ds_gpu_exit() {
	if (started) {
		started = false;
		aptUnhook(&hook);
		C2D_Fini();
		C3D_Fini();
	}
}

static u64 work_time[n3ds_work_count];

void n3ds_spent(N3ds_work on) {
	static u64 last = 0;
	const u64  now  = svcGetSystemTick();
	work_time[on] += now - last;
	last = now;
}

void n3ds_gpu_report() {
	const unsigned n = std::max(frames, 1u);
	std::cout << "3DS video: " << frames << " frames, drawing " << time_spent / tenth_ms / n << ", longest " << time_longest / tenth_ms
			  << ", waiting " << time_waited / tenth_ms / n << " (0.1 ms), gaps " << late[0] << " " << late[1] << " " << late[2] << ", "
			  << (linearSpaceFree() >> 10) << " KB free" << std::endl;
	std::cout << "3DS time (0.1 ms a frame):";
	const char* const names[] = {"waiting", "events", "terrain", "flats", "objects", "painting", "showing"};
	for (int i = 0; i < n3ds_work_count; i++) {
		std::cout << ' ' << names[i] << ' ' << work_time[i] / tenth_ms / n;
		work_time[i] = 0;
	}
	std::cout << std::endl;
	frames       = 0;
	late[0] = late[1] = late[2] = 0;
	time_waited  = 0;
	time_spent   = 0;
	time_longest = 0;
}

#endif    // __3DS__
