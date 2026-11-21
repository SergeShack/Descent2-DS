/*
 * Descent2-DS second screen: what the engine draws on the bottom screen.
 *
 * In a level: the live automap (stage 3), drawn by the automap's own code
 * (draw_automap_core, patch 0011) with its own camera: above and behind the
 * player, turning with the ship. Touch: one-finger drag rotates the camera
 * around the ship, pinch zooms, two-finger drag pans, double tap resets.
 * Outside a level: the stage 2 test screen.
 *
 * Called from ogl_swap_buffers_internal() right after the top screen's swap
 * (patch 0010), on the SDL thread, in SDL's GL context, at most 30 times a
 * second. Uses a 1280x960 grs_canvas of its own; DXX's 2D code maps canvas
 * coordinates through last_width/last_height, so those and the viewport are
 * switched to the bottom size for the duration and restored afterwards.
 */
#include "dxxsconf.h"
#include "second_screen_bridge.h"

#include <SDL.h>
#include <android/log.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>

#define LOG_BUTTON(L) __android_log_print(ANDROID_LOG_ERROR, "D2DS", "button %s", (L))

#include "gr.h"
#include "gamefont.h"
#include "game.h"
#include "gameseq.h"
#include "object.h"
#include "player.h"
#include "d_levelstate.h"
#include "window.h"
#include "vecmat.h"
#include "ogl_init.h"
#include "inferno.h"
#include "screens.h"
#include "playsave.h"
#include "config.h"
#include "vclip.h"
#include "powerup.h"
#include "robot.h"
#include "polyobj.h"
#include "3d.h"
#include "texmap.h"
#include "weapon.h"
#include "piggy.h"

namespace dcx {
extern unsigned last_width, last_height;
}

namespace dsx {
/* automap.cpp, patch 0011 */
void d2ds_live_automap_draw(grs_canvas &canvas, const vms_angvec &angles, fix view_dist, const vms_vector &pan);
void d2ds_live_automap_view_axes(vms_vector &right, vms_vector &up);
/* gamerend.cpp, patch 0014 */
void d2ds_draw_status_bar(grs_canvas &canvas);
}

/* gyro.cpp: d2ds.cfg ShowFPS */
bool d2ds_cfg_show_fps();
/* gyro.cpp: d2ds.cfg ScreenLayout: 0 = full view on top, status bar below; 1 = cockpit on top */
int d2ds_layout();

