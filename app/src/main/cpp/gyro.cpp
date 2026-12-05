/*
 * Descent2-DS gyro aiming.
 *
 * The Duo Lite's gyroscope (QST QMI8658, up to 400 Hz) read through SDL's
 * sensor API (not a joystick, so no drift into the stick axes). Turning the
 * handheld adds heading, tilting it towards/away adds pitch, on top of the
 * sticks: kconfig_end_loop() calls d2ds_gyro_apply() once per frame, before
 * the controls are clamped (patch 0012).
 *
 * On by default; R3 (right stick click) toggles it, with a HUD message. Bias is calibrated
 * automatically while the device is still; small motions under the dead zone
 * are ignored; rates are smoothed lightly.
 *
 * Settings in <user>/d2ds.cfg (DXX rewrites descent.cfg and drops unknown keys):
 *   GyroEnabled=0|1        state at start (R3 toggles at run time)
 *   GyroSensitivity=130    percent; 100 = turning the handheld at 180 deg/s
 *                          gives the ship's full turn rate
 *   GyroYawAxis=1          sensor axis for heading: 1=x 2=y 3=z, minus = inverted
 *   GyroPitchAxis=2        sensor axis for pitch, same notation
 *   GyroDeadzone=12        milli-rad/s, after bias removal
 *   GyroInvertPitch=0      1 = tilting the top away raises the nose
 * The Controls menu (patch 0013) edits GyroEnabled, GyroSensitivity and
 * GyroInvertPitch and saves the file.
 *   GyroLog=1              log rate statistics (G0 measurements)
 *   ShowFPS=0              1 = FPS counters on both screens (debugging)
 *   ScreenLayout=1         0 = full view on top, map + status bar + buttons below;
 *                          1 = cockpit on top, map + buttons below (Options > Graphics)
 *   Anaglyph=0             1 = red/cyan anaglyph 3D (Dubois) on both screens (Options > Graphics)
 *   AnaglyphDepth=5        1-10, eye separation of the anaglyph 3D (Options > Graphics);
 *                          each step about 1.2x, 10 = 2.5 times 5
 * The anaglyph's colour pipeline (anaglyph.cpp), read at start; the defaults
 * are the reference preset "Dubois White Comfort" of 2026-12-03:
 *   AnaglyphExposure=1.30     linear light multiplied before the Dubois matrix
 *   AnaglyphSaturation=1.00   0 = grey, 1 = full colour, before the matrix
 *   AnaglyphRedGain=1.15      white comfort: gain of the red channel
 *   AnaglyphCyanGain=1.40     gain of green and blue
 *   AnaglyphShoulder=0.25     0 = hard limit, 1 = soft roll-off
 *   AnaglyphWhiteRed=0.31     limit of the red channel (linear)
 *   AnaglyphWhiteCyan=0.43    limit of green and blue (linear)
 *   AnaglyphMapDepth=0.50     the map's depth, relative to the view's
 *   AnaglyphMapLineWidth=4.0  width of the map's lines in pixels, while the
 *                             anaglyph is on (off: the engine's own width)
 */
#include "dxxsconf.h"

#include <SDL.h>
#include <android/log.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "maths.h"
#include "gauges.h"
#include "hudmsg.h"

#define TAG "D2DS"
#define LOG(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

