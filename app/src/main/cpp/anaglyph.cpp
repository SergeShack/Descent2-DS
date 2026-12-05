/*
 * Descent2-DS red/cyan anaglyph 3D, Dubois with white comfort.
 *
 * The engine draws with OpenGL ES 1.1, which has no shaders. While the
 * anaglyph is on, the top screen is drawn into two textures of its size
 * instead (GL_OES_framebuffer_object): the left eye's 3D view into L, the
 * right eye's 3D view and everything else of the frame (cockpit, HUD, menus)
 * into R. Before the swap, a second context (OpenGL ES 3, or 2) on the same
 * display and surface samples both textures through EGLImages and draws the
 * screen in one pass:
 *
 *   L, R (sRGB) -> linear, * exposure, clamp -> saturation -> Dubois red/cyan
 *   matrix -> white comfort (per-channel gain, hard and soft limit) -> sRGB
 *
 * with the values of the reference preset (d2ds.cfg Anaglyph* keys).
 *
 * Everything drawn after the 3D view is in R only; L is used where R's alpha
 * is below 1 inside the rectangle of the 3D view. Before the frame R's alpha
 * is set to 1, after the two eyes it is set to 0 in that rectangle, and the
 * cockpit, HUD, etc. write alpha 1 where they cover it, so they are the
 * same picture for both eyes and go through the same colour pipeline. Each
 * eye takes that layer shifted sideways by the cockpit depth (d2ds.cfg
 * AnaglyphCockpitDepth), which puts it in front of the screen; in frames
 * with a menu (d2ds_stereo_menu_frame()) it is not shifted.
 *
 * On the bottom screen only the map goes through the eye buffers: the status
 * bar and buttons are drawn to the window as usual, in their own colours, and
 * at the swap the composite pass draws over the map's rectangle only.
 *
 * No DXX dependencies: the engine calls d2ds_stereo_eye() and
 * d2ds_stereo_eyes_done() around its two eye passes (patches 0019, 0020),
 * second_screen_draw.cpp calls d2ds_stereo_begin() at the start of each
 * screen's frame, and gr.cpp / second_screen_bridge.cpp call
 * d2ds_stereo_present() instead of eglSwapBuffers().
 */
#include "anaglyph.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <android/log.h>
#include <algorithm>
#include <cstdint>
#include <string>

#define TAG "D2DS"
#define LOG(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

/* d2ds.cfg (gyro.cpp) */
bool d2ds_anaglyph();
void d2ds_anaglyph_params(float *exposure, float *saturation, float *red_gain, float *cyan_gain, float *shoulder, float *white_red, float *white_cyan);
bool d2ds_anaglyph_swap_eyes();
float d2ds_anaglyph_cockpit_shift();