namespace {

constexpr int frame_ms = 33;	/* 30 Hz; lower it (50 = 20 Hz, 66 = 15 Hz) if the top ever drops below 60 */

uint32_t g_next_ms, g_fps_t0, g_bfps_t0;
unsigned g_top_frames, g_bottom_frames;
float g_top_fps, g_bottom_fps;
dcx::grs_main_canvas g_canvas;	/* like grd_curscreen->sc_canvas: bm_mode::ogl, no pixel buffer */
int g_canvas_w, g_canvas_h;
dcx::grs_subcanvas_ptr g_map_canvas;	/* the live map, above the status bar */
int g_map_canvas_w, g_map_canvas_h;
uint32_t g_last_level_frame_ms;	/* last bottom frame drawn in a level */

/* ---- live automap camera, driven by touch ---- */
constexpr fix default_dist = i2f(20 * 10);	/* automap ZOOM_DEFAULT */
constexpr fixang default_pitch = 9000;		/* automap PITCH_DEFAULT: looking down at the ship from behind */

struct map_camera
{
	fixang heading = 0, pitch = default_pitch;
	fix dist = default_dist;
	dcx::vms_vector pan{};
	void reset() { *this = map_camera{}; }
} g_cam;

struct gesture_state
{
	int pointers = 0;
	float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
	uint32_t last_down_ms = 0;
	float last_down_x = -1, last_down_y = -1;
} g_gesture;

float span(const d2ds_touch_event &e) { return std::hypot(e.x1 - e.x0, e.y1 - e.y0); }

/* ---- stage 5: touch buttons, as key presses of the default D2 keyboard bindings ---- */
enum class icon_kind : uint8_t
{
	none,
	powerup,	/* the powerup's own sprite (animated), as it floats in the mine */
	weapon,		/* the weapon's sprite in flight */
	companion,	/* the Guide-Bot's 3D model, turning */
};

struct touch_button
{
	const char *label;
	SDL_Keycode key;
	SDL_Keycode modifier;	/* held around the key (Guide-Bot: Shift+F4), or SDLK_UNKNOWN */
	bool hold;				/* key held while the finger is down (energy converter) */
	int x0, y0, x1, y1;		/* bottom-screen pixels (1280x960); rows set by layout_buttons() */
	icon_kind icon;
	int icon_id;			/* powerup_type_t / weapon_id_type */
};

/* A panel of its own right of the map (the map is narrowed to panel_x0). It
 * ends 9 px above the status bar's bitmap, whose top edge is at y 705 (not the
 * nominal 738) on the Duo's screenshots; with the cockpit on top there is no
 * status bar below and the panel takes the full height. Map and menu are not
 * here: Select and Start do those. */
constexpr int panel_x0 = 1080, panel_y1_status_bar = 696;
constexpr int btn_margin = 12, btn_count = 5;
constexpr int map_frame = 16;	/* metal around the map window */
inline int map_x1() { return panel_x0 - 4; }	/* the map window: x map_frame..map_x1, y map_frame..g_panel_y1 - map_frame */
constexpr int btn_x0 = panel_x0 + btn_margin, btn_x1 = 1280 - btn_margin;
int g_panel_y1 = panel_y1_status_bar;
touch_button g_buttons[] = {
	{"BOMB", SDLK_b, SDLK_UNKNOWN, false, btn_x0, 0, btn_x1, 0, icon_kind::powerup, int(powerup_type_t::POW_PROXIMITY_WEAPON)},
	{"FLARE", SDLK_f, SDLK_UNKNOWN, false, btn_x0, 0, btn_x1, 0, icon_kind::weapon, int(dsx::weapon_id_type::FLARE_ID)},
	{"LIGHT", SDLK_h, SDLK_UNKNOWN, false, btn_x0, 0, btn_x1, 0, icon_kind::powerup, int(powerup_type_t::POW_HEADLIGHT)},
	{"CONV", SDLK_t, SDLK_UNKNOWN, true, btn_x0, 0, btn_x1, 0, icon_kind::powerup, int(powerup_type_t::POW_CONVERTER)},
	{"GUIDE", SDLK_F4, SDLK_LSHIFT, false, btn_x0, 0, btn_x1, 0, icon_kind::companion, 0},
};
static_assert(std::size(g_buttons) == btn_count);

void layout_buttons(const int panel_y1)
{
	g_panel_y1 = panel_y1;
	const int h = (panel_y1 - btn_margin * (btn_count + 1)) / btn_count;
	for (int i = 0; i < btn_count; i++) {
		g_buttons[i].y0 = btn_margin + i * (h + btn_margin);
		g_buttons[i].y1 = g_buttons[i].y0 + h - 1;
	}
}

/* the weapon windows of the status bar: a tap cycles that weapon group */
const touch_button g_weapon_areas[] = {
	{"PRIMARY", SDLK_COMMA, SDLK_UNKNOWN, false, 128, 738, 364, 958, icon_kind::none, 0},
	{"SECONDARY", SDLK_PERIOD, SDLK_UNKNOWN, false, 668, 738, 908, 958, icon_kind::none, 0},
};

const touch_button *g_held;		/* hold button being pressed */
uint32_t g_flash_ms[std::size(g_buttons)];	/* last press, for the highlight */
bool g_seq_on_ui;				/* the current touch sequence began on a button / the status bar */

void send_key(const SDL_Keycode sym, const bool down)
{
	SDL_Event ev{};
	ev.type = down ? SDL_KEYDOWN : SDL_KEYUP;
	ev.key.state = down ? SDL_PRESSED : SDL_RELEASED;
	ev.key.keysym.sym = sym;
	ev.key.keysym.scancode = SDL_GetScancodeFromKey(sym);
	if (SDL_Window *const win = SDL_GL_GetCurrentWindow())
		ev.key.windowID = SDL_GetWindowID(win);
	SDL_PushEvent(&ev);
}

void press(const touch_button &b)
{
	if (b.modifier != SDLK_UNKNOWN)
		send_key(b.modifier, true);
	send_key(b.key, true);
	if (!b.hold) {
		send_key(b.key, false);
		if (b.modifier != SDLK_UNKNOWN)
			send_key(b.modifier, false);
	} else {
		g_held = &b;
	}
}

void release_held()
{
	if (!g_held)
		return;
	send_key(g_held->key, false);
	if (g_held->modifier != SDLK_UNKNOWN)
		send_key(g_held->modifier, false);
	g_held = nullptr;
}

const touch_button *hit(const touch_button *const first, const touch_button *const last, const int px, const int py)
{
	for (auto b = first; b != last; ++b)
		if (px >= b->x0 && px <= b->x1 && py >= b->y0 && py <= b->y1)
			return b;
	return nullptr;
}

/* Takes the touch events that belong to the buttons; true if e is consumed. */
bool ui_touch(const d2ds_touch_event &e, const int w, const int h)
{
	const int px = int(e.x0 * w), py = int(e.y0 * h);
	switch (e.action) {
	case 0:	/* ACTION_DOWN: the first finger decides who owns the sequence */
		if (auto b = hit(std::begin(g_buttons), std::end(g_buttons), px, py)) {
			g_seq_on_ui = true;
			g_flash_ms[b - g_buttons] = d2ds_now_ms();
			press(*b);
			LOG_BUTTON(b->label);
			return true;
		}
		if (auto b = d2ds_layout() == 0 ? hit(std::begin(g_weapon_areas), std::end(g_weapon_areas), px, py) : nullptr) {
			g_seq_on_ui = true;
			press(*b);
			LOG_BUTTON(b->label);
			return true;
		}
		/* the frame, the button panel and the status bar: no map gestures */
		g_seq_on_ui = py >= g_panel_y1 - map_frame || py < map_frame || px < map_frame || px >= map_x1();
		return g_seq_on_ui;
	case 1:	/* UP */
	case 3:	/* CANCEL */
		release_held();
		if (g_seq_on_ui) {
			g_seq_on_ui = false;
			return true;
		}
		return false;
	default:
		return g_seq_on_ui;
	}
}

/* A bevelled frame: light top/left and dark bottom/right (raised), or the
 * other way round (sunk), t pixels thick, like the status bar's metal. */
void bevel(dcx::grs_canvas &canvas, int x0, int y0, int x1, int y1, int t, dcx::color_palette_index light, dcx::color_palette_index dark)
{
	using namespace dcx;
	gr_rect(canvas, x0, y0, x1, y0 + t - 1, light);
	gr_rect(canvas, x0, y0, x0 + t - 1, y1, light);
	gr_rect(canvas, x0 + 1, y1 - t + 1, x1, y1, dark);
	gr_rect(canvas, x1 - t + 1, y0 + 1, x1, y1, dark);
}

/* frame of a vclip at the current time, from the game data */
dcx::grs_bitmap *vclip_frame(const vclip_index vc, const uint32_t now)
{
	using namespace dcx;
	using namespace dsx;
	const unsigned i = unsigned(vc);
	if (i >= Vclip.size())
		return nullptr;
	const auto &v = Vclip[vc];
	if (!v.num_frames || v.num_frames > v.frames.size())
		return nullptr;
	const unsigned ms = unsigned(f2fl(v.frame_time) * 1000.0f);
	const auto bi = v.frames[ms ? (now / ms) % v.num_frames : 0];
	if (!static_cast<uint16_t>(bi))
		return nullptr;
	PIGGY_PAGE_IN(bi);
	auto &bm = GameBitmaps[bi];
	return bm.bm_w > 0 && bm.bm_h > 0 ? &bm : nullptr;
}

dcx::grs_bitmap *sprite_icon(const touch_button &b, const uint32_t now)
{
	using namespace dcx;
	using namespace dsx;
	switch (b.icon) {
	case icon_kind::powerup:
		return vclip_frame(Powerup_info[powerup_type_t(b.icon_id)].vclip_num, now);
	case icon_kind::weapon: {
		auto &wi = Weapon_info[weapon_id_type(b.icon_id)];
		if (wi.render == weapon_info::render_type::vclip)
			return vclip_frame(wi.weapon_vclip, now);
		if (!static_cast<uint16_t>(wi.bitmap))
			return nullptr;
		PIGGY_PAGE_IN(wi.bitmap);
		auto &bm = GameBitmaps[wi.bitmap];
		return bm.bm_w > 0 && bm.bm_h > 0 ? &bm : nullptr;
	}
	default:
		return nullptr;
	}
}

/* models' textures are paged in only for objects in the level */
const polymodel *paged_model(const polymodel &pm)
{
	using namespace dcx;
	using namespace dsx;
	if (!pm.n_models)
		return nullptr;
	static const polymodel *paged[4];
	for (auto p : paged)
		if (p == &pm)
			return &pm;
	for (unsigned t = 0; t < pm.n_textures; t++)
		PIGGY_PAGE_IN(ObjBitmaps[ObjBitmapPtrs[pm.first_texture + t]]);
	std::rotate(std::begin(paged), std::begin(paged) + 1, std::end(paged));
	paged[3] = &pm;
	return &pm;
}

/* the Guide-Bot's model: the robot type marked as companion */
const polymodel *companion_model()
{
	using namespace dcx;
	using namespace dsx;
	auto &ris = LevelSharedRobotInfoState;
	for (unsigned i = 0; i < ris.N_robot_types && i < ris.Robot_info.size(); i++) {
		const auto &ri = ris.Robot_info[robot_id(i)];
		if (ri.companion) {
			return paged_model(LevelSharedPolygonModelState.Polygon_models[ri.model_num]);
		}
	}
	return nullptr;
}

/* label text centred line by line in [x0, x1], its first line at y */
void centred_label(dcx::grs_canvas &canvas, const dcx::grs_font &font, const int x0, const int x1, int y, const char *text)
{
	using namespace dcx;
	char line[32];
	for (const char *p = text; *p;) {
		const char *const nl = std::strchr(p, '\n');
		const size_t n = std::min(sizeof line - 1, nl ? size_t(nl - p) : std::strlen(p));
		std::memcpy(line, p, n);
		line[n] = 0;
		const auto sz = gr_get_string_size(font, line);
		gr_string(canvas, font, (x0 + x1 - int(sz.width)) / 2, y, line);
		y += LINE_SPACING(font, font);
		if (!nl)
			break;
		p = nl + 1;
	}
}

/* like draw_model_picture() (polyobj.cpp), with a zoom: some models' radius is
 * much larger than what is visible (the flare); no clear, so the pressed
 * button's green shows behind it */
void draw_model_icon(dcx::grs_canvas &canvas, const polymodel &pm, const dcx::vms_angvec &angles, const float zoom)
{
	using namespace dcx;
	using namespace dsx;
	const g3s_lrgb lrgb{f1_0, f1_0, f1_0};
	g3_start_frame(canvas);
	vms_vector pos{};
	g3_set_view_matrix(pos, vmd_identity_matrix, 0x9000);
	pos.z = fix(float(pm.rad ? fixmuldiv(0x60000, pm.rad, 0x28000) : 0x60000) * zoom);
	const auto &&orient{vm_angles_2_matrix(angles)};
	draw_polygon_model(canvas, draw_tmap, pos, orient, nullptr, pm, 0, lrgb, nullptr, alternate_textures{});
	g3_end_frame();
}

const polymodel *button_model(const touch_button &b, float &zoom)
{
	zoom = 1.0f;
	using namespace dcx;
	using namespace dsx;
	if (b.icon == icon_kind::companion)
		return companion_model();
	if (b.icon == icon_kind::weapon) {
		auto &wi = Weapon_info[weapon_id_type(b.icon_id)];
		zoom = 0.6f;	/* the flare: a small stick inside a large radius */
		if (wi.render == weapon_info::render_type::polymodel)
			return paged_model(LevelSharedPolygonModelState.Polygon_models[wi.model_num]);
	}
	return nullptr;
}

void draw_buttons(dcx::grs_canvas &canvas, const int w)
{
	using namespace dcx;
	using namespace dsx;
	auto &font = *GAME_FONT;
	const uint32_t now = d2ds_now_ms();
	/* one metal plate like the status bar's, over everything but the map
	 * window: raised outer edge, the map in a sunk window with a 4 px bevel,
	 * rivets in the plate's corners */
	const auto metal = BM_XRGB(11, 11, 10), metal_light = BM_XRGB(20, 20, 19), metal_dark = BM_XRGB(4, 4, 4);
	const int y1 = g_panel_y1 - 1, mx0 = map_frame, my0 = map_frame, mx1 = map_x1(), my1 = g_panel_y1 - map_frame;
	gr_rect(canvas, 0, 0, w - 1, my0 - 1, metal);
	gr_rect(canvas, 0, my1 + 1, w - 1, y1, metal);
	gr_rect(canvas, 0, my0, mx0 - 1, my1, metal);
	gr_rect(canvas, mx1 + 1, my0, w - 1, my1, metal);
	bevel(canvas, 0, 0, w - 1, y1, 3, metal_light, metal_dark);
	bevel(canvas, mx0 - 4, my0 - 4, mx1 + 4, my1 + 4, 4, metal_dark, metal_light);
	for (const int rx : {6, panel_x0 - 10})
		for (const int ry : {6, y1 - 10}) {
			gr_rect(canvas, rx, ry, rx + 4, ry + 4, metal_light);
			gr_rect(canvas, rx + 2, ry + 2, rx + 4, ry + 4, metal_dark);
		}
	for (unsigned i = 0; i < std::size(g_buttons); i++) {
		const auto &b = g_buttons[i];
		const bool lit = (g_held == &b) || now - g_flash_ms[i] < 200;
		/* raised metal frame (pressed: sunk), black window inside like the weapon boxes */
		bevel(canvas, b.x0, b.y0, b.x1, b.y1, 4, lit ? metal_dark : metal_light, lit ? metal_light : metal_dark);
		const int wx0 = b.x0 + 8, wy0 = b.y0 + 8, wx1 = b.x1 - 8, wy1 = b.y1 - 8;
		bevel(canvas, wx0, wy0, wx1, wy1, 2, metal_dark, metal_light);
		gr_rect(canvas, wx0 + 2, wy0 + 2, wx1 - 2, wy1 - 2, lit ? BM_XRGB(0, 9, 0) : BM_XRGB(0, 0, 0));

		/* icon above, label along the bottom: the same for every button */
		const auto sz = gr_get_string_size(font, b.label);
		const int label_y = wy1 - 6 - int(sz.height);
		const int ix0 = wx0 + 6, iy0 = wy0 + 6, ix1 = wx1 - 6, iy1 = label_y - 4;
		float zoom;
		if (const auto *const pm = button_model(b, zoom)) {
			{
				/* 3D: drawn into a sub-canvas while the bottom is presented as the screen */
				auto sub = gr_create_sub_canvas(canvas, ix0, iy0, ix1 - ix0, iy1 - iy0);
				const vms_angvec angles{-1200, 0, fixang(now * 12)};	/* tilted, turning ~1 turn per 5 s */
				draw_model_icon(*sub, *pm, angles, zoom);
				last_width = canvas.cv_bitmap.bm_w;
				last_height = canvas.cv_bitmap.bm_h;
				glViewport(0, 0, canvas.cv_bitmap.bm_w, canvas.cv_bitmap.bm_h);
			}
		} else if (auto *const bm = sprite_icon(b, now)) {
			/* integer scale where it fits, like the status bar's own 2x */
			const int aw = ix1 - ix0, ah = iy1 - iy0;
			float k = std::min(float(aw) / bm->bm_w, float(ah) / bm->bm_h);
			if (k >= 1.0f)
				k = std::floor(k);
			const int dw = int(bm->bm_w * k), dh = int(bm->bm_h * k);
			ogl_ubitmapm_cs(canvas, (ix0 + ix1 - dw) / 2, (iy0 + iy1 - dh) / 2, dw, dh, *bm, 255);
		}
		gr_set_fontcolor(canvas, lit ? BM_XRGB(31, 31, 18) : BM_XRGB(0, 24, 0), -1);
		centred_label(canvas, font, wx0, wx1, label_y, b.label);
	}
}

void apply_gestures(int w, int h, int full_h)
{
	d2ds_touch_event ev[64];
	const unsigned n = d2ds_bottom_pop_events(ev, 64);
	auto &g = g_gesture;
	const float aspect = float(h) / float(w ? w : 1);
	for (unsigned i = 0; i < n; i++) {
		const auto &e = ev[i];
		if (ui_touch(e, w, full_h)) {
			g.pointers = 0;
			continue;
		}
		switch (e.action) {
		case 0:	/* ACTION_DOWN */
			if (e.ms - g.last_down_ms < 350 && std::hypot(e.x0 - g.last_down_x, (e.y0 - g.last_down_y) * aspect) < 0.06f)
				g_cam.reset();	/* double tap */
			g.last_down_ms = e.ms;
			g.last_down_x = e.x0;
			g.last_down_y = e.y0;
			break;
		case 2:	/* ACTION_MOVE */
			if (e.pointers == 1 && g.pointers == 1) {
				/* drag: orbit around the ship; a full-width drag turns 180 degrees */
				g_cam.heading += fixang(int((e.x0 - g.x0) * 32768.0f));
				const int p = int(g_cam.pitch) + int((e.y0 - g.y0) * 24576.0f);
				g_cam.pitch = fixang(std::clamp(p, -16000, 16000));
			} else if (e.pointers >= 2 && g.pointers >= 2) {
				/* pinch: zoom */
				const float before = std::hypot(g.x1 - g.x0, g.y1 - g.y0), after = span(e);
				if (before > 0.02f && after > 0.02f)
					g_cam.dist = std::clamp(fix(double(g_cam.dist) * before / after), i2f(20 * 2), i2f(20 * 100));
				/* two-finger drag: pan along the view plane, scaled to the distance */
				const float dmx = (e.x0 + e.x1 - g.x0 - g.x1) * 0.5f, dmy = (e.y0 + e.y1 - g.y0 - g.y1) * 0.5f;
				dcx::vms_vector right{}, up{};
				dsx::d2ds_live_automap_view_axes(right, up);
				const fix sx = fix(-dmx * 1.2f * float(g_cam.dist)), sy = fix(dmy * 1.2f * aspect * float(g_cam.dist));
				dcx::vm_vec_scale_add2(g_cam.pan, right, sx);
				dcx::vm_vec_scale_add2(g_cam.pan, up, sy);
			}
			break;
		}
		g.pointers = (e.action == 1 /* UP */ || e.action == 3 /* CANCEL */) ? 0
			: (e.action == 6 /* POINTER_UP */ ? e.pointers - 1 : e.pointers);
		/* after a pointer goes up, x0/x1 of the next MOVE may be other fingers: start over */
		g.x0 = e.x0; g.y0 = e.y0; g.x1 = e.x1; g.y1 = e.y1;
		if (e.action == 6 || e.action == 5)
			g.pointers = 0;	/* resume tracking on the next MOVE */
	}
}

void draw_touch_dots(dcx::grs_canvas &canvas, int w, int h)
{
	using namespace dcx;
	d2ds_touch t[16];
	unsigned total = 0;
	const unsigned n = d2ds_bottom_touches(t, 16, &total);
	const uint32_t now = d2ds_now_ms();
	for (unsigned i = n; i--;) {
		const uint32_t age = now - t[i].ms;
		if (age > 700)
			continue;
		const int c = 31 - int(age * 24 / 700);
		const int px = int(t[i].x * w), py = int(t[i].y * h), r = 10;
		gr_rect(canvas, px - r, py - r, px + r, py + r, BM_XRGB(c, c * 3 / 4, 4));
	}
}

void draw_test_screen(dcx::grs_canvas &canvas, int w, int h)
{
	using namespace dcx;
	using namespace dsx;
	auto &title_font = *MEDIUM2_FONT;
	auto &font = *GAME_FONT;
	const int line = int(LINE_SPACING(font, font) * 1.5f);
	const auto frame = BM_XRGB(10, 20, 31);
	gr_rect(canvas, 0, 0, w - 1, 3, frame);
	gr_rect(canvas, 0, h - 4, w - 1, h - 1, frame);
	gr_rect(canvas, 0, 0, 3, h - 1, frame);
	gr_rect(canvas, w - 4, 0, w - 1, h - 1, frame);
	gr_set_fontcolor(canvas, BM_XRGB(28, 28, 28), -1);	/* GAME_FONT is monochrome: needs a colour */
	gr_string(canvas, title_font, 40, 32, "DESCENT 2 - BOTTOM SCREEN");
	char buf[128];
	int y = 32 + int(LINE_SPACING(title_font, font)) + line;
	gr_string(canvas, font, 40, y, "STATE: MENU");
	y += line;
	snprintf(buf, sizeof buf, "FPS  TOP %.1f   BOTTOM %.1f", g_top_fps, g_bottom_fps);
	gr_string(canvas, font, 40, y, buf);
	draw_touch_dots(canvas, w, h);
}

void draw_level(dcx::grs_canvas &canvas, int w, int h)
{
	using namespace dcx;
	using namespace dsx;
	auto &font = *GAME_FONT;

	/* Stage 4 layout, as Descent's own 640x480 screen at 2x: the live map on
	 * top, the original status bar (gauges.cpp) along the bottom. While this
	 * draws, the bottom canvas is presented as the screen: DXX scales gauges
	 * by the screen size and flips viewports by the screen canvas height. */
	auto &scr = *grd_curscreen;
	const auto saved_sw = scr.get_screen_width(), saved_sh = scr.get_screen_height();
	const auto saved_bw = scr.sc_canvas.cv_bitmap.bm_w, saved_bh = scr.sc_canvas.cv_bitmap.bm_h;
	scr.set_screen_width_height(w, h);
	scr.sc_canvas.cv_bitmap.bm_w = w;
	scr.sc_canvas.cv_bitmap.bm_h = h;

	const bool status_bar = d2ds_layout() == 0;
	layout_buttons(status_bar ? panel_y1_status_bar : h);
	/* the map in its window in the metal plate (draw_buttons draws the plate) */
	const int map_h = g_panel_y1 - 2 * map_frame + 1, map_w = map_x1() - map_frame + 1;
	if (!g_map_canvas || g_map_canvas_h != map_h || g_map_canvas_w != map_w) {
		g_map_canvas = gr_create_sub_canvas(canvas, map_frame, map_frame, map_w, map_h);
		g_map_canvas_w = map_w;
		g_map_canvas_h = map_h;
	}
	apply_gestures(w, map_h, h);
	const vms_angvec angles{g_cam.pitch, 0, g_cam.heading};
	d2ds_live_automap_draw(*g_map_canvas, angles, g_cam.dist, g_cam.pan);
	/* draw_automap_core ends with ogl_end_frame(), which sets the screen-size viewport */
	last_width = w;
	last_height = h;
	glViewport(0, 0, w, h);

	if (status_bar) {
		d2ds_draw_status_bar(canvas);
		last_width = w;
		last_height = h;
		glViewport(0, 0, w, h);
	}
	draw_buttons(canvas, w);

	scr.set_screen_width_height(saved_sw, saved_sh);
	scr.sc_canvas.cv_bitmap.bm_w = saved_bw;
	scr.sc_canvas.cv_bitmap.bm_h = saved_bh;

	if (d2ds_cfg_show_fps()) {
		char buf[64];
		gr_set_fontcolor(canvas, BM_XRGB(20, 31, 20), -1);	/* GAME_FONT is monochrome: needs a colour */
		snprintf(buf, sizeof buf, "FPS %.0f / %.0f", g_top_fps, g_bottom_fps);
		gr_string(canvas, font, panel_x0 - 24 - int(gr_get_string_size(font, buf).width), 16, buf);
	}
	draw_touch_dots(canvas, w, h);	/* touches are normalised to the whole bottom screen */
	g_last_level_frame_ms = d2ds_now_ms();
}

void draw_bottom(int w, int h)
{
	using namespace dcx;
	using namespace dsx;
	if (w != g_canvas_w || h != g_canvas_h) {
		gr_init_canvas(g_canvas, nullptr, bm_mode::ogl, w, h);
		g_canvas_w = w;
		g_canvas_h = h;
	}
	glClearColor(0, 0, 0, 1);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	if (!GAME_FONT || !MEDIUM2_FONT)
		return;	/* fonts not loaded yet (very early start-up) */
	if (Game_wind)
		draw_level(g_canvas, w, h);
	else {
		d2ds_touch_event drop[64];
		while (d2ds_bottom_pop_events(drop, 64) == 64) {}	/* gestures only matter in a level */
		draw_test_screen(g_canvas, w, h);
	}
}

}

