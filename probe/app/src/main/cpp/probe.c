/*
 * Descent2-DS stage 0 probe: one GL ES 1.x context, two screens.
 *
 * Top screen: SDL2 window + context (as DXX-Rebirth with sdl2=1 opengles=1),
 * a spinning triangle and the FPS in seven-segment digits, vsync on.
 *
 * Bottom screen: the Java side hands over a Surface (Presentation or Activity
 * on the second display). We wrap it in an ANativeWindow and create a second
 * EGLSurface from SDL's own EGLDisplay/EGLConfig, then each frame, at 30 Hz,
 * make it current with SDL's context, draw, swap (interval 0, so the top
 * screen's vsync is not halved), and put SDL's surface back.
 *
 * Threading: Java's surface callbacks and touches run on the UI thread; the
 * drawing runs on the SDL thread. g_lock guards the bottom state. The bottom
 * EGLSurface is only current while the SDL thread holds g_lock, so the UI
 * thread can destroy it under the lock in surfaceDestroyed without waiting
 * for the SDL thread (which may be blocked while the app is paused).
 */
#include <SDL.h>
#include <EGL/egl.h>
#include <GLES/gl.h>
#include <android/log.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <jni.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

#define TAG "D2DS.native"
#define LOGI(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)  /* Duo Lite user build: only E reaches logcat */
#define LOGW(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

/* ---------------- bottom-screen state (guarded by g_lock) ---------------- */
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static EGLDisplay g_dpy = EGL_NO_DISPLAY;   /* set once by the SDL thread, before any bottom surface exists */
static EGLConfig g_cfg;
static ANativeWindow *g_bwin;
static int g_bgen, g_bfailgen = -1;          /* window generation; generation whose surface creation failed */
static EGLSurface g_bsurf = EGL_NO_SURFACE;
static int g_bsurf_fresh;
static int g_bsurfaces_made, g_bsurfaces_lost;

#define MAX_DOTS 48
static struct { float x, y; Uint32 at; } g_dots[MAX_DOTS];
static int g_dot_head, g_touches;

static void bottom_drop_locked(const char *why)
{
	if (g_bsurf != EGL_NO_SURFACE) {
		/* Never current here: the SDL thread restores its own surface before unlocking. */
		if (!eglDestroySurface(g_dpy, g_bsurf))
			LOGE("BOTTOM eglDestroySurface failed 0x%x", eglGetError());
		g_bsurf = EGL_NO_SURFACE;
		g_bsurfaces_lost++;
	}
	if (g_bwin) {
		ANativeWindow_release(g_bwin);
		g_bwin = NULL;
	}
	LOGI("BOTTOM released (%s)", why);
}

JNIEXPORT void JNICALL
Java_io_github_sergeshack_descent2ds_probe_Probe_nBottomSurfaceChanged(JNIEnv *env, jclass cls, jobject surface, jint w, jint h, jstring who)
{
	ANativeWindow *win = ANativeWindow_fromSurface(env, surface);
	const char *w8 = (*env)->GetStringUTFChars(env, who, NULL);
	pthread_mutex_lock(&g_lock);
	if (win != g_bwin) {
		bottom_drop_locked("new surface");
		g_bwin = win;
		g_bgen++;
	} else if (win) {
		ANativeWindow_release(win);   /* same window, just resized: drop the extra ref */
	}
	pthread_mutex_unlock(&g_lock);
	LOGI("BOTTOM surface from %s: %dx%d, window %dx%d fmt %d", w8,
	     w, h, win ? ANativeWindow_getWidth(win) : -1, win ? ANativeWindow_getHeight(win) : -1,
	     win ? ANativeWindow_getFormat(win) : -1);
	(*env)->ReleaseStringUTFChars(env, who, w8);
}