namespace {

struct gyro_settings {
	int enabled = 1;	/* on at start (R3 or the Controls menu turns it off) */
	int sensitivity = 130;	/* 100 was a little weak */
	int yaw_axis = 1;	/* measured on the Duo Lite: turning the handheld left gives -x = heading left */
	int pitch_axis = 2;	/* tilting the top away gives +y = pitch forward (nose down), like the right stick */
	int deadzone_mrad = 12;
	int invert_pitch = 0;
	int log = 1;
	int show_fps = 0;
	int anaglyph = 0;	/* red/cyan anaglyph 3D, off by default */
	int anaglyph_depth = 5;	/* 1-10; 5 = the reference preset's parallax */
	float anaglyph_exposure = 1.30f;
	float anaglyph_saturation = 1.00f;
	float anaglyph_red_gain = 1.15f;
	float anaglyph_cyan_gain = 1.40f;
	float anaglyph_shoulder = 0.25f;
	float anaglyph_white_red = 0.31f;
	float anaglyph_white_cyan = 0.43f;
	float anaglyph_map_depth = 0.50f;
	float anaglyph_map_line_width = 4.0f;
	int layout = 1;	/* 1 = cockpit on top, map below (default); 0 = full view on top, status bar below */	/* FPS counters on both screens (debugging) */
} g_cfg;

bool g_loaded;

bool g_init, g_available, g_on;
SDL_Sensor *g_sensor;
SDL_GameController *g_pad;
bool g_r3_was_down;
float g_bias[3], g_smooth[3];
float g_still_time;
/* statistics for the log */
double g_sum[3], g_sum2[3], g_maxabs[3];
unsigned g_n;
uint32_t g_stat_t0;

bool settings_path(char *path, size_t n)
{
	const char *home = getenv("D2X_REBIRTH_HOME");
	if (!home)
		return false;
	snprintf(path, n, "%sd2ds.cfg", home);
	return true;
}

void save_settings()
{
	char path[512];
	if (!settings_path(path, sizeof path))
		return;
	if (FILE *f = fopen(path, "w")) {
		fprintf(f, "GyroEnabled=%d\nGyroSensitivity=%d\nGyroYawAxis=%d\nGyroPitchAxis=%d\nGyroDeadzone=%d\nGyroInvertPitch=%d\nGyroLog=%d\nShowFPS=%d\nScreenLayout=%d\nAnaglyph=%d\nAnaglyphDepth=%d\n"
		           "AnaglyphExposure=%.2f\nAnaglyphSaturation=%.2f\nAnaglyphRedGain=%.2f\nAnaglyphCyanGain=%.2f\n"
		           "AnaglyphShoulder=%.2f\nAnaglyphWhiteRed=%.2f\nAnaglyphWhiteCyan=%.2f\n"
		           "AnaglyphMapDepth=%.2f\nAnaglyphMapLineWidth=%.1f\n",
		        g_cfg.enabled, g_cfg.sensitivity, g_cfg.yaw_axis, g_cfg.pitch_axis, g_cfg.deadzone_mrad, g_cfg.invert_pitch, g_cfg.log, g_cfg.show_fps, g_cfg.layout,
		        g_cfg.anaglyph, g_cfg.anaglyph_depth,
		        g_cfg.anaglyph_exposure, g_cfg.anaglyph_saturation, g_cfg.anaglyph_red_gain, g_cfg.anaglyph_cyan_gain,
		        g_cfg.anaglyph_shoulder, g_cfg.anaglyph_white_red, g_cfg.anaglyph_white_cyan,
		        g_cfg.anaglyph_map_depth, g_cfg.anaglyph_map_line_width);
		fclose(f);
	}
}

void load_settings()
{
	if (g_loaded)
		return;
	g_loaded = true;
	char path[512];
	if (!settings_path(path, sizeof path))
		return;
	FILE *f = fopen(path, "r");
	if (!f) {
		save_settings();	/* write the defaults so they can be edited */
		return;
	}
	char line[128];
	while (fgets(line, sizeof line, f)) {
		char key[64];
		float fv;
		if (sscanf(line, "%63[^=]=%f", key, &fv) != 2)
			continue;
		const int v = int(fv);
		if (!strcmp(key, "GyroEnabled")) g_cfg.enabled = v;
		else if (!strcmp(key, "GyroSensitivity")) g_cfg.sensitivity = v;
		else if (!strcmp(key, "GyroYawAxis")) g_cfg.yaw_axis = v;
		else if (!strcmp(key, "GyroPitchAxis")) g_cfg.pitch_axis = v;
		else if (!strcmp(key, "GyroDeadzone")) g_cfg.deadzone_mrad = v;
		else if (!strcmp(key, "GyroInvertPitch")) g_cfg.invert_pitch = v;
		else if (!strcmp(key, "GyroLog")) g_cfg.log = v;
		else if (!strcmp(key, "ShowFPS")) g_cfg.show_fps = v;
		else if (!strcmp(key, "ScreenLayout")) g_cfg.layout = v;
		else if (!strcmp(key, "Anaglyph")) g_cfg.anaglyph = v;
		else if (!strcmp(key, "AnaglyphDepth")) g_cfg.anaglyph_depth = v;
		else if (!strcmp(key, "AnaglyphExposure")) g_cfg.anaglyph_exposure = fv;
		else if (!strcmp(key, "AnaglyphSaturation")) g_cfg.anaglyph_saturation = fv;
		else if (!strcmp(key, "AnaglyphRedGain")) g_cfg.anaglyph_red_gain = fv;
		else if (!strcmp(key, "AnaglyphCyanGain")) g_cfg.anaglyph_cyan_gain = fv;
		else if (!strcmp(key, "AnaglyphShoulder")) g_cfg.anaglyph_shoulder = fv;
		else if (!strcmp(key, "AnaglyphWhiteRed")) g_cfg.anaglyph_white_red = fv;
		else if (!strcmp(key, "AnaglyphWhiteCyan")) g_cfg.anaglyph_white_cyan = fv;
		else if (!strcmp(key, "AnaglyphMapDepth")) g_cfg.anaglyph_map_depth = fv;
		else if (!strcmp(key, "AnaglyphMapLineWidth")) g_cfg.anaglyph_map_line_width = fv;
	}
	fclose(f);
}

void init()
{
	g_init = true;
	load_settings();
	g_on = g_cfg.enabled;
	if (SDL_InitSubSystem(SDL_INIT_SENSOR) != 0) {
		LOG("gyro: SDL sensor init failed: %s", SDL_GetError());
		return;
	}
	for (int i = 0, n = SDL_NumSensors(); i < n; i++) {
		if (SDL_SensorGetDeviceType(i) == SDL_SENSOR_GYRO) {
			g_sensor = SDL_SensorOpen(i);
			LOG("gyro: \"%s\" opened (%s)", SDL_SensorGetDeviceName(i), g_sensor ? "ok" : SDL_GetError());
			break;
		}
	}
	g_available = g_sensor != nullptr;
	LOG("gyro: available=%d enabled=%d sensitivity=%d yaw_axis=%d pitch_axis=%d deadzone=%d mrad/s",
	    g_available, g_on, g_cfg.sensitivity, g_cfg.yaw_axis, g_cfg.pitch_axis, g_cfg.deadzone_mrad);
	g_stat_t0 = SDL_GetTicks();
}

/* R3 edge, on whichever game controller is attached */
bool r3_pressed()
{
	if (!g_pad || !SDL_GameControllerGetAttached(g_pad)) {
		g_pad = nullptr;
		for (int i = 0, n = SDL_NumJoysticks(); i < n; i++)
			if (SDL_IsGameController(i) && (g_pad = SDL_GameControllerOpen(i)))
				break;
		if (!g_pad)
			return false;
	}
	const bool down = SDL_GameControllerGetButton(g_pad, SDL_CONTROLLER_BUTTON_RIGHTSTICK);
	const bool edge = down && !g_r3_was_down;
	g_r3_was_down = down;
	return edge;
}

float pick(const float *w, int axis)
{
	if (axis == 0 || axis < -3 || axis > 3)
		return 0;
	const float v = w[std::abs(axis) - 1];
	return axis < 0 ? -v : v;
}

void log_stats(const float *raw)
{
	if (!g_cfg.log)
		return;
	g_n++;
	for (int i = 0; i < 3; i++) {
		g_sum[i] += raw[i];
		g_sum2[i] += double(raw[i]) * raw[i];
		g_maxabs[i] = std::fmax(g_maxabs[i], std::fabs(raw[i]));
	}
	const uint32_t now = SDL_GetTicks();
	if (now - g_stat_t0 < 5000 || !g_n)
		return;
	char buf[256];
	int len = 0;
	for (int i = 0; i < 3; i++) {
		const double mean = g_sum[i] / g_n, sd = std::sqrt(std::fmax(0.0, g_sum2[i] / g_n - mean * mean));
		len += snprintf(buf + len, sizeof buf - len, " %c: mean %+.4f sd %.4f max %.3f", "xyz"[i], mean, sd, g_maxabs[i]);
		g_sum[i] = g_sum2[i] = g_maxabs[i] = 0;
	}
	LOG("gyro stats (rad/s, %u frames, %s, bias %+.4f %+.4f %+.4f):%s", g_n, g_on ? "on" : "off",
	    g_bias[0], g_bias[1], g_bias[2], buf);
	g_n = 0;
	g_stat_t0 = now;
}

}

