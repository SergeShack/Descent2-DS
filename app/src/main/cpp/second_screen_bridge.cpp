/*
 * Descent2-DS second screen: the EGL side, no DXX dependencies.
 *
 * The bottom screen's Surface comes from CompanionActivity (Java, UI thread)
 * through JNI. The engine (SDL thread) draws it from its own GL context:
 * d2ds_bottom_begin() wraps the window in an EGLSurface made from SDL's
 * EGLDisplay/EGLConfig/EGLContext (created on first use), makes it current;
 * d2ds_bottom_end() swaps (interval 0, so the top screen's vsync is not
 * halved) and makes SDL's surfaces current again. Proven in probe/ on the Duo.
 *
 * g_lock is held from begin to end, so the UI thread's surfaceDestroyed (lid,
 * HOME) waits for a frame in progress and then destroys the EGLSurface while
 * it is not current anywhere. If the SDL thread is blocked (app paused), the
 * UI thread is never blocked by it.
 */
#include "second_screen_bridge.h"
#include "anaglyph.h"

#include <EGL/egl.h>
#include <android/log.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <jni.h>
#include <pthread.h>
#include <time.h>

#define TAG "D2DS"
#define LOG(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

namespace {

pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
ANativeWindow *g_win;			/* guarded */
int g_win_gen, g_fail_gen = -1;	/* guarded */
EGLSurface g_surf = EGL_NO_SURFACE;	/* guarded */
bool g_fresh;
EGLDisplay g_dpy = EGL_NO_DISPLAY;	/* SDL thread only */
EGLConfig g_cfg;
EGLContext g_ctx = EGL_NO_CONTEXT;
EGLSurface g_top_draw = EGL_NO_SURFACE, g_top_read = EGL_NO_SURFACE;

constexpr unsigned max_touches = 32;
d2ds_touch g_touches[max_touches];	/* guarded, ring */
unsigned g_touch_head, g_touch_total;

constexpr unsigned max_events = 128;
d2ds_touch_event g_events[max_events];	/* guarded, FIFO */
unsigned g_ev_read, g_ev_write;

uint32_t now_ms()
{
	timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return uint32_t(ts.tv_sec * 1000u + ts.tv_nsec / 1000000u);
}

void drop_locked(const char *why)
{
	if (g_surf != EGL_NO_SURFACE) {
		if (!eglDestroySurface(g_dpy, g_surf))
			LOG("second screen: eglDestroySurface 0x%x", eglGetError());
		g_surf = EGL_NO_SURFACE;
	}
	if (g_win) {
		ANativeWindow_release(g_win);
		g_win = nullptr;
		LOG("second screen: surface released (%s)", why);
	}
}

/* SDL's EGL objects, read once from the current context on the SDL thread. */
bool init_egl()
{
	if (g_dpy != EGL_NO_DISPLAY)
		return true;
	const EGLDisplay dpy = eglGetCurrentDisplay();
	const EGLContext ctx = eglGetCurrentContext();
	if (dpy == EGL_NO_DISPLAY || ctx == EGL_NO_CONTEXT)
		return false;
	EGLint id = 0, n = 0;
	eglQueryContext(dpy, ctx, EGL_CONFIG_ID, &id);
	const EGLint want[] = {EGL_CONFIG_ID, id, EGL_NONE};
	if (!eglChooseConfig(dpy, want, &g_cfg, 1, &n) || n < 1) {
		LOG("second screen: SDL's EGLConfig %d not found (0x%x)", id, eglGetError());
		return false;
	}
	g_dpy = dpy;
	g_ctx = ctx;
	LOG("second screen: using SDL's EGL context (config %d)", id);
	return true;
}

}

