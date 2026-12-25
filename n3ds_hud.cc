/*
 *  n3ds_hud.cc - Party, status and shortcut panel for the Nintendo 3DS.
 *
 *  Copyright (C) 2026  The Exult Team
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */

#ifdef HAVE_CONFIG_H
#	include <config.h>
#endif

#ifdef __3DS__

#	include "n3ds_hud.h"

#	include "Gump.h"
#	include "Gump_manager.h"
#	include "ItemMenu_gump.h"
#	include "Newfile_gump.h"
#	include "Notebook_gump.h"
#	include "Text_gump.h"
#	include "actors.h"
#	include "conversation.h"
#	include "exult_constants.h"
#	include "fnames.h"
#	include "font.h"
#	include "game.h"
#	include "gameclk.h"
#	include "gamewin.h"
#	include "ibuf8.h"
#	include "palette.h"
#	include "party.h"
#	include "shapeid.h"
#	include "miscinf.h"
#	include "mouse.h"
#	include "n3ds_kbd.h"
#	include "ucmachine.h"

#	include <algorithm>
#	include <array>
#	include <cstdio>
#	include <cstring>
#	include <memory>
#	include <string>
#	include <vector>

extern bool g_waiting_for_click;    // exult.cc: the game asks to click on something.

namespace {
	constexpr int strip_h   = 18;    // Day, gold and load.
	constexpr int party_h   = 74;
	constexpr int button_w  = 64;
	constexpr int button_h  = 74;
	constexpr int n_buttons = 10;
	constexpr int per_row   = 5;
	constexpr int buttons_y = strip_h + party_h;

	constexpr int first_member = 100;    // Item numbers: buttons, party, strip...
	constexpr int strip_item   = 200;
	constexpr int back_item    = 300;
	constexpr int talk_item    = 301;
	constexpr int first_answer = 400;

	constexpr int bar_h  = 28;    // Above the windows: party and way back.
	constexpr int tab_w  = 28;
	constexpr int back_x = 244;

	enum class Mode {
		panel,      // Party, status and shortcuts.
		windows,    // Open windows take the place of the shortcuts.
		talk,       // Someone is talking, or there is something to read.
		pick,       // Something has to be chosen with the pointer.
		modal,      // A menu or a question.
		answers     // The Avatar can answer.
	};

	struct Color {
		Uint8 r, g, b;
	};

	constexpr Color back{43, 28, 16};
	constexpr Color strip{74, 47, 23};
	constexpr Color cell{58, 38, 20};
	constexpr Color face{107, 69, 34};
	constexpr Color face_down{150, 100, 50};
	constexpr Color face_fight{140, 36, 28};
	constexpr Color edge{168, 122, 63};
	constexpr Color empty{20, 12, 6};
	constexpr Color ink{246, 226, 184};
	constexpr Color ink_off{120, 98, 70};
	constexpr Color health_bar{200, 48, 44};
	constexpr Color health_low{232, 176, 32};
	constexpr Color poison_bar{60, 170, 60};
	constexpr Color mana_bar{59, 111, 216};

	struct Button {
		SDL_Keycode key;
		int         shape;    // Icon, from shapes.vga.
		const char* en;
		const char* pt;
	};

	const Button buttons[n_buttons] = {
			{SDLK_I,      801, "Bag",    "Mochila"},
			{SDLK_B,      761, "Spells", "Magias" },
			{SDLK_M,      178, "Map",    "Mapa"   },
			{SDLK_N,      797, "Notes",  "Notas"  },
			{SDLK_K,      641, "Keys",   "Chaves" },
			{SDLK_F,      377, "Eat",    "Comer"  },
			{SDLK_C,      602, "Combat", "Combate"},
			{SDLK_T,      722, "Target", "Alvo"   },
			{SDLK_Z,      -1,  "Stats",  "Status" },
			{SDLK_ESCAPE, -1,  "Menu",   "Menu"   },
	};