JNIEXPORT void JNICALL
Java_io_github_sergeshack_descent2ds_probe_Probe_nBottomSurfaceDestroyed(JNIEnv *env, jclass cls, jstring who)
{
	pthread_mutex_lock(&g_lock);
	bottom_drop_locked("surfaceDestroyed");
	pthread_mutex_unlock(&g_lock);
}

JNIEXPORT void JNICALL
Java_io_github_sergeshack_descent2ds_probe_Probe_nBottomTouch(JNIEnv *env, jclass cls, jfloat nx, jfloat ny, jint action, jint pointers)
{
	pthread_mutex_lock(&g_lock);
	g_dots[g_dot_head].x = nx;
	g_dots[g_dot_head].y = ny;
	g_dots[g_dot_head].at = SDL_GetTicks();
	g_dot_head = (g_dot_head + 1) % MAX_DOTS;
	if (action == 0 /* ACTION_DOWN */ || action == 5 /* POINTER_DOWN */)
		g_touches++;
	pthread_mutex_unlock(&g_lock);
}

/* ---------------- drawing helpers (GL ES 1.x, fixed function) ---------------- */
static const unsigned char seg_mask[10] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F };
/* segments a..g in a 1 x 2 cell, origin at top-left, y going down (negative) */
static const GLfloat seg_xy[7][4] = {
	{0, 0, 1, 0}, {1, 0, 1, -1}, {1, -1, 1, -2}, {0, -2, 1, -2}, {0, -1, 0, -2}, {0, 0, 0, -1}, {0, -1, 1, -1},
};

static void draw_text(const char *s, float x, float y, float size)
{
	GLfloat v[7 * 4 * 16];
	int n = 0;
	for (; *s && n < 7 * 4 * 15; s++, x += size * 1.5f) {
		if (*s == '.') {
			v[n++] = x + size * 0.4f; v[n++] = y - size * 2;
			v[n++] = x + size * 0.6f; v[n++] = y - size * 2;
			continue;
		}
		if (*s < '0' || *s > '9')
			continue;
		unsigned m = seg_mask[*s - '0'];
		for (int i = 0; i < 7; i++)
			if (m & (1u << i)) {
				v[n++] = x + seg_xy[i][0] * size; v[n++] = y + seg_xy[i][1] * size;
				v[n++] = x + seg_xy[i][2] * size; v[n++] = y + seg_xy[i][3] * size;
			}
	}
	glVertexPointer(2, GL_FLOAT, 0, v);
	glDrawArrays(GL_LINES, 0, n / 2);
}

static void draw_top(int w, int h, float t, float fps)
{
	float a = (float)w / (float)(h ? h : 1);
	glViewport(0, 0, w, h);
	glDisable(GL_DEPTH_TEST);
	glClearColor(0.05f, 0.05f, 0.15f + 0.1f * sinf(t), 1);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	glMatrixMode(GL_PROJECTION);
	glLoadIdentity();
	glOrthof(-a, a, -1, 1, -1, 1);
	glMatrixMode(GL_MODELVIEW);
	glLoadIdentity();
	glRotatef(t * 90.0f, 0, 0, 1);

	static const GLfloat tri[] = { 0, 0.8f, -0.7f, -0.45f, 0.7f, -0.45f };
	static const GLfloat col[] = { 1, 0.3f, 0.2f, 1, 0.2f, 1, 0.3f, 1, 0.3f, 0.4f, 1, 1 };
	glEnableClientState(GL_VERTEX_ARRAY);
	glEnableClientState(GL_COLOR_ARRAY);
	glVertexPointer(2, GL_FLOAT, 0, tri);
	glColorPointer(4, GL_FLOAT, 0, col);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glDisableClientState(GL_COLOR_ARRAY);

	char buf[16];
	snprintf(buf, sizeof buf, "%.1f", fps);
	glLoadIdentity();
	glLineWidth(4);
	glColor4f(1, 1, 0.2f, 1);
	draw_text(buf, -a + 0.06f, 0.94f, 0.07f);
	glColor4f(1, 1, 1, 1);
}