/* Once per frame from kconfig_end_loop(). pitch/heading are fix "time" values
 * clamped later to +-frametime, where frametime means full turning speed. */
void d2ds_gyro_apply(fix &pitch_time, fix &heading_time, const fix frametime)
{
	if (!g_init)
		init();
	if (!g_available)
		return;
	if (r3_pressed()) {
		g_on = !g_on;
		LOG("gyro: %s", g_on ? "on" : "off");
		using namespace dcx;
		using namespace dsx;
		HUD_init_message(HM_DEFAULT, "%s", g_on ? "Gyro aiming ON" : "Gyro aiming OFF");
	}
	float raw[3] = {};
	if (SDL_SensorGetData(g_sensor, raw, 3) != 0)
		return;
	log_stats(raw);

	const float dt = f2fl(frametime);
	/* auto-calibration: while every axis stays slow for a while, track the bias */
	const float still = 0.06f;	/* rad/s */
	if (std::fabs(raw[0] - g_bias[0]) < still && std::fabs(raw[1] - g_bias[1]) < still && std::fabs(raw[2] - g_bias[2]) < still) {
		g_still_time += dt;
		if (g_still_time > 0.5f) {
			const float k = std::fmin(1.0f, dt * 0.5f);	/* ~2 s time constant */
			for (int i = 0; i < 3; i++)
				g_bias[i] += (raw[i] - g_bias[i]) * k;
		}
	} else {
		g_still_time = 0;
	}

	const float dz = g_cfg.deadzone_mrad * 0.001f;
	for (int i = 0; i < 3; i++) {
		float v = raw[i] - g_bias[i];
		v = std::fabs(v) <= dz ? 0 : v - std::copysign(dz, v);
		g_smooth[i] += (v - g_smooth[i]) * 0.5f;	/* light smoothing */
	}
	if (!g_on)
		return;

	/* 100% sensitivity: pi rad/s of device rotation = the ship's full turn rate */
	const float scale = g_cfg.sensitivity / 100.0f / float(M_PI);
	const float yaw = pick(g_smooth, g_cfg.yaw_axis) * scale;
	const float pitch = pick(g_smooth, g_cfg.pitch_axis) * scale * (g_cfg.invert_pitch ? -1.0f : 1.0f);
	heading_time += fix(yaw * float(frametime));
	pitch_time += fix(pitch * float(frametime));
}

