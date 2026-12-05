/*
 * Descent2-DS red/cyan anaglyph 3D (anaglyph.cpp): eye buffers for the
 * OpenGL ES 1.1 engine and the Dubois composite pass. No DXX dependencies.
 */
#pragma once

#include <EGL/egl.h>

/* Screens: 0 = top (SDL's window), 1 = bottom (second_screen_bridge.cpp). */

/* Start of a screen's frame, with its surface current: while the anaglyph is
 * on, the frame is drawn into the R eye buffer of that size. False: drawn as
 * usual. */
bool d2ds_stereo_begin(int which, int w, int h);
bool d2ds_stereo_begin_current(int which);	/* the size of the current draw surface */

/* Before each eye's pass of a 3D view in the rectangle x, y, w, h (GL window
 * coordinates, origin bottom left): binds that eye's buffer (0 = left,
 * 1 = right) and clears the rectangle. False: no anaglyph this frame, draw
 * the view once as usual. */
bool d2ds_stereo_eye(int eye, int x, int y, int w, int h);
/* After both eyes: back to R, where the rest of the frame is drawn flat. */
void d2ds_stereo_eyes_done(int x, int y, int w, int h);
/* A menu is drawn in this frame of the top screen: its cockpit and HUD stay
 * in the plane of the screen, as the menu. */
void d2ds_stereo_menu_frame();
/* Sets the width of lines (pixels, within what the GPU draws) and gives
 * the previous one, to set back. */
float d2ds_stereo_line_width(float w);

/* Instead of eglSwapBuffers(surf): draws the frame from the eye buffers to
 * surf, swaps it, and makes the ES1 context current again with back_draw /
 * back_read. False when this frame was not drawn into eye buffers or the
 * swap failed; the caller then swaps as usual. */
bool d2ds_stereo_present(int which, EGLSurface surf, EGLSurface back_draw, EGLSurface back_read);
bool d2ds_stereo_present_current(int which);	/* the current draw surface */