namespace {

/* GL_OES_framebuffer_object, for the OpenGL ES 1.1 context. The enum values
 * are those of OpenGL ES 2. */
using gen_fn = void (GL_APIENTRYP)(GLsizei, GLuint *);
using bind_fn = void (GL_APIENTRYP)(GLenum, GLuint);
using fbtex_fn = void (GL_APIENTRYP)(GLenum, GLenum, GLenum, GLuint, GLint);
using status_fn = GLenum (GL_APIENTRYP)(GLenum);
using rbstorage_fn = void (GL_APIENTRYP)(GLenum, GLenum, GLsizei, GLsizei);
using fbrb_fn = void (GL_APIENTRYP)(GLenum, GLenum, GLenum, GLuint);
gen_fn oesGenFramebuffers, oesGenRenderbuffers;
bind_fn oesBindFramebuffer, oesBindRenderbuffer;
fbtex_fn oesFramebufferTexture2D;
status_fn oesCheckFramebufferStatus;
rbstorage_fn oesRenderbufferStorage;
fbrb_fn oesFramebufferRenderbuffer;
using discard_fn = void (GL_APIENTRYP)(GLenum, GLsizei, const GLenum *);
discard_fn oesDiscardFramebuffer;	/* GL_EXT_discard_framebuffer, may be missing */
discard_fn glInvalidateFramebuffer_;	/* OpenGL ES 3, for the composite context */
PFNEGLCREATEIMAGEKHRPROC eglCreateImage_;
PFNEGLDESTROYIMAGEKHRPROC eglDestroyImage_;
PFNGLEGLIMAGETARGETTEXTURE2DOESPROC glEGLImageTargetTexture2D_;
PFNEGLCREATESYNCKHRPROC eglCreateSync_;
PFNEGLDESTROYSYNCKHRPROC eglDestroySync_;
PFNEGLWAITSYNCKHRPROC eglWaitSync_;
PFNEGLCLIENTWAITSYNCKHRPROC eglClientWaitSync_;

EGLDisplay g_dpy = EGL_NO_DISPLAY;
EGLContext g_ctx1 = EGL_NO_CONTEXT;	/* SDL's, OpenGL ES 1.1 */
EGLContext g_ctx3 = EGL_NO_CONTEXT;	/* ours, for the composite pass */
bool g_failed;	/* for this g_ctx1: no anaglyph */
bool g_es3_ready;
bool g_es3;	/* the composite context is OpenGL ES 3 */
GLuint g_prog, g_vbo;
GLuint g_progs[2];	/* the variants of the program, see use_program() */

/* The Dubois red/cyan matrices (rows: output red, green, blue; columns:
 * input red, green, blue, linear light). */
constexpr float dubois_left[3][3]{{0.4561f, 0.5005f, 0.1764f}, {-0.0401f, -0.0378f, -0.0158f}, {-0.0152f, -0.0206f, -0.0055f}};
constexpr float dubois_right[3][3]{{-0.0435f, -0.0879f, -0.0016f}, {0.3785f, 0.7336f, -0.0185f}, {-0.0722f, -0.1130f, 1.2264f}};

/* A Dubois matrix with the saturation before it folded in (saturation is
 * linear: mix(luminance, colour, s)), column-major for glUniformMatrix3fv:
 * the pass costs the same at any saturation. */
struct mat3 { float m[9]; };
mat3 dubois(const float (&d)[3][3], const float s)
{
	constexpr float lum[3]{0.2126f, 0.7152f, 0.0722f};
	mat3 out;
	for (int row = 0; row < 3; row++)
		for (int col = 0; col < 3; col++) {
			float v = 0;
			for (int k = 0; k < 3; k++)
				v += d[row][k] * ((1 - s) * lum[col] + (k == col ? s : 0));
			out.m[col * 3 + row] = v;
		}
	return out;
}
GLint u_stereo, u_flat, u_shift, u_rect, u_exposure, u_dubois_l, u_dubois_r, u_gain, u_cap, u_knee, u_shoulder, u_size;
bool g_logged_sync;

struct target {
	int w = 0, h = 0;
	GLuint tex[2]{}, fb[2]{}, depth = 0;	/* ES1 names */
	EGLImageKHR img[2]{EGL_NO_IMAGE_KHR, EGL_NO_IMAGE_KHR};
	GLuint tex3[2]{};	/* ES3 names of the same images */
	bool inline_pass = false;	/* only the 3D view goes through the eye buffers */
	bool active = false;	/* this frame is drawn into fb[] */
	bool stereo = false;	/* and has a 3D view in two eyes */
	int rect[4]{};	/* union of the 3D views, GL window coordinates: x0 y0 x1 y1 */
};
target g_t[2];
int g_cur = -1;	/* the target being drawn */
bool g_menu_frame;	/* a menu is drawn this frame: the cockpit stays flat */

const char *const vs_src =
	"attribute vec2 a;\n"
	"void main() { gl_Position = vec4(a, 0.0, 1.0); }\n";

/* As the reference (Stereo Lab v5, Dubois White Comfort 2026-12-03), with
 * the flat layer (cockpit, HUD: R's alpha 1) taken from R for both eyes,
 * each eye's copy shifted by shift pixels (the cockpit's depth: positive is
 * in front of the screen). Where the right eye's shifted layer uncovers a
 * part of the view that R's own layer hides, the left eye's view fills it:
 * a strip as wide as the shift along the cockpit's inner edges, too narrow
 * to see. At the screen's edges the layer repeats its edge pixels. */
const char *const fs_src =
	"precision mediump float;\n"
	"uniform sampler2D L, R;\n"
	"uniform float stereo, flat_layer, shift, exposure, shoulder;\n"
	"uniform vec4 rect;\n"
	"uniform vec3 gain, cap, knee;\n"
	"uniform mat3 dubois_l, dubois_r;\n"
	"uniform vec2 size;\n"
	/* the sRGB curves as polynomials, close to the exact ones at 8 bits;
	 * pow() makes this pass much slower on the Adreno 610 */
	"vec3 lin(vec3 c) { return c * (c * (c * 0.305306011 + 0.682171111) + 0.012522878); }\n"
	"vec3 srgb(vec3 c) { vec3 s1 = sqrt(c), s2 = sqrt(s1), s3 = sqrt(s2); return max(0.585122381 * s1 + 0.783140355 * s2 - 0.368262736 * s3, 0.0); }\n"
	"void main() {\n"
	"	vec2 p = gl_FragCoord.xy;\n"
	"	vec2 uv = p / size;\n"
	"	vec4 r = texture2D(R, uv);\n"
	"	float inside = stereo * step(rect.x, p.x) * step(p.x, rect.z) * step(rect.y, p.y) * step(p.y, rect.w);\n"
	"	vec3 lv = texture2D(L, uv).rgb;\n"
	"#ifdef COCKPIT_DEPTH\n"
	"	vec4 ol = texture2D(R, (p - vec2(shift, 0.0)) / size);\n"
	"	vec4 orr = texture2D(R, (p + vec2(shift, 0.0)) / size);\n"
	"	float gap = inside * step(0.5, r.a * flat_layer) * (1.0 - step(0.5, orr.a * flat_layer));\n"
	"	vec3 l = mix(mix(r.rgb, lv, inside), ol.rgb, ol.a * flat_layer);\n"
	"	vec3 rr = mix(mix(r.rgb, lv, gap), orr.rgb, orr.a * flat_layer);\n"
	"#else\n"
	"	vec3 l = mix(r.rgb, lv, inside * (1.0 - r.a * flat_layer));\n"
	"	vec3 rr = r.rgb;\n"
	"#endif\n"
	"	vec3 c = dubois_l * min(lin(l) * exposure, 1.0) + dubois_r * min(lin(rr) * exposure, 1.0);\n"
	"	c = clamp(c, 0.0, 1.0);\n"
	"	vec3 hard = min(c * gain, cap);\n"
	"	vec3 soft = c * gain / (1.0 + knee * c);\n"
	"	gl_FragColor = vec4(srgb(clamp(mix(hard, soft, shoulder), 0.0, 1.0)), 1.0);\n"
	"}\n";

template <typename T>
bool proc(T &f, const char *name)
{
	f = reinterpret_cast<T>(eglGetProcAddress(name));
	if (!f)
		LOG("anaglyph: no %s", name);
	return f != nullptr;
}

bool has_ext(const char *list, const char *e)
{
	if (!list)
		return false;
	const size_t n = __builtin_strlen(e);
	for (const char *p = list; (p = __builtin_strstr(p, e)); p += n)
		if ((p == list || p[-1] == ' ') && (p[n] == ' ' || p[n] == 0))
			return true;
	return false;
}

/* Once per SDL context: the second context and the entry points. */
bool init()
{
	const EGLContext ctx = eglGetCurrentContext();
	if (ctx == g_ctx1)
		return !g_failed;
	if (g_ctx1 != EGL_NO_CONTEXT)
		LOG("anaglyph: the GL context changed, starting again");
	for (auto &t : g_t)
		t = target{};	/* the old context's objects went with it */
	g_ctx1 = ctx;
	g_failed = true;
	g_es3_ready = false;
	for (auto &p : g_progs)
		p = 0;	/* the composite context is made again below */
	g_cur = -1;
	g_dpy = eglGetCurrentDisplay();
	if (ctx == EGL_NO_CONTEXT || g_dpy == EGL_NO_DISPLAY)
		return false;
	const char *const ext = reinterpret_cast<const char *>(glGetString(GL_EXTENSIONS));
	if (!has_ext(ext, "GL_OES_framebuffer_object") || !has_ext(ext, "GL_OES_EGL_image")) {
		LOG("anaglyph: GL_OES_framebuffer_object or GL_OES_EGL_image missing");
		return false;
	}
	if (!proc(oesGenFramebuffers, "glGenFramebuffersOES") || !proc(oesGenRenderbuffers, "glGenRenderbuffersOES") ||
	    !proc(oesBindFramebuffer, "glBindFramebufferOES") || !proc(oesBindRenderbuffer, "glBindRenderbufferOES") ||
	    !proc(oesFramebufferTexture2D, "glFramebufferTexture2DOES") || !proc(oesCheckFramebufferStatus, "glCheckFramebufferStatusOES") ||
	    !proc(oesRenderbufferStorage, "glRenderbufferStorageOES") || !proc(oesFramebufferRenderbuffer, "glFramebufferRenderbufferOES") ||
	    !proc(eglCreateImage_, "eglCreateImageKHR") || !proc(eglDestroyImage_, "eglDestroyImageKHR") ||
	    !proc(glEGLImageTargetTexture2D_, "glEGLImageTargetTexture2DOES") ||
	    !proc(eglCreateSync_, "eglCreateSyncKHR") || !proc(eglDestroySync_, "eglDestroySyncKHR") ||
	    !proc(eglClientWaitSync_, "eglClientWaitSyncKHR"))
		return false;
	eglWaitSync_ = reinterpret_cast<PFNEGLWAITSYNCKHRPROC>(eglGetProcAddress("eglWaitSyncKHR"));
	oesDiscardFramebuffer = has_ext(ext, "GL_EXT_discard_framebuffer") ? reinterpret_cast<discard_fn>(eglGetProcAddress("glDiscardFramebufferEXT")) : nullptr;
	EGLint config_id = 0;
	eglQueryContext(g_dpy, ctx, EGL_CONFIG_ID, &config_id);
	const EGLint want[] = {EGL_CONFIG_ID, config_id, EGL_NONE};
	EGLConfig cfg;
	EGLint n = 0;
	if (!eglChooseConfig(g_dpy, want, &cfg, 1, &n) || n != 1) {
		LOG("anaglyph: config %d not found", config_id);
		return false;
	}
	EGLint renderable = 0;
	eglGetConfigAttrib(g_dpy, cfg, EGL_RENDERABLE_TYPE, &renderable);
	if (!(renderable & EGL_OPENGL_ES2_BIT)) {
		LOG("anaglyph: config %d is not for OpenGL ES 2 (0x%x)", config_id, renderable);
		return false;
	}
	if (g_ctx3 != EGL_NO_CONTEXT)
		eglDestroyContext(g_dpy, g_ctx3);
	const EGLint es3[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE}, es2[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
	g_ctx3 = eglCreateContext(g_dpy, cfg, EGL_NO_CONTEXT, es3);
	g_es3 = g_ctx3 != EGL_NO_CONTEXT;
	glInvalidateFramebuffer_ = g_es3 ? reinterpret_cast<discard_fn>(eglGetProcAddress("glInvalidateFramebuffer")) : nullptr;
	if (g_ctx3 == EGL_NO_CONTEXT)
		g_ctx3 = eglCreateContext(g_dpy, cfg, EGL_NO_CONTEXT, es2);
	if (g_ctx3 == EGL_NO_CONTEXT) {
		LOG("anaglyph: eglCreateContext 0x%x", eglGetError());
		return false;
	}
	LOG("anaglyph: Dubois composite context ready (config %d)", config_id);
	g_failed = false;
	return true;
}

GLuint shader(GLenum type, const char *src)
{
	const GLuint s = glCreateShader(type);
	glShaderSource(s, 1, &src, nullptr);
	glCompileShader(s);
	GLint ok = 0;
	glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		char log[512];
		glGetShaderInfoLog(s, sizeof log, nullptr, log);
		LOG("anaglyph: shader: %s", log);
	}
	return s;
}

/* In the composite context: the program, in variants without the steps
 * that change nothing at their neutral values (cockpit depth
 * 0), each built once when first used. The top and bottom screens use
 * different ones within a frame. */
bool use_program(const bool cockpit_step)
{
	GLuint &prog = g_progs[cockpit_step];
	if (!prog) {
		prog = glCreateProgram();
		glAttachShader(prog, shader(GL_VERTEX_SHADER, vs_src));
		const std::string fs = std::string(cockpit_step ? "#define COCKPIT_DEPTH\n" : "") + fs_src;
		glAttachShader(prog, shader(GL_FRAGMENT_SHADER, fs.c_str()));
		glBindAttribLocation(prog, 0, "a");
		glLinkProgram(prog);
		GLint ok = 0;
		glGetProgramiv(prog, GL_LINK_STATUS, &ok);
		if (!ok) {
			LOG("anaglyph: the composite program does not link");
			glDeleteProgram(prog);
			prog = 0;
			return false;
		}
		glUseProgram(prog);
		glUniform1i(glGetUniformLocation(prog, "L"), 0);
		glUniform1i(glGetUniformLocation(prog, "R"), 1);
	}
	g_prog = prog;
	glUseProgram(g_prog);
	u_stereo = glGetUniformLocation(g_prog, "stereo");
	u_flat = glGetUniformLocation(g_prog, "flat_layer");
	u_shift = glGetUniformLocation(g_prog, "shift");
	u_rect = glGetUniformLocation(g_prog, "rect");
	u_exposure = glGetUniformLocation(g_prog, "exposure");
	u_dubois_l = glGetUniformLocation(g_prog, "dubois_l");
	u_dubois_r = glGetUniformLocation(g_prog, "dubois_r");
	u_gain = glGetUniformLocation(g_prog, "gain");
	u_cap = glGetUniformLocation(g_prog, "cap");
	u_knee = glGetUniformLocation(g_prog, "knee");
	u_size = glGetUniformLocation(g_prog, "size");
	u_shoulder = glGetUniformLocation(g_prog, "shoulder");
	return true;
}

/* In the composite context. */
bool init_es3()
{
	if (g_es3_ready)
		return true;
	if (!use_program(false))
		return false;
	static const GLfloat quad[] = {-1, -1, 1, -1, -1, 1, 1, 1};
	glGenBuffers(1, &g_vbo);
	glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
	glBufferData(GL_ARRAY_BUFFER, sizeof quad, quad, GL_STATIC_DRAW);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
	glDisable(GL_BLEND);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_CULL_FACE);
	g_es3_ready = true;
	return true;
}