static void draw_bottom_scene(int w, int h, float t, float fps, int touches, Uint32 now)
{
	glViewport(0, 0, w, h);
	glDisable(GL_DEPTH_TEST);
	glClearColor(0.03f, 0.12f, 0.05f, 1);
	glClear(GL_COLOR_BUFFER_BIT);
	glMatrixMode(GL_PROJECTION);
	glLoadIdentity();
	glOrthof(0, 1, 1, 0, -1, 1);            /* touch space: (0,0) top-left, (1,1) bottom-right */
	glMatrixMode(GL_MODELVIEW);
	glLoadIdentity();
	glEnableClientState(GL_VERTEX_ARRAY);

	GLfloat grid[4 * 22];
	int n = 0;
	for (int i = 0; i <= 10; i++) {
		float p = i / 10.0f;
		grid[n++] = p; grid[n++] = 0; grid[n++] = p; grid[n++] = 1;
		grid[n++] = 0; grid[n++] = p; grid[n++] = 1; grid[n++] = p;
	}
	glLineWidth(1);
	glColor4f(0.2f, 0.45f, 0.25f, 1);
	glVertexPointer(2, GL_FLOAT, 0, grid);
	glDrawArrays(GL_LINES, 0, n / 2);

	/* a square bouncing around: proves the bottom keeps animating */
	float bx = 0.5f + 0.4f * sinf(t * 1.3f), by = 0.5f + 0.4f * cosf(t * 0.9f), r = 0.05f;
	GLfloat sq[] = { bx - r, by - r, bx + r, by - r, bx - r, by + r, bx + r, by + r };
	glColor4f(0.3f, 0.9f, 1, 1);
	glVertexPointer(2, GL_FLOAT, 0, sq);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

	/* (touch dots are drawn by draw_dots, from a copy the caller took) */

	/* bottom FPS and touch count, in a y-up space */
	glMatrixMode(GL_PROJECTION);
	glLoadIdentity();
	float a = (float)w / (float)(h ? h : 1);
	glOrthof(-a, a, -1, 1, -1, 1);
	glMatrixMode(GL_MODELVIEW);
	char buf[32];
	snprintf(buf, sizeof buf, "%.1f", fps);
	glLineWidth(4);
	glColor4f(0.6f, 1, 0.6f, 1);
	draw_text(buf, -a + 0.06f, 0.94f, 0.08f);
	snprintf(buf, sizeof buf, "%d", touches);
	glColor4f(1, 0.6f, 0.2f, 1);
	draw_text(buf, a - 0.5f, 0.94f, 0.08f);
	(void)now;
	glColor4f(1, 1, 1, 1);
}

static void draw_dots(const float *xy, const float *alpha, int n)
{
	glMatrixMode(GL_PROJECTION);
	glLoadIdentity();
	glOrthof(0, 1, 1, 0, -1, 1);
	glMatrixMode(GL_MODELVIEW);
	glLoadIdentity();
	glPointSize(28);
	for (int i = 0; i < n; i++) {
		glColor4f(1, 0.85f, 0.2f, alpha[i]);
		glVertexPointer(2, GL_FLOAT, 0, xy + 2 * i);
		glDrawArrays(GL_POINTS, 0, 1);
	}
	glColor4f(1, 1, 1, 1);
}

