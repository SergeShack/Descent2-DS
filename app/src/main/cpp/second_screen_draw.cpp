/*
 * Descent2-DS second screen: what the engine draws on the bottom screen.
 *
 * Stage 2 test content, drawn by the engine with its own 2D functions and
 * fonts (so later stages can reuse gauges/automap code): title in GAME_FONT,
 * game state, shields and energy, FPS of both screens, recent touches.
 *
 * Called from ogl_swap_buffers_internal() right after the top screen's swap
 * (patch 0010), on the SDL thread, in SDL's GL context. Runs at most at 30 Hz.
 * Uses a 1280x960 grs_canvas of its own; DXX's 2D code maps canvas coordinates
 * through last_width/last_height, so those and the viewport are switched to
 * the bottom size for the duration and restored afterwards.
 */
#include "dxxsconf.h"
#include "second_screen_bridge.h"

#include <cstdio>

#include "gr.h"
#include "gamefont.h"
#include "game.h"
#include "gameseq.h"
#include "object.h"
#include "player.h"
#include "d_levelstate.h"
#include "window.h"
#include "ogl_init.h"

namespace dcx {
extern unsigned last_width, last_height;
}

namespace {

uint32_t g_next_ms, g_fps_t0, g_bfps_t0;
unsigned g_top_frames, g_bottom_frames;
float g_top_fps, g_bottom_fps;
dcx::grs_main_canvas g_canvas;	/* like grd_curscreen->sc_canvas: bm_mode::ogl, no pixel buffer */
int g_canvas_w, g_canvas_h;

void draw_bottom(int w, int h)
{
	using namespace dcx;
	using namespace dsx;
	if (w != g_canvas_w || h != g_canvas_h) {
		gr_init_canvas(g_canvas, nullptr, bm_mode::ogl, w, h);
		g_canvas_w = w;
		g_canvas_h = h;
	}
	glClearColor(0.02f, 0.04f, 0.08f, 1);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	auto &canvas = g_canvas;
	if (!GAME_FONT || !MEDIUM2_FONT)
		return;	/* fonts not loaded yet (very early start-up) */
	auto &title_font = *MEDIUM2_FONT;
	auto &font = *GAME_FONT;
	const int line = int(LINE_SPACING(font, font) * 1.5f);

	/* frame */
	const auto frame = BM_XRGB(10, 20, 31);
	gr_rect(canvas, 0, 0, w - 1, 3, frame);
	gr_rect(canvas, 0, h - 4, w - 1, h - 1, frame);
	gr_rect(canvas, 0, 0, 3, h - 1, frame);
	gr_rect(canvas, w - 4, 0, w - 1, h - 1, frame);

	gr_set_fontcolor(canvas, BM_XRGB(31, 25, 6), -1);
	gr_string(canvas, title_font, 40, 32, "DESCENT 2 - BOTTOM SCREEN");

	char buf[128];
	int y = 32 + int(LINE_SPACING(title_font, font)) + line;
	gr_set_fontcolor(canvas, BM_XRGB(20, 31, 20), -1);
	if (Game_wind) {
		snprintf(buf, sizeof buf, "STATE: LEVEL %d%s", Current_level_num,
		         Game_wind->is_visible() ? "" : "  (MENU OVER GAME)");
		gr_string(canvas, font, 40, y, buf);
		y += line;
		auto &Objects = LevelUniqueObjectState.Objects;
		auto &vmobjptr = Objects.vmptr;
		auto &plrobj = get_local_plrobj();
		snprintf(buf, sizeof buf, "SHIELDS %d   ENERGY %d", f2ir(plrobj.shields), f2ir(plrobj.ctype.player_info.energy));
		gr_string(canvas, font, 40, y, buf);
	} else {
		gr_string(canvas, font, 40, y, "STATE: MENU");
	}
	y += line;
	snprintf(buf, sizeof buf, "FPS  TOP %.1f   BOTTOM %.1f", g_top_fps, g_bottom_fps);
	gr_string(canvas, font, 40, y, buf);
	y += line;

	d2ds_touch t[16];
	unsigned total = 0;
	const unsigned n = d2ds_bottom_touches(t, 16, &total);
	snprintf(buf, sizeof buf, "TOUCHES %u", total);
	gr_string(canvas, font, 40, y, buf);

	/* recent touches as squares, fading out over 2 s (newest drawn last) */
	const uint32_t now = d2ds_now_ms();
	for (unsigned i = n; i--;) {
		const uint32_t age = now - t[i].ms;
		if (age > 2000)
			continue;
		const int c = 31 - int(age * 24 / 2000);
		const int px = int(t[i].x * w), py = int(t[i].y * h), r = 18;
		gr_rect(canvas, px - r, py - r, px + r, py + r, BM_XRGB(c, c * 3 / 4, 4));
	}
}

}

void d2ds_second_screen_after_swap()
{
	const uint32_t now = d2ds_now_ms();
	g_top_frames++;
	if (now - g_fps_t0 >= 1000) {
		g_top_fps = g_top_frames * 1000.0f / float(now - g_fps_t0);
		g_top_frames = 0;
		g_fps_t0 = now;
	}
	if (int32_t(now - g_next_ms) < 0)
		return;
	g_next_ms += 33;
	if (int32_t(now - g_next_ms) > 100)
		g_next_ms = now + 33;	/* fell behind (pause etc.): resync, no burst */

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