void free_target(target &t)
{
	/* ES1 objects; the ES3 names are deleted in present() */
	glDeleteTextures(2, t.tex);
	for (auto &i : t.img)
		if (i != EGL_NO_IMAGE_KHR)
			eglDestroyImage_(g_dpy, i);
	using del_fn = void (GL_APIENTRYP)(GLsizei, const GLuint *);
	static del_fn del_fb = reinterpret_cast<del_fn>(eglGetProcAddress("glDeleteFramebuffersOES"));
	static del_fn del_rb = reinterpret_cast<del_fn>(eglGetProcAddress("glDeleteRenderbuffersOES"));
	if (del_fb)
		del_fb(2, t.fb);
	if (del_rb)
		del_rb(1, &t.depth);
	t = target{};
}

/* In the ES1 context: textures, framebuffers and images of this size. */
bool make_target(target &t, int w, int h)
{
	if (t.w == w && t.h == h && t.fb[0])
		return true;
	if (t.fb[0])
		free_target(t);
	t.w = w;
	t.h = h;
	glGenTextures(2, t.tex);
	oesGenFramebuffers(2, t.fb);
	oesGenRenderbuffers(1, &t.depth);
	oesBindRenderbuffer(GL_RENDERBUFFER, t.depth);
	oesRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, w, h);
	for (int i = 0; i < 2; i++) {
		glBindTexture(GL_TEXTURE_2D, t.tex[i]);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		oesBindFramebuffer(GL_FRAMEBUFFER, t.fb[i]);
		oesFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.tex[i], 0);
		oesFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, t.depth);
		const GLenum status = oesCheckFramebufferStatus(GL_FRAMEBUFFER);
		if (status != GL_FRAMEBUFFER_COMPLETE) {
			LOG("anaglyph: framebuffer %dx%d incomplete 0x%x", w, h, status);
			oesBindFramebuffer(GL_FRAMEBUFFER, 0);
			free_target(t);
			return false;
		}
		const EGLint attrs[] = {EGL_GL_TEXTURE_LEVEL_KHR, 0, EGL_IMAGE_PRESERVED_KHR, EGL_TRUE, EGL_NONE};
		t.img[i] = eglCreateImage_(g_dpy, g_ctx1, EGL_GL_TEXTURE_2D_KHR, reinterpret_cast<EGLClientBuffer>(uintptr_t{t.tex[i]}), attrs);
		if (t.img[i] == EGL_NO_IMAGE_KHR) {
			LOG("anaglyph: eglCreateImageKHR 0x%x", eglGetError());
			oesBindFramebuffer(GL_FRAMEBUFFER, 0);
			free_target(t);
			return false;
		}
	}
	glBindTexture(GL_TEXTURE_2D, 0);	/* DXX tracks its bound texture; it binds before use */
	LOG("anaglyph: %dx%d eye buffers", w, h);
	return true;
}

