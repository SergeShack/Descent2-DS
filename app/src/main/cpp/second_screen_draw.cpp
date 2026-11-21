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

#include <algorithm>
#include <cmath>
#include <cstdio>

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

void apply_gestures(int w, int h)
{
	d2ds_touch_event ev[64];
	const unsigned n = d2ds_bottom_pop_events(ev, 64);
	auto &g = g_gesture;
	const float aspect = float(h) / float(w ? w : 1);
	for (unsigned i = 0; i < n; i++) {
		const auto &e = ev[i];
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

	const int map_h = int(h * 2 / 2.6);	/* where the status bar begins (update_cockpits) */
	if (!g_map_canvas || g_map_canvas_h != map_h || g_map_canvas_w != w) {
		g_map_canvas = gr_create_sub_canvas(canvas, 0, 0, w, map_h);
		g_map_canvas_w = w;
		g_map_canvas_h = map_h;
	}
	apply_gestures(w, map_h);
	const vms_angvec angles{g_cam.pitch, 0, g_cam.heading};
	d2ds_live_automap_draw(*g_map_canvas, angles, g_cam.dist, g_cam.pan);
	/* draw_automap_core ends with ogl_end_frame(), which sets the screen-size viewport */
	last_width = w;
	last_height = h;
	glViewport(0, 0, w, h);

	d2ds_draw_status_bar(canvas);
	last_width = w;
	last_height = h;
	glViewport(0, 0, w, h);

	scr.set_screen_width_height(saved_sw, saved_sh);
	scr.sc_canvas.cv_bitmap.bm_w = saved_bw;
	scr.sc_canvas.cv_bitmap.bm_h = saved_bh;

	char buf[64];
	gr_set_fontcolor(canvas, BM_XRGB(20, 31, 20), -1);	/* GAME_FONT is monochrome: needs a colour */
	snprintf(buf, sizeof buf, "FPS %.0f / %.0f", g_top_fps, g_bottom_fps);
	gr_string(canvas, font, w - 24 - int(gr_get_string_size(font, buf).width), 16, buf);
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
	return g_last_level_frame_ms && d2ds_now_ms() - g_last_level_frame_ms < 1000;
}

void d2ds_second_screen_after_swap()
{
	const uint32_t now = d2ds_now_ms();
	/* With the status bar on the bottom, the top shows the full view without a
	 * cockpit (F3 would bring one back; it is switched to full screen again). */
	if (dsx::Game_wind && Screen_mode == SCREEN_GAME && d2ds_second_screen_hud()
	    && (PlayerCfg.CockpitMode[1] == cockpit_mode_t::full_cockpit || PlayerCfg.CockpitMode[1] == cockpit_mode_t::status_bar)) {
		using namespace dcx;
		using namespace dsx;
		PlayerCfg.CockpitMode[0] = cockpit_mode_t::full_screen;
		select_cockpit(cockpit_mode_t::full_screen);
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