	struct Member {
		int  npc, health, max_health, mana, max_mana;
		bool poisoned, asleep;

		bool operator==(const Member& o) const {
			return npc == o.npc && health == o.health && max_health == o.max_health && mana == o.mana && max_mana == o.max_mana
				   && poisoned == o.poisoned && asleep == o.asleep;
		}
	};

	struct State {
		std::vector<Member> party;
		int                 day = 0, minutes = 0, gold = -1, load = 0, max_load = 0;
		bool                usable = false, combat = false, portuguese = false;
		Mode                mode = Mode::panel;

		std::vector<std::string> answers;

		bool operator==(const State& o) const {
			return mode == o.mode && answers == o.answers && party == o.party && day == o.day && minutes == o.minutes && gold == o.gold && load == o.load
				   && max_load == o.max_load && usable == o.usable && combat == o.combat && portuguese == o.portuguese;
		}
	};

	bool                 playing = false;
	int                  pressed = -1;
	bool                 redraw  = true;
	State                shown;
	std::array<Color, 256> colors;    // Daylight palette: the panel stays readable at night.
	bool                 have_colors = false;

	Actor* member(int i) {
		Game_window* gwin = Game_window::get_instance();
		return i == 0 ? gwin->get_main_actor() : gwin->get_npc(gwin->get_party_man()->get_member(i - 1));
	}

	Mode current_mode(const std::vector<std::string>*& answers) {
		answers = nullptr;
		if (!n3ds_desk_active()) {
			return Mode::panel;
		}
		Game_window* gwin = Game_window::get_instance();
		const bool picking = g_waiting_for_click && Mouse::mouse()->get_shape() != Mouse::hand;
		if (const Conversation* conv = gwin->get_usecode()->get_conversation()) {
			answers = conv->get_choices();
			if (answers != nullptr) {
				return Mode::answers;
			}
			if (conv->get_num_faces_on_screen() > 0 && !picking) {
				return Mode::talk;
			}
		}
		if (g_waiting_for_click && !picking) {
			return Mode::talk;
		}
		bool modal = false;
		for (const Gump* gump : *gwin->get_gump_man()) {
			if (!gump->is_persistent() && n3ds_gump_below(gump)) {
				if (!gump->is_modal()) {
					return Mode::windows;
				}
				modal = true;
			}
		}
		if (modal) {
			return Mode::modal;
		}
		// Keep the desk as it is while a window is being moved.
		if (shown.mode == Mode::windows && gwin->get_dragging_gump() != nullptr) {
			return Mode::windows;
		}
		return picking ? Mode::pick : Mode::panel;
	}

	State current_state() {
		State        st;
		const std::vector<std::string>* answers;
		st.mode = current_mode(answers);
		if (answers != nullptr) {
			st.answers = *answers;
		}
		Game_window* gwin  = Game_window::get_instance();
		const int    count = std::min(gwin->get_party_man()->get_count() + 1, 8);
		int          gold  = 0;
		for (int i = 0; i < count; i++) {
			Actor* act = member(i);
			if (act == nullptr) {
				continue;
			}
			st.party.push_back(
					{act->get_npc_num(), act->get_effective_prop(Actor::health), act->get_effective_prop(Actor::strength),
					 act->get_effective_prop(Actor::mana), act->get_effective_prop(Actor::magic),
					 act->get_flag(Obj_flags::poisoned), act->get_flag(Obj_flags::asleep)});
			gold += act->count_objects(644);
		}
		if (Game::get_game_type() == BLACK_GATE) {
			st.gold = gold;    // Serpent Isle has three currencies.
		}
		Game_clock* clock = gwin->get_clock();
		st.day            = clock->get_day();
		st.minutes        = clock->get_hour() * 60 + clock->get_minute();
		st.load           = gwin->get_main_actor()->get_weight() / 10;
		st.max_load       = gwin->get_main_actor()->get_max_weight();
		st.combat         = gwin->in_combat();
		st.usable = !g_waiting_for_click && !gwin->get_gump_man()->modal_gump_mode() && !gwin->get_usecode()->in_usecode();
		st.portuguese     = Game::get_game_message_language() == Game_Language::PORTUGUESE;
		return st;
	}