/* Clears the colour of a rectangle (GL window coordinates) of the bound
 * framebuffer, RGB to black if rgb, alpha to alpha; whole: all of it, with
 * the depth buffer. Leaves the engine's state as it was. */
void clear_rect(const int x, const int y, const int w, const int h, const GLboolean rgb, const GLfloat alpha, const bool whole = false)
{
	GLboolean mask[4], depth_mask, scissor = glIsEnabled(GL_SCISSOR_TEST);
	GLfloat cc[4];
	GLint box[4];
	glGetBooleanv(GL_COLOR_WRITEMASK, mask);
	glGetFloatv(GL_COLOR_CLEAR_VALUE, cc);
	glGetIntegerv(GL_SCISSOR_BOX, box);
	glGetBooleanv(GL_DEPTH_WRITEMASK, &depth_mask);
	if (whole) {
		glDisable(GL_SCISSOR_TEST);
		glDepthMask(GL_TRUE);
	}
	else {
		glEnable(GL_SCISSOR_TEST);
		glScissor(x, y, w, h);
	}
	glColorMask(rgb, rgb, rgb, GL_TRUE);
	glClearColor(0, 0, 0, alpha);
	glClear(whole ? GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT : GL_COLOR_BUFFER_BIT);
	glColorMask(mask[0], mask[1], mask[2], mask[3]);
	glClearColor(cc[0], cc[1], cc[2], cc[3]);
	glDepthMask(depth_mask);
	glScissor(box[0], box[1], box[2], box[3]);
	if (scissor)
		glEnable(GL_SCISSOR_TEST);
	else
		glDisable(GL_SCISSOR_TEST);
}