/* d2ds.cfg ShowFPS: FPS counters on both screens */
bool d2ds_cfg_show_fps()
{
	load_settings();
	return g_cfg.show_fps;
}

/* d2ds.cfg ScreenLayout, set from Options > Graphics (patch 0015) */
int d2ds_layout()
{
	load_settings();
	return g_cfg.layout == 1 ? 1 : 0;
}

void d2ds_set_layout(const int layout)
{
	load_settings();
	if (g_cfg.layout == layout)
		return;
	g_cfg.layout = layout;
	save_settings();
	LOG("screen layout %d", layout);
}

/* d2ds.cfg Anaglyph and AnaglyphDepth, set from Options > Graphics (patch 0019) */
bool d2ds_anaglyph()
{
	load_settings();
	return g_cfg.anaglyph;
}

int d2ds_anaglyph_depth()
{
	load_settings();
	return g_cfg.anaglyph_depth < 1 ? 1 : g_cfg.anaglyph_depth > 10 ? 10 : g_cfg.anaglyph_depth;
}

/* Parallax at infinity, as a fraction of the view's width (both eyes
 * together). Depth 5 is 0.0143, four times the reference preset of the
 * Stereo Lab (eye separation 0.05, convergence 6.75, focal length 1.55 at
 * 16:10: 0.0036), which looked flat in the game; each step is 1.2 times the
 * last, depth 10 is 2.5 times depth 5, depth 1 about half of it. */