	void load_colors() {
		if (have_colors) {
			return;
		}
		Palette pal;
		pal.load(PALETTES_FLX, PATCH_PALETTES, 0);
		for (int i = 0; i < 256; i++) {
			colors[i] = {
					static_cast<Uint8>(pal.get_red(i) * 255 / 63), static_cast<Uint8>(pal.get_green(i) * 255 / 63),
					static_cast<Uint8>(pal.get_blue(i) * 255 / 63)};
		}
		have_colors = true;
	}

	void fill(SDL_Surface* s, int x, int y, int w, int h, Color c) {
		const SDL_Rect r = {x, y, w, h};
		SDL_FillSurfaceRect(s, &r, SDL_MapSurfaceRGB(s, c.r, c.g, c.b));
	}

	// Copy an 8-bit picture (255 = see through), enlarged 'scale' times.
	void copy(SDL_Surface* s, Image_buffer8& from, int w, int h, int x, int y, int scale, const Color* one_color) {
		const int bytes = SDL_BYTESPERPIXEL(s->format);
		for (int py = std::max(0, -y); py < h * scale && y + py < s->h; py++) {
			for (int px = std::max(0, -x); px < w * scale && x + px < s->w; px++) {
				const unsigned char pix = from.get_pixel8(px / scale, py / scale);
				if (pix != 255) {
					const Color  c     = one_color ? *one_color : colors[pix];
					const Uint32 value = SDL_MapSurfaceRGB(s, c.r, c.g, c.b);
					std::memcpy(static_cast<Uint8*>(s->pixels) + (y + py) * s->pitch + (x + px) * bytes, &value, bytes);
				}
			}
		}
	}

	// Centre a shape in a box; what does not fit is cut off all around.
	void draw_shape(SDL_Surface* s, Shape_frame* f, int x, int y, int w, int h, bool enlarge) {
		if (f == nullptr) {
			return;
		}
		const int     fw    = f->get_width();
		const int     fh    = f->get_height();
		const int     scale = enlarge && fw * 2 <= w && fh * 2 <= h ? 2 : 1;
		const int     cw    = std::min(fw, w);
		const int     ch    = std::min(fh, h);
		Image_buffer8 buf(cw, ch);
		buf.fill8(255);
		f->paint(&buf, f->get_xleft() - (fw - cw) / 2, f->get_yabove() - (fh - ch) / 2);
		copy(s, buf, cw, ch, x + (w - cw * scale) / 2, y + (h - ch * scale) / 2, scale, nullptr);
	}

	// align: -1 = left, 0 = centre, 1 = right of x.
	void draw_text(SDL_Surface* s, const char* text, int x, int y, int align, Color c, int scale = 1) {
		const std::shared_ptr<Font> font = fontManager.get_font("SMALL_BLACK_FONT");
		if (!font || *text == 0) {
			return;
		}
		const int     w = font->get_text_width(text);
		const int     h = font->get_text_height() + 2;
		Image_buffer8 buf(w + 2, h);
		buf.fill8(255);
		// Fonts always draw to the current render target.
		Image_buffer8* const before = Game_window::get_instance()->get_win()->get_ib8();
		Shape_frame::set_to_render(&buf);
		font->paint_text(&buf, text, 0, 0);
		Shape_frame::set_to_render(before);
		copy(s, buf, w + 2, h, align < 0 ? x : (align == 0 ? x - w * scale / 2 : x - w * scale), y, scale, &c);
	}

	void draw_bar(SDL_Surface* s, int x, int y, int w, int val, int max, Color c) {
		fill(s, x, y, w, 5, empty);
		if (val > 0 && max > 0) {
			fill(s, x, y, std::max(1, std::min(w, val * w / max)), 5, c);
		}
	}