/* Binds fb (ES1). The depth buffer of the one bound before is not needed
 * any more (each 3D pass clears it): telling the GPU so spares writing it
 * out of its tiles. */
void bind(const GLuint fb)
{
	GLint bound = 0;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &bound);
	if (bound && oesDiscardFramebuffer) {
		static const GLenum depth = GL_DEPTH_ATTACHMENT;
		oesDiscardFramebuffer(GL_FRAMEBUFFER, 1, &depth);
	}
	oesBindFramebuffer(GL_FRAMEBUFFER, fb);
}

/* Inserts a fence in the current context's commands, to be waited for in
 * the other context. Without fences: glFinish. */
EGLSyncKHR fence()
{
	const EGLSyncKHR s = eglCreateSync_(g_dpy, EGL_SYNC_FENCE_KHR, nullptr);
	if (s == EGL_NO_SYNC_KHR) {
		if (!g_logged_sync) {
			g_logged_sync = true;
			LOG("anaglyph: no EGL fence in this context (0x%x), using glFinish", eglGetError());
		}
		glFinish();
	} else
		glFlush();
	return s;
}

void wait(const EGLSyncKHR s)
{
	if (s == EGL_NO_SYNC_KHR)
		return;
	if (!eglWaitSync_ || !eglWaitSync_(g_dpy, s, 0))
		eglClientWaitSync_(g_dpy, s, 0, 100000000 /* ns */);
	eglDestroySync_(g_dpy, s);
}

}

