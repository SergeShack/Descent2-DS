/* Descent2-DS second screen: interface between the EGL bridge and the engine side. */
#pragma once
#include <cstdint>

struct d2ds_touch {
	float x, y;		/* 0..1 across the bottom surface */
	int action;		/* MotionEvent action (masked) */
	int pointer;	/* pointer count */
	uint32_t ms;	/* d2ds_now_ms() when received */
};

/* SDL thread only. begin: makes the bottom EGLSurface current with SDL's
 * context and reports its size; false if there is no bottom surface (then
 * nothing else is to be done). end: swaps, gives the context back to SDL. */
bool d2ds_bottom_begin(int *w, int *h);
void d2ds_bottom_end();
/* Between begin and end: recent touches, newest first; total = touches ever. */
unsigned d2ds_bottom_touches(d2ds_touch *out, unsigned max, unsigned *total);
uint32_t d2ds_now_ms();

/* Called by the engine right after each top-screen swap (patch 0010). */
void d2ds_second_screen_after_swap();