	Shape_frame* portrait(Actor* act) {
		int shape = Shapeinfo_lookup::GetFaceReplacement(act->get_face_shapenum());
		int frame = 0;
		if (shape == 0) {
			const bool si   = Shape_manager::get_instance()->have_si_shapes();
			Skin_data* skin = Shapeinfo_lookup::GetSkinInfoSafe(act->get_skin_color(), act->get_type_flag(Actor::tf_sex), si);
			if (skin != nullptr) {
				const bool tattoo = act->get_flag(Obj_flags::tattooed);
				shape             = tattoo ? skin->alter_face_shape : skin->face_shape;
				frame             = tattoo ? skin->alter_face_frame : skin->face_frame;
			}
		}
		return ShapeID(shape, frame, SF_FACES_VGA).get_shape();
	}

	void draw_member(SDL_Surface* s, const Member& m, Actor* act, int x, int y, int w, int h, bool details, bool down) {
		fill(s, x, y, w, h, down ? face_down : cell);
		const int text_h = details ? 24 : 0;
		draw_shape(s, portrait(act), x + 1, y + 1, w - 2, h - 15 - text_h, false);
		const int   by  = y + h - 13 - text_h;
		const Color hpc = m.poisoned ? poison_bar : (m.health * 3 < m.max_health ? health_low : health_bar);
		draw_bar(s, x + 3, by, w - 6, m.health, m.max_health, hpc);
		if (m.max_mana > 0) {
			draw_bar(s, x + 3, by + 6, w - 6, m.mana, m.max_mana, mana_bar);
		}
		if (details) {
			draw_text(s, act->get_npc_name().c_str(), x + w / 2, by + 13, 0, m.asleep ? ink_off : ink);
			char text[32];
			std::snprintf(text, sizeof(text), "%d/%d", std::max(0, m.health), m.max_health);
			draw_text(s, text, x + w / 2, by + 24, 0, m.asleep ? ink_off : ink);
		}
	}

	int columns() {
		return shown.party.size() <= 4 ? 4 : 8;
	}

	void draw_box(SDL_Surface* s, int x, int y, int w, int h, bool down) {
		fill(s, x, y, w, h, edge);
		fill(s, x + 1, y + 1, w - 2, h - 2, down ? face_down : face);
	}

	// Under the open windows: a tab for everyone in the party and the way back.
	void draw_windows(SDL_Surface* s) {
		fill(s, 0, 0, s->w, bar_h, strip);
		for (size_t i = 0; shown.mode == Mode::windows && i < shown.party.size(); i++) {
			if (Actor* act = member(static_cast<int>(i))) {
				const int x = static_cast<int>(i) * tab_w + 2;
				fill(s, x, 1, tab_w - 2, bar_h - 2, pressed == first_member + static_cast<int>(i) ? ink : edge);
				draw_shape(s, portrait(act), x + 1, 2, tab_w - 4, bar_h - 4, false);
			}
		}
		draw_box(s, back_x, 1, s->w - back_x - 2, bar_h - 2, pressed == back_item);
		draw_text(s, shown.portuguese ? "Voltar" : "Back", (s->w + back_x) / 2 - 1, 10, 0, ink);
	}

	struct Answer_grid {
		int cols, w, h;
	};

	Answer_grid answer_grid() {
		const int count = std::max<int>(1, static_cast<int>(shown.answers.size()));
		const int cols  = count <= 4 ? 1 : (count <= 14 ? 2 : 3);
		const int rows  = (count + cols - 1) / cols;
		return {cols, n3ds_desk_w / cols, std::min(48, n3ds_desk_h / rows)};
	}