bool d2ds_stereo_begin(const int which, const int w, const int h)
{
	g_cur = -1;
	if (!d2ds_anaglyph() || which < 0 || which > 1 || w <= 0 || h <= 0 || !init())
		return false;
	target &t = g_t[which];
	if (!make_target(t, w, h)) {
		g_failed = true;
		return false;
	}
	t.stereo = false;
	g_cur = which;
	/* The bottom screen: only the map goes through the eye buffers, onto
	 * its rectangle of the screen before the swap; the status bar and
	 * buttons are drawn as usual. (A pass in the middle of the frame, with
	 * two context switches, made the GPU finish frames in pairs: 30 fps.) */
	t.inline_pass = which == 1;
	t.active = !t.inline_pass;	/* inline: once the view is drawn */
	if (t.inline_pass)
		return true;
	bind(t.fb[1]);
	/* A whole clear, so the GPU need not load the old picture into its
	 * tiles; the engine draws all of each frame. Alpha 1 = flat. */
	clear_rect(0, 0, w, h, GL_TRUE, 1, true);
	t.active = true;
	return true;
}

bool d2ds_stereo_eye(int eye, const int x, const int y, const int w, const int h)
{
	/* Swap eyes (Options > Graphics): each eye's view into the other's buffer */
	if (d2ds_anaglyph_swap_eyes())
		eye = !eye;
	if (g_cur < 0 || eye < 0 || eye > 1 || w <= 0 || h <= 0)
		return false;
	target &t = g_t[g_cur];
	bind(t.fb[eye]);
	/* L outside the view is never used: cleared whole, so it is not loaded
	 * into the tiles. R keeps what was drawn around the view, unless only
	 * the view is composited. */
	clear_rect(x, y, w, h, GL_TRUE, 0, eye == 0 || t.inline_pass);
	return true;
}