/* Draws the bottom screen if it has a window. Returns 1 if a frame was swapped. */
static int bottom_frame(EGLContext ctx, float t, float fps)
{
	int swapped = 0;
	pthread_mutex_lock(&g_lock);
	if (!g_bwin || g_dpy == EGL_NO_DISPLAY)
		goto out;
	EGLSurface top_draw = eglGetCurrentSurface(EGL_DRAW), top_read = eglGetCurrentSurface(EGL_READ);
	if (top_draw == EGL_NO_SURFACE)
		goto out;   /* SDL has no surface right now (backgrounded); skip */
	if (g_bsurf == EGL_NO_SURFACE) {
		if (g_bfailgen == g_bgen)
			goto out;
		g_bsurf = eglCreateWindowSurface(g_dpy, g_cfg, g_bwin, NULL);
		if (g_bsurf == EGL_NO_SURFACE) {
			LOGE("BOTTOM eglCreateWindowSurface failed 0x%x (gen %d)", eglGetError(), g_bgen);
			g_bfailgen = g_bgen;
			goto out;
		}
		g_bsurf_fresh = 1;
		g_bsurfaces_made++;
	}
	if (!eglMakeCurrent(g_dpy, g_bsurf, g_bsurf, ctx)) {
		LOGE("BOTTOM eglMakeCurrent failed 0x%x", eglGetError());
		eglMakeCurrent(g_dpy, top_draw, top_read, ctx);
		eglDestroySurface(g_dpy, g_bsurf);
		g_bsurf = EGL_NO_SURFACE;
		g_bfailgen = g_bgen;
		goto out;
	}
	EGLint w = 0, h = 0;
	eglQuerySurface(g_dpy, g_bsurf, EGL_WIDTH, &w);
	eglQuerySurface(g_dpy, g_bsurf, EGL_HEIGHT, &h);
	if (g_bsurf_fresh) {
		g_bsurf_fresh = 0;
		eglSwapInterval(g_dpy, 0);   /* per-surface: do not let the bottom's vsync throttle the top */
		LOGI("BOTTOM EGLSurface #%d created %dx%d on the shared context", g_bsurfaces_made, w, h);
	}

	/* copy the dots out while we hold the lock */
	float xy[MAX_DOTS * 2], al[MAX_DOTS];
	int nd = 0, touches = g_touches;
	Uint32 now = SDL_GetTicks();
	for (int i = 0; i < MAX_DOTS; i++) {
		Uint32 age = now - g_dots[i].at;
		if (g_dots[i].at && age < 2000) {
			xy[2 * nd] = g_dots[i].x;
			xy[2 * nd + 1] = g_dots[i].y;
			al[nd++] = 1.0f - age / 2000.0f;
		}
	}

	draw_bottom_scene(w, h, t, fps, touches, now);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	draw_dots(xy, al, nd);
	glDisable(GL_BLEND);

	if (eglSwapBuffers(g_dpy, g_bsurf)) {
		swapped = 1;
	} else {
		EGLint err = eglGetError();
		LOGE("BOTTOM eglSwapBuffers failed 0x%x", err);
		eglMakeCurrent(g_dpy, top_draw, top_read, ctx);
		eglDestroySurface(g_dpy, g_bsurf);
		g_bsurf = EGL_NO_SURFACE;
		g_bsurfaces_lost++;
		goto out;   /* recreated next frame if the window is still there */
	}
	if (!eglMakeCurrent(g_dpy, top_draw, top_read, ctx))
		LOGE("BOTTOM could not give the context back to SDL: 0x%x", eglGetError());
out:
	pthread_mutex_unlock(&g_lock);
	return swapped;
}