	void draw_answers(SDL_Surface* s) {
		const Answer_grid           grid = answer_grid();
		const std::shared_ptr<Font> font = fontManager.get_font("SMALL_BLACK_FONT");
		int                         scale = 2;
		for (const auto& text : shown.answers) {
			if (font && font->get_text_width(text.c_str()) * 2 > grid.w - 12) {
				scale = 1;
			}
		}
		for (size_t i = 0; i < shown.answers.size(); i++) {
			const int n = static_cast<int>(i);
			const int x = n % grid.cols * grid.w + 2;
			const int y = n / grid.cols * grid.h + 2;
			draw_box(s, x, y, grid.w - 4, grid.h - 4, pressed == first_answer + n);
			draw_text(s, shown.answers[i].c_str(), x + grid.w / 2 - 2, y + (grid.h - 4) / 2 - 5 * scale + 1, 0, ink, scale);
		}
	}
}    // namespace

void n3ds_hud_set_playing(bool on) {
	playing     = on;
	redraw      = true;
	have_colors = false;    // Another game may have other colours.
}

bool n3ds_hud_playing() {
	return playing;
}

bool n3ds_hud_changed() {
	static Uint64 last_check = 0;
	const Uint64  now        = SDL_GetTicks();
	if (!playing) {
		return redraw;
	}
	const std::vector<std::string>* answers;
	const Mode                      mode = current_mode(answers);
	if (now - last_check >= 200 || mode != shown.mode || (answers != nullptr && *answers != shown.answers)) {
		last_check     = now;
		const State st = current_state();
		if (!(st == shown)) {
			shown  = st;
			redraw = true;
		}
	}
	return redraw;
}

void n3ds_hud_draw(SDL_Surface* s, bool with_buttons) {
	redraw = false;
	fill(s, 0, 0, s->w, s->h, back);
	if (!playing || Game_window::get_instance()->get_main_actor() == nullptr) {
		return;
	}
	load_colors();
	if (shown.party.empty()) {
		shown = current_state();
	}
	const bool pt = shown.portuguese;
	char       text[48];

	if (with_buttons && shown.mode != Mode::panel) {
		if (shown.mode == Mode::windows || shown.mode == Mode::modal) {
			draw_windows(s);
		} else if (shown.mode == Mode::pick) {
			draw_windows(s);
			draw_text(s, pt ? "Escolha o alvo" : "Choose a target", s->w / 2, s->h / 2 - 8, 0, ink, 2);
		} else if (shown.mode == Mode::answers) {
			draw_answers(s);
		} else {
			draw_text(s, pt ? "Toque para continuar" : "Touch to continue", s->w / 2, s->h / 2 - 8, 0, pressed == talk_item ? edge : ink, 2);
		}
		return;
	}

	fill(s, 0, 0, s->w, strip_h, strip);
	std::snprintf(text, sizeof(text), "%s %d, %d:%02d", pt ? "Dia" : "Day", shown.day + 1, shown.minutes / 60, shown.minutes % 60);
	draw_text(s, text, 8, 5, -1, ink);
	if (shown.gold >= 0) {
		std::snprintf(text, sizeof(text), "%s %d", pt ? "Ouro" : "Gold", shown.gold);
		draw_text(s, text, s->w / 2, 5, 0, ink);
	}
	std::snprintf(text, sizeof(text), "%s %d/%d", pt ? "Carga" : "Load", shown.load, shown.max_load);
	draw_text(s, text, s->w - 8, 5, 1, shown.load > shown.max_load ? health_low : ink);

	const int count = static_cast<int>(shown.party.size());
	const int cols  = with_buttons ? columns() : 4;
	const int cw    = s->w / cols;
	const int ch    = with_buttons ? party_h : (s->h - strip_h) / 2;
	for (int i = 0; i < count; i++) {
		if (Actor* act = member(i)) {
			draw_member(
					s, shown.party[i], act, (i % cols) * cw + 1, strip_h + (i / cols) * ch + 2, cw - 2, ch - 4, !with_buttons,
					pressed == first_member + i);
		}
	}
	if (!with_buttons) {
		return;
	}
	for (int i = 0; i < n_buttons; i++) {
		const Button& b      = buttons[i];
		const int     x      = (i % per_row) * button_w + 2;
		const int     y      = buttons_y + (i / per_row) * button_h + 1;
		const int     w      = button_w - 4;
		const int     h      = button_h - 4;
		const bool    active = shown.usable || b.key == SDLK_ESCAPE;
		fill(s, x, y, w, h, edge);
		fill(s, x + 1, y + 1, w - 2, h - 2,
			 pressed == i ? face_down : (b.key == SDLK_C && shown.combat ? face_fight : (active ? face : cell)));
		if (b.shape >= 0) {
			draw_shape(s, ShapeID(b.shape, 0, SF_SHAPES_VGA).get_shape(), x + 3, y + 3, w - 6, h - 20, true);
		} else if (b.key == SDLK_ESCAPE) {
			for (int k = 0; k < 3; k++) {
				fill(s, x + w / 2 - 12, y + 18 + k * 9, 24, 4, ink);
			}
		} else {    // Stats: three bars.
			fill(s, x + w / 2 - 12, y + 32, 6, 10, health_bar);
			fill(s, x + w / 2 - 3, y + 24, 6, 18, health_low);
			fill(s, x + w / 2 + 6, y + 16, 6, 26, mana_bar);
		}
		draw_text(s, pt ? b.pt : b.en, x + w / 2, y + h - 14, 0, active ? ink : ink_off);
	}
}