void d2ds_stereo_eyes_done(const int x, const int y, const int w, const int h)
{
	if (g_cur < 0)
		return;
	target &t = g_t[g_cur];
	if (t.inline_pass) {
		/* the rest of the frame goes to the screen; the view is drawn into
		 * it from the eye buffers before the swap */
		bind(0);
		t.stereo = true;
		t.active = true;
		t.rect[0] = x, t.rect[1] = y, t.rect[2] = x + w, t.rect[3] = y + h;
		return;
	}
	bind(t.fb[1]);
	clear_rect(x, y, w, h, GL_FALSE, 0);	/* R's alpha: 0 = this eye's own 3D view */
	if (!t.stereo) {
		t.stereo = true;
		t.rect[0] = x, t.rect[1] = y, t.rect[2] = x + w, t.rect[3] = y + h;
	} else {
		t.rect[0] = std::min(t.rect[0], x), t.rect[1] = std::min(t.rect[1], y);
		t.rect[2] = std::max(t.rect[2], x + w), t.rect[3] = std::max(t.rect[3], y + h);
	}
}

void d2ds_stereo_menu_frame()
{
	g_menu_frame = true;
}

float d2ds_stereo_line_width(const float w)
{
	GLfloat old{1}, range[2]{1, 1};
	glGetFloatv(GL_LINE_WIDTH, &old);
	glGetFloatv(GL_ALIASED_LINE_WIDTH_RANGE, range);
	static bool logged;
	if (!logged) {
		logged = true;
		LOG("anaglyph: line widths %.1f-%.1f, map lines %.1f", range[0], range[1], w);
	}
	glLineWidth(std::min(std::max(w, range[0]), range[1]));
	return old;
}