static void log_egl(EGLDisplay d, EGLContext c)
{
	EGLint id = 0, ver = 0, r, g, b, a, depth, stype, rtype;
	eglQueryContext(d, c, EGL_CONFIG_ID, &id);
	eglQueryContext(d, c, EGL_CONTEXT_CLIENT_VERSION, &ver);
	eglGetConfigAttrib(d, g_cfg, EGL_RED_SIZE, &r);
	eglGetConfigAttrib(d, g_cfg, EGL_GREEN_SIZE, &g);
	eglGetConfigAttrib(d, g_cfg, EGL_BLUE_SIZE, &b);
	eglGetConfigAttrib(d, g_cfg, EGL_ALPHA_SIZE, &a);
	eglGetConfigAttrib(d, g_cfg, EGL_DEPTH_SIZE, &depth);
	eglGetConfigAttrib(d, g_cfg, EGL_SURFACE_TYPE, &stype);
	eglGetConfigAttrib(d, g_cfg, EGL_RENDERABLE_TYPE, &rtype);
	LOGI("EGL vendor=%s version=%s", eglQueryString(d, EGL_VENDOR), eglQueryString(d, EGL_VERSION));
	LOGI("EGL context client version %d, config id %d: RGBA %d%d%d%d depth %d surface 0x%x renderable 0x%x",
	     ver, id, r, g, b, a, depth, stype, rtype);
	LOGI("GL vendor=%s renderer=%s version=%s", glGetString(GL_VENDOR), glGetString(GL_RENDERER), glGetString(GL_VERSION));
}