bool n3ds_hud_update(SDL_Surface* s, bool force, SDL_Rect& area) {
	static SDL_Surface* base = nullptr;    // The panel without anything on it.
	if (base == nullptr) {
		base = SDL_CreateSurface(n3ds_desk_w, n3ds_desk_h, s->format);
		if (base == nullptr) {
			return false;
		}
		force = true;
	}
	Image_window8* win  = Game_window::get_instance()->get_win();
	const bool     desk = n3ds_desk_active();
	area                = desk ? win->n3ds_changes_below(n3ds_desk_x, n3ds_desk_y, n3ds_desk_w, n3ds_desk_h) : SDL_Rect{0, 0, 0, 0};
	if (n3ds_hud_changed() || force) {
		n3ds_hud_draw(base, true);
		area = {0, 0, n3ds_desk_w, n3ds_desk_h};
	}
	if (area.w <= 0 || area.h <= 0) {
		return false;
	}
	SDL_Rect to = area;
	SDL_BlitSurface(base, &area, s, &to);
	if (desk) {
		load_colors();
		uint32 pixels[256];
		for (int i = 0; i < 256; i++) {
			pixels[i] = SDL_MapSurfaceRGB(s, colors[i].r, colors[i].g, colors[i].b);
		}
		win->n3ds_draw_below(s, area, pixels);
	}
	return true;
}

bool n3ds_desk_active() {
	return playing && !n3ds_game_on_bottom();
}

bool n3ds_gump_below(const Gump* gump) {
	if (!n3ds_desk_active()) {
		return false;
	}
	const TileRect r = gump->get_rect();
	return r.y + r.h / 2 >= n3ds_desk_y;
}

bool n3ds_desk_hit(int x, int y) {
	if (!n3ds_desk_active()) {
		return false;
	}
	Gump_manager* gumpman = Game_window::get_instance()->get_gump_man();
	for (const Gump* gump : *gumpman) {
		// A menu or a question gets everything but the way back.
		if (gump->is_modal() && n3ds_gump_below(gump)) {
			return y >= n3ds_desk_y + bar_h || gump->get_rect().has_point(x, y);
		}
	}
	return gumpman->find_gump(x, y, false) != nullptr;
}