namespace {

/* From the ES1 context with surf current: draws the eye buffers of t onto
 * surf with the composite context; whole: all of surf, else only t.rect.
 * swap: then swaps surf. Gives the ES1 context back with back_draw /
 * back_read. */
bool composite(target &t, const EGLSurface surf, const bool whole, const bool swap, const EGLSurface back_draw, const EGLSurface back_read)
{
	bind(0);
	const EGLSyncKHR drawn = fence();
	if (!eglMakeCurrent(g_dpy, surf, surf, g_ctx3)) {
		LOG("anaglyph: eglMakeCurrent (composite) 0x%x", eglGetError());
		g_failed = true;
		wait(drawn);
		eglMakeCurrent(g_dpy, back_draw, back_read, g_ctx1);
		return false;
	}
	wait(drawn);
	bool ok = false;
	if (init_es3()) {
		for (int i = 0; i < 2; i++)
			if (!t.tex3[i]) {
				glGenTextures(1, &t.tex3[i]);
				glBindTexture(GL_TEXTURE_2D, t.tex3[i]);
				glEGLImageTargetTexture2D_(GL_TEXTURE_2D, t.img[i]);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			}
		float exposure, saturation, red_gain, cyan_gain, shoulder, white_red, white_cyan;
		d2ds_anaglyph_params(&exposure, &saturation, &red_gain, &cyan_gain, &shoulder, &white_red, &white_cyan);
		/* the cockpit's depth, per eye, in pixels of a 1920 wide screen;
		 * the swapped eyes swap its direction too */
		float shift = 0;
		if (whole && t.stereo && !g_menu_frame)
			shift = d2ds_anaglyph_cockpit_shift() * float(t.w) / 1920 * (d2ds_anaglyph_swap_eyes() ? -1 : 1);
		use_program(shift != 0);
		glUniform1f(u_stereo, t.stereo ? 1.0f : 0.0f);
		glUniform1f(u_flat, whole ? 1.0f : 0.0f);
		glUniform1f(u_shift, shift);
		glUniform4f(u_rect, t.rect[0], t.rect[1], t.rect[2], t.rect[3]);
		glUniform1f(u_exposure, exposure);
		glUniformMatrix3fv(u_dubois_l, 1, GL_FALSE, dubois(dubois_left, saturation).m);
		glUniformMatrix3fv(u_dubois_r, 1, GL_FALSE, dubois(dubois_right, saturation).m);
		glUniform3f(u_gain, red_gain, cyan_gain, cyan_gain);
		glUniform3f(u_cap, white_red, white_cyan, white_cyan);
		/* the soft curve's knee, max(gain / cap - 1, 0), once per frame */
		const float knee_red = std::max(red_gain / white_red - 1, 0.0f), knee_cyan = std::max(cyan_gain / white_cyan - 1, 0.0f);
		glUniform3f(u_knee, knee_red, knee_cyan, knee_cyan);
		glUniform1f(u_shoulder, shoulder);
		glUniform2f(u_size, float(t.w), float(t.h));
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, t.tex3[0]);
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, t.tex3[1]);
		glViewport(0, 0, t.w, t.h);
		if (whole) {
			glDisable(GL_SCISSOR_TEST);
			if (glInvalidateFramebuffer_) {
				/* the pass covers the whole surface: its old contents need
				 * not be loaded into the tiles */
				static const GLenum all[] = {0x1800 /* GL_COLOR */, 0x1801 /* GL_DEPTH */, 0x1802 /* GL_STENCIL */};
				glInvalidateFramebuffer_(GL_FRAMEBUFFER, 3, all);
			}
		} else {
			glEnable(GL_SCISSOR_TEST);
			glScissor(t.rect[0], t.rect[1], t.rect[2] - t.rect[0], t.rect[3] - t.rect[1]);
		}
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		ok = true;
		if (swap) {
			ok = eglSwapBuffers(g_dpy, surf);
			if (!ok)
				LOG("anaglyph: eglSwapBuffers 0x%x", eglGetError());
		}
	}
	/* the ES1 context draws into the textures this pass reads next */
	const EGLSyncKHR read = fence();
	if (!eglMakeCurrent(g_dpy, back_draw, back_read, g_ctx1))
		LOG("anaglyph: could not give the context back: 0x%x", eglGetError());
	wait(read);
	return ok;
}

}

bool d2ds_stereo_present(const int which, const EGLSurface surf, const EGLSurface back_draw, const EGLSurface back_read)
{
	if (which < 0 || which > 1)
		return false;
	target &t = g_t[which];
	if (!t.active)
		return false;
	t.active = false;
	if (g_cur == which)
		g_cur = -1;
	const bool done = composite(t, surf, !t.inline_pass, true, back_draw, back_read);
	if (which == 0)
		g_menu_frame = false;
	return done;
}

bool d2ds_stereo_present_current(const int which)
{
	const EGLSurface draw = eglGetCurrentSurface(EGL_DRAW), read = eglGetCurrentSurface(EGL_READ);
	if (draw == EGL_NO_SURFACE)
		return false;
	return d2ds_stereo_present(which, draw, draw, read);
}

bool d2ds_stereo_begin_current(const int which)
{
	const EGLSurface draw = eglGetCurrentSurface(EGL_DRAW);
	EGLint w = 0, h = 0;
	if (draw == EGL_NO_SURFACE || !eglQuerySurface(eglGetCurrentDisplay(), draw, EGL_WIDTH, &w) || !eglQuerySurface(eglGetCurrentDisplay(), draw, EGL_HEIGHT, &h))
		return false;
	return d2ds_stereo_begin(which, w, h);
}