int main(int argc, char *argv[])
{
	SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK | SDL_INIT_EVENTS) != 0) {
		LOGE("SDL_Init: %s", SDL_GetError());
		return 1;
	}
	SDL_version v;
	SDL_GetVersion(&v);
	LOGI("SDL %d.%d.%d, %d video display(s) seen by SDL", v.major, v.minor, v.patch, SDL_GetNumVideoDisplays());
	for (int i = 0; i < SDL_GetNumVideoDisplays(); i++) {
		SDL_DisplayMode m;
		if (SDL_GetDesktopDisplayMode(i, &m) == 0)
			LOGI("SDL display %d \"%s\": %dx%d@%d", i, SDL_GetDisplayName(i), m.w, m.h, m.refresh_rate);
	}

	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 1);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
	SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
	SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 16);

	SDL_Window *win = SDL_CreateWindow("D2DS probe", 0, 0, 0, 0, SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN_DESKTOP);
	if (!win) {
		LOGE("SDL_CreateWindow: %s", SDL_GetError());
		return 1;
	}
	SDL_GLContext glc = SDL_GL_CreateContext(win);
	if (!glc) {
		LOGE("SDL_GL_CreateContext: %s", SDL_GetError());
		return 1;
	}
	if (SDL_GL_SetSwapInterval(1) != 0)
		LOGW("SDL_GL_SetSwapInterval(1): %s", SDL_GetError());

	EGLDisplay dpy = eglGetCurrentDisplay();
	EGLContext ctx = eglGetCurrentContext();
	EGLint cfgid = 0, ncfg = 0;
	eglQueryContext(dpy, ctx, EGL_CONFIG_ID, &cfgid);
	const EGLint want[] = { EGL_CONFIG_ID, cfgid, EGL_NONE };
	EGLConfig cfg;
	if (!eglChooseConfig(dpy, want, &cfg, 1, &ncfg) || ncfg < 1) {
		LOGE("could not get SDL's EGLConfig (id %d): 0x%x; bottom screen disabled", cfgid, eglGetError());
	} else {
		pthread_mutex_lock(&g_lock);
		g_cfg = cfg;
		g_dpy = dpy;
		pthread_mutex_unlock(&g_lock);
	}
	log_egl(dpy, ctx);

	int tw, th;
	SDL_GL_GetDrawableSize(win, &tw, &th);
	LOGI("TOP drawable %dx%d", tw, th);

	Uint32 start = SDL_GetTicks(), last_stat = start, fps_t0 = start;
	double next_bottom = start;
	int frames = 0, bframes = 0, bframes_total = 0, pad_events = 0, running = 1;
	float fps = 0, bfps = 0;
	Uint32 bfps_t0 = start;

	while (running) {
		SDL_Event e;
		while (SDL_PollEvent(&e)) {
			switch (e.type) {
			case SDL_QUIT:
				LOGI("SDL_QUIT");
				running = 0;
				break;
			case SDL_WINDOWEVENT:
				switch (e.window.event) {
				case SDL_WINDOWEVENT_FOCUS_GAINED: LOGI("TOP window focus gained"); break;
				case SDL_WINDOWEVENT_FOCUS_LOST: LOGI("TOP window focus lost"); break;
				case SDL_WINDOWEVENT_SIZE_CHANGED:
					SDL_GL_GetDrawableSize(win, &tw, &th);
					LOGI("TOP size changed: drawable %dx%d", tw, th);
					break;
				case SDL_WINDOWEVENT_SHOWN: LOGI("TOP shown"); break;
				case SDL_WINDOWEVENT_HIDDEN: LOGI("TOP hidden"); break;
				}
				break;
			case SDL_APP_WILLENTERBACKGROUND: LOGI("APP will enter background"); break;
			case SDL_APP_DIDENTERFOREGROUND: LOGI("APP did enter foreground"); break;
			case SDL_CONTROLLERDEVICEADDED: {
				SDL_GameController *gc = SDL_GameControllerOpen(e.cdevice.which);
				LOGI("PAD controller added: %s", gc ? SDL_GameControllerName(gc) : SDL_GetError());
				break;
			}
			case SDL_CONTROLLERDEVICEREMOVED: LOGI("PAD controller removed"); break;
			case SDL_JOYDEVICEADDED: LOGI("PAD joystick added: %s", SDL_JoystickNameForIndex(e.jdevice.which)); break;
			case SDL_CONTROLLERBUTTONDOWN:
				pad_events++;
				LOGI("PAD SDL button %s down, top has input focus: %s",
				     SDL_GameControllerGetStringForButton(e.cbutton.button),
				     (SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS) ? "yes" : "NO");
				break;
			case SDL_CONTROLLERAXISMOTION:
				pad_events++;
				break;
			case SDL_KEYDOWN:
				LOGI("TOP key %s", SDL_GetScancodeName(e.key.keysym.scancode));
				break;
			case SDL_FINGERDOWN:
				LOGI("TOP touch at %.3f,%.3f", e.tfinger.x, e.tfinger.y);
				break;
			}
		}

		Uint32 now = SDL_GetTicks();
		float t = (now - start) / 1000.0f;
		draw_top(tw, th, t, fps);
		SDL_GL_SwapWindow(win);
		frames++;

		if (now >= next_bottom) {
			if (bottom_frame(ctx, t, bfps)) {
				bframes++;
				bframes_total++;
			}
			next_bottom += 1000.0 / 30.0;
			if (now > next_bottom + 100)
				next_bottom = now;   /* fell behind (pause etc.): resync, no burst */
		}

		if (now - fps_t0 >= 1000) {
			fps = frames * 1000.0f / (now - fps_t0);
			frames = 0;
			fps_t0 = now;
		}
		if (now - bfps_t0 >= 1000) {
			bfps = bframes * 1000.0f / (now - bfps_t0);
			bframes = 0;
			bfps_t0 = now;
		}
		if (now - last_stat >= 5000) {
			last_stat = now;
			pthread_mutex_lock(&g_lock);
			int has_win = g_bwin != NULL, has_surf = g_bsurf != EGL_NO_SURFACE, made = g_bsurfaces_made,
			    lost = g_bsurfaces_lost, touches = g_touches;
			pthread_mutex_unlock(&g_lock);
			LOGI("STAT t=%.0fs top_fps=%.1f (%dx%d) bottom_fps=%.1f bottom_frames=%d bottom_window=%d bottom_surface=%d made=%d lost=%d touches=%d pad_events=%d top_focus=%d",
			     t, fps, tw, th, bfps, bframes_total, has_win, has_surf, made, lost, touches, pad_events,
			     (SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS) ? 1 : 0);
		}
	}

	pthread_mutex_lock(&g_lock);
	bottom_drop_locked("exit");
	pthread_mutex_unlock(&g_lock);
	SDL_GL_DeleteContext(glc);
	SDL_DestroyWindow(win);
	SDL_Quit();
	return 0;
}