extern "C" {

JNIEXPORT void JNICALL
Java_io_github_sergeshack_descent2ds_SecondScreen_nSurfaceChanged(JNIEnv *env, jclass, jobject surface, jint w, jint h)
{
	ANativeWindow *win = ANativeWindow_fromSurface(env, surface);
	pthread_mutex_lock(&g_lock);
	if (win != g_win) {
		drop_locked("replaced");
		g_win = win;
		g_win_gen++;
	} else if (win) {
		ANativeWindow_release(win);
	}
	pthread_mutex_unlock(&g_lock);
	LOG("second screen: surface %dx%d", w, h);
}

JNIEXPORT void JNICALL
Java_io_github_sergeshack_descent2ds_SecondScreen_nSurfaceDestroyed(JNIEnv *, jclass)
{
	pthread_mutex_lock(&g_lock);
	drop_locked("destroyed");
	pthread_mutex_unlock(&g_lock);
}

JNIEXPORT void JNICALL
Java_io_github_sergeshack_descent2ds_SecondScreen_nTouch(JNIEnv *, jclass, jint action, jint pointers, jfloat x0, jfloat y0, jfloat x1, jfloat y1)
{
	const uint32_t ms = now_ms();
	pthread_mutex_lock(&g_lock);
	d2ds_touch &t = g_touches[g_touch_head];
	t.x = x0;
	t.y = y0;
	t.action = action;
	t.pointer = pointers;
	t.ms = ms;
	g_touch_head = (g_touch_head + 1) % max_touches;
	if (action == 0 /* DOWN */ || action == 5 /* POINTER_DOWN */)
		g_touch_total++;
	if (g_ev_write - g_ev_read < max_events)	/* drop when the engine is not reading (paused) */
		g_events[g_ev_write++ % max_events] = {action, pointers, x0, y0, x1, y1, ms};
	pthread_mutex_unlock(&g_lock);
}

}

bool d2ds_bottom_begin(int *w, int *h)
{
	if (!init_egl())
		return false;
	pthread_mutex_lock(&g_lock);
	if (!g_win)
		goto fail;
	g_top_draw = eglGetCurrentSurface(EGL_DRAW);
	g_top_read = eglGetCurrentSurface(EGL_READ);
	if (g_top_draw == EGL_NO_SURFACE)	/* SDL has no surface (backgrounded) */
		goto fail;
	if (g_surf == EGL_NO_SURFACE) {
		if (g_fail_gen == g_win_gen)
			goto fail;
		g_surf = eglCreateWindowSurface(g_dpy, g_cfg, g_win, nullptr);
		if (g_surf == EGL_NO_SURFACE) {
			LOG("second screen: eglCreateWindowSurface 0x%x", eglGetError());
			g_fail_gen = g_win_gen;
			goto fail;
		}
		g_fresh = true;
	}
	if (!eglMakeCurrent(g_dpy, g_surf, g_surf, g_ctx)) {
		LOG("second screen: eglMakeCurrent 0x%x", eglGetError());
		eglMakeCurrent(g_dpy, g_top_draw, g_top_read, g_ctx);
		eglDestroySurface(g_dpy, g_surf);
		g_surf = EGL_NO_SURFACE;
		g_fail_gen = g_win_gen;
		goto fail;
	}
	if (g_fresh) {
		g_fresh = false;
		eglSwapInterval(g_dpy, 0);
	}
	eglQuerySurface(g_dpy, g_surf, EGL_WIDTH, w);
	eglQuerySurface(g_dpy, g_surf, EGL_HEIGHT, h);
	return true;	/* g_lock stays held until d2ds_bottom_end() */
fail:
	pthread_mutex_unlock(&g_lock);
	return false;
}

void d2ds_bottom_end()
{
	/* With the anaglyph on, the composite pass draws and swaps, then gives
	 * the context back to SDL's surfaces. */
	if (d2ds_stereo_present(1, g_surf, g_top_draw, g_top_read)) {
		pthread_mutex_unlock(&g_lock);
		return;
	}
	if (!eglSwapBuffers(g_dpy, g_surf)) {
		LOG("second screen: eglSwapBuffers 0x%x", eglGetError());
		eglMakeCurrent(g_dpy, g_top_draw, g_top_read, g_ctx);
		eglDestroySurface(g_dpy, g_surf);
		g_surf = EGL_NO_SURFACE;	/* recreated next frame if the window is still there */
	} else if (!eglMakeCurrent(g_dpy, g_top_draw, g_top_read, g_ctx)) {
		LOG("second screen: could not give the context back to SDL: 0x%x", eglGetError());
	}
	pthread_mutex_unlock(&g_lock);
}

unsigned d2ds_bottom_touches(d2ds_touch *out, unsigned max, unsigned *total)
{
	/* Called between begin and end (lock held). Newest first. */
	unsigned n = 0;
	for (unsigned i = 0; i < max_touches && n < max; i++) {
		const d2ds_touch &t = g_touches[(g_touch_head + max_touches - 1 - i) % max_touches];
		if (!t.ms)
			break;
		out[n++] = t;
	}
	if (total)
		*total = g_touch_total;
	return n;
}

unsigned d2ds_bottom_pop_events(d2ds_touch_event *out, unsigned max)
{
	/* Called between begin and end: g_lock is already held (it is not recursive). */
	unsigned n = 0;
	while (g_ev_read != g_ev_write && n < max)
		out[n++] = g_events[g_ev_read++ % max_events];
	return n;
}

uint32_t d2ds_now_ms()
{
	return now_ms();
}