/* gauges.cpp (patch 0014): while the bottom shows the status bar, the top's
 * full-screen HUD leaves out energy, shields, weapons, keys, score and lives. */
bool d2ds_second_screen_hud()
{
	return d2ds_layout() == 0 && g_last_level_frame_ms && d2ds_now_ms() - g_last_level_frame_ms < 1000;
}

void d2ds_second_screen_after_swap()
{
	const uint32_t now = d2ds_now_ms();
	/* With the status bar on the bottom, the top shows the full view without a
	 * cockpit (F3 would bring one back; it is switched to full screen again). */
	/* Cockpit on top: switched to the full cockpit once when that layout is
	 * chosen (or first seen in a level); F3 then cycles the top as usual. */
	static int applied_layout = -1;
	const int layout = d2ds_layout();
	if (dsx::Game_wind && Screen_mode == SCREEN_GAME && layout != applied_layout) {
		applied_layout = layout;
		if (layout == 1 && PlayerCfg.CockpitMode[1] == cockpit_mode_t::full_screen) {
			using namespace dcx;
			using namespace dsx;
			PlayerCfg.CockpitMode[0] = cockpit_mode_t::full_cockpit;
			select_cockpit(cockpit_mode_t::full_cockpit);
		}
	}
	if (dsx::Game_wind && Screen_mode == SCREEN_GAME && d2ds_second_screen_hud()
	    && (PlayerCfg.CockpitMode[1] == cockpit_mode_t::full_cockpit || PlayerCfg.CockpitMode[1] == cockpit_mode_t::status_bar)) {
		using namespace dcx;
		using namespace dsx;
		PlayerCfg.CockpitMode[0] = cockpit_mode_t::full_screen;
		select_cockpit(cockpit_mode_t::full_screen);
	}
	static bool fps_cfg_applied;
	if (!fps_cfg_applied) {
		fps_cfg_applied = true;
		dcx::CGameCfg.FPSIndicator = d2ds_cfg_show_fps();
	}
	g_top_frames++;
	if (now - g_fps_t0 >= 1000) {
		g_top_fps = g_top_frames * 1000.0f / float(now - g_fps_t0);
		g_top_frames = 0;
		g_fps_t0 = now;
	}
	if (int32_t(now - g_next_ms) < 0)
		return;
	g_next_ms += frame_ms;
	if (int32_t(now - g_next_ms) > 100)
		g_next_ms = now + frame_ms;	/* fell behind (pause etc.): resync, no burst */

	int w = 0, h = 0;
	if (!d2ds_bottom_begin(&w, &h))
		return;
	GLint vp[4];
	glGetIntegerv(GL_VIEWPORT, vp);
	const unsigned saved_w = dcx::last_width, saved_h = dcx::last_height;
	dcx::last_width = w;
	dcx::last_height = h;
	glViewport(0, 0, w, h);

	draw_bottom(w, h);

	glViewport(vp[0], vp[1], vp[2], vp[3]);
	dcx::last_width = saved_w;
	dcx::last_height = saved_h;
	d2ds_bottom_end();

	g_bottom_frames++;
	if (now - g_bfps_t0 >= 1000) {
		g_bottom_fps = g_bottom_frames * 1000.0f / float(now - g_bfps_t0);
		g_bottom_frames = 0;
		g_bfps_t0 = now;
	}
}