float d2ds_anaglyph_parallax()
{
	return 0.0143f * std::exp2((d2ds_anaglyph_depth() - 5) * 0.2644f);
}

/* The same for the maps (patch 0020): AnaglyphMapDepth times the view's. */
float d2ds_anaglyph_map_parallax()
{
	load_settings();
	const float k{g_cfg.anaglyph_map_depth};
	return d2ds_anaglyph_parallax() * (k < 0 ? 0 : k > 2 ? 2 : k);
}

/* AnaglyphMapLineWidth, pixels */
float d2ds_anaglyph_map_line_width()
{
	load_settings();
	const float w{g_cfg.anaglyph_map_line_width};
	return w < 1 ? 1 : w > 8 ? 8 : w;
}

/* d2ds.cfg Anaglyph* colour values (anaglyph.cpp), clamped to sane ranges */
void d2ds_anaglyph_params(float *exposure, float *saturation, float *red_gain, float *cyan_gain, float *shoulder, float *white_red, float *white_cyan)
{
	load_settings();
	const auto c = [](float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; };
	*exposure = c(g_cfg.anaglyph_exposure, 0.1f, 4);
	*saturation = c(g_cfg.anaglyph_saturation, 0, 1);
	*red_gain = c(g_cfg.anaglyph_red_gain, 0.1f, 4);
	*cyan_gain = c(g_cfg.anaglyph_cyan_gain, 0.1f, 4);
	*shoulder = c(g_cfg.anaglyph_shoulder, 0, 1);
	*white_red = c(g_cfg.anaglyph_white_red, 0.05f, 1);
	*white_cyan = c(g_cfg.anaglyph_white_cyan, 0.05f, 1);
}

void d2ds_set_anaglyph(const bool on, const int depth)
{
	load_settings();
	if (g_cfg.anaglyph == on && g_cfg.anaglyph_depth == depth)
		return;
	g_cfg.anaglyph = on;
	g_cfg.anaglyph_depth = depth;
	save_settings();
	LOG("anaglyph %d depth %d", on, depth);
}

/* Controls menu (patch 0013). Changes apply at once and are saved to d2ds.cfg. */
bool d2ds_gyro_menu_enabled()
{
	load_settings();
	return g_init ? g_on : g_cfg.enabled;
}

int d2ds_gyro_menu_sensitivity()
{
	load_settings();
	return g_cfg.sensitivity;
}

bool d2ds_gyro_menu_invert_pitch()
{
	load_settings();
	return g_cfg.invert_pitch;
}

void d2ds_gyro_menu_set(const bool enabled, const int sensitivity, const bool invert_pitch)
{
	load_settings();
	g_cfg.enabled = g_on = enabled;
	g_cfg.sensitivity = sensitivity;
	g_cfg.invert_pitch = invert_pitch;
	save_settings();
	LOG("gyro: menu set enabled=%d sensitivity=%d invert_pitch=%d", enabled, sensitivity, invert_pitch);
}