void n3ds_place_gump(Gump* gump) {
	// Things to read stay on the top screen, and so does what needs the
	// keyboard, which takes up the touch screen.
	if (!n3ds_desk_active() || gump->is_persistent() || dynamic_cast<Text_gump*>(gump) != nullptr
		|| dynamic_cast<Notebook_gump*>(gump) != nullptr || dynamic_cast<Newfile_gump*>(gump) != nullptr) {
		return;
	}
	Game_window*   gwin  = Game_window::get_instance();
	const TileRect r     = gump->get_rect();
	const int      top   = n3ds_desk_y + (gump->is_modal() ? 0 : bar_h);
	const int      right = n3ds_desk_x + n3ds_desk_w - r.w;
	const int      low   = n3ds_desk_y + n3ds_desk_h - r.h;
	if (right < n3ds_desk_x || low < top) {
		return;    // Too big.
	}
	int x = (n3ds_desk_x + right) / 2;
	int y = (top + low) / 2;
	if (dynamic_cast<Itemmenu_gump*>(gump) != nullptr) {
		// Pops up next to the thing that was touched.
		const Mouse* mouse = Mouse::mouse();
		if (mouse->get_mousey() < n3ds_desk_y) {
			return;
		}
		x = std::clamp(mouse->get_mousex() - r.w / 2, n3ds_desk_x, right);
		y = std::clamp(mouse->get_mousey() - r.h / 2, top, low);
	} else if (!gump->is_modal()) {
		if (r.x >= n3ds_desk_x && r.x <= right && r.y >= top && r.y <= low) {
			return;    // Where it was the last time.
		}
		// Where it covers the least of the others.
		int best = -1;
		for (int ty = top; ty <= low; ty += 8) {
			for (int tx = n3ds_desk_x; tx <= right; tx += 8) {
				int covered = 0;
				for (const Gump* other : *gwin->get_gump_man()) {
					if (other != gump && !other->is_persistent()) {
						const TileRect both = other->get_rect().intersect(TileRect(tx, ty, r.w, r.h));
						covered += both.w > 0 && both.h > 0 ? both.w * both.h : 0;
					}
				}
				if (best < 0 || covered < best) {
					best = covered;
					x    = tx;
					y    = ty;
				}
			}
		}
	}
	gump->set_pos(gump->get_x() + x - r.x, gump->get_y() + y - r.y);
}

int n3ds_hud_item_at(int x, int y) {
	if (!playing || x < 0 || x >= per_row * button_w || y < 0 || y >= n3ds_desk_h) {
		return -1;
	}
	if (shown.mode == Mode::talk) {
		return talk_item;
	}
	if (shown.mode == Mode::answers) {
		const Answer_grid grid = answer_grid();
		const int         i    = y / grid.h * grid.cols + std::min(x / grid.w, grid.cols - 1);
		return i < static_cast<int>(shown.answers.size()) ? first_answer + i : -1;
	}
	if (shown.mode == Mode::windows || shown.mode == Mode::pick || shown.mode == Mode::modal) {
		if (y >= bar_h) {
			return -1;
		}
		if (x >= back_x) {
			return back_item;
		}
		return shown.usable && x / tab_w < static_cast<int>(shown.party.size()) ? first_member + x / tab_w : -1;
	}
	if (y < strip_h) {
		return strip_item;
	}
	if (y < buttons_y) {
		const int i = x / (320 / columns());
		return shown.usable && i < static_cast<int>(shown.party.size()) ? first_member + i : -1;
	}
	const int i = (y - buttons_y) / button_h * per_row + x / button_w;
	return i < n_buttons && (shown.usable || buttons[i].key == SDLK_ESCAPE) ? i : -1;
}

void n3ds_hud_set_pressed(int item) {
	pressed = item;
	redraw  = true;
}

SDL_Keycode n3ds_hud_item_key(int item) {
	if (item >= 0 && item < n_buttons) {
		return buttons[item].key;
	}
	if (item >= first_member && item < first_member + 8) {
		return SDLK_1 + (item - first_member);
	}
	if (item == back_item) {
		return SDLK_ESCAPE;
	}
	if (item == talk_item) {
		return SDLK_MOUSE_CLICK;
	}
	if (item >= first_answer) {    // The keys that get_user_choice_num() knows.
		const int i = item - first_answer;
		return i < 9 ? SDLK_1 + i : SDLK_A + (i - 9);
	}
	return SDLK_UNKNOWN;
}

#endif    // __3DS__
