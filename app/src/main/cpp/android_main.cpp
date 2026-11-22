/*
 * Descent2-DS Android entry point (SDL_main).
 *
 * Paths, by default inside the app's external files dir (getExternalFilesDir(null),
 * no storage permission needed, reachable over USB / adb):
 *   <files>/data/   game data: descent2.hog, descent2.ham, *.pig, *.s11, *.s22, movies;
 *                   or the folder the user picked (D2DS_DATA_DIR, set by GameActivity
 *                   from DataFolder); passed to the engine as -hogdir
 *   <files>/user/   D2X_REBIRTH_HOME: descent.cfg, pilots, saves (always here)
 *
 * The launcher shows the game data screen (DataFolderActivity) when there are no
 * game files; if the engine is started without them anyway, a message box says
 * where to put the files and the app exits, instead of the engine's desktop-path error.
 * On first run descent.cfg is seeded with the top screen's resolution.
 *
 * The engine's main() is compiled as d2x_engine_main() (see CMakeLists.txt).
 */
#include <SDL.h>
#include <SDL_system.h>
#include <android/log.h>
#include <jni.h>
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

int d2x_engine_main(int argc, char *argv[]);

#define TAG "D2DS"
#define LOG(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__) /* Duo Lite user build keeps E only */

static bool dir_has(const std::string &dir, std::initializer_list<const char *> names, std::string *found = nullptr)
{
	DIR *d = opendir(dir.c_str());
	if (!d)
		return false;
	bool hit = false;
	while (dirent *e = readdir(d)) {
		for (const char *n : names)
			if (!strcasecmp(e->d_name, n)) {
				hit = true;
				if (found)
					*found = e->d_name;
			}
	}
	closedir(d);
	return hit;
}

static void write_if_missing(const std::string &path, const char *text)
{
	struct stat st;
	if (stat(path.c_str(), &st) == 0)
		return;
	if (FILE *f = fopen(path.c_str(), "w")) {
		fputs(text, f);
		fclose(f);
		LOG("wrote %s", path.c_str());
	}
}

/* Appends "key=value" to a descent.cfg-style file unless some line already sets key. */
static void append_cfg_if_missing(const std::string &path, const char *key, const char *value)
{
	const size_t klen = strlen(key);
	if (FILE *f = fopen(path.c_str(), "r")) {
		char line[512];
		while (fgets(line, sizeof line, f))
			if (!strncmp(line, key, klen) && line[klen] == '=') {
				fclose(f);
				return;
			}
		fclose(f);
	}
	if (FILE *f = fopen(path.c_str(), "a")) {
		fprintf(f, "%s=%s\n", key, value);
		fclose(f);
		LOG("descent.cfg: added %s=%s", key, value);
	}
}

/* Logs the first touch / mouse events SDL produces (diagnostics for menu taps). */
static int SDLCALL log_input_events(void *, SDL_Event *e)
{
	static int n;
	if (e->type == SDL_JOYDEVICEADDED) {
		LOG("input: joystick added #%d \"%s\"", e->jdevice.which, SDL_JoystickNameForIndex(e->jdevice.which));
		return 1;
	}
	if (e->type == SDL_CONTROLLERDEVICEADDED) {
		LOG("input: game controller #%d \"%s\"", e->cdevice.which, SDL_GameControllerNameForIndex(e->cdevice.which));
		return 1;
	}
	if (n >= 60)
		return 1;
	switch (e->type) {
	case SDL_FINGERDOWN:
	case SDL_FINGERUP:
		n++;
		LOG("input: finger %s %.3f,%.3f", e->type == SDL_FINGERDOWN ? "down" : "up", e->tfinger.x, e->tfinger.y);
		break;
	case SDL_MOUSEBUTTONDOWN:
	case SDL_MOUSEBUTTONUP:
		n++;
		LOG("input: mouse button %d %s at %d,%d (which %u)", e->button.button, e->type == SDL_MOUSEBUTTONDOWN ? "down" : "up", e->button.x, e->button.y, e->button.which);
		break;
	case SDL_MOUSEMOTION:
		n++;
		LOG("input: mouse motion to %d,%d (which %u)", e->motion.x, e->motion.y, e->motion.which);
		break;
	}
	return 1;
}

/* Options > Game data folder (patch 0018): opens the game data screen over the
 * game (GameActivity.openDataFolder). A new folder is used from the next start. */
void d2ds_open_data_folder()
{
	JNIEnv *env = static_cast<JNIEnv *>(SDL_AndroidGetJNIEnv());
	jobject activity = static_cast<jobject>(SDL_AndroidGetActivity());
	if (!env || !activity)
		return;
	jclass cls = env->GetObjectClass(activity);
	jmethodID m = env->GetMethodID(cls, "openDataFolder", "()V");
	if (m)
		env->CallVoidMethod(activity, m);
	if (env->ExceptionCheck()) {
		env->ExceptionDescribe();
		env->ExceptionClear();
	}
	env->DeleteLocalRef(cls);
	env->DeleteLocalRef(activity);
}

/* SDL.h turns this into SDL_main, which SDLActivity looks up with dlsym: keep it exported. */
__attribute__((visibility("default"))) int main(int argc, char *argv[])
{
	const char *ext = SDL_AndroidGetExternalStoragePath();
	if (!ext) {
		LOG("no external files dir: %s", SDL_GetError());
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Descent 2", "The app's storage folder is not available.", nullptr);
		return 1;
	}
	const std::string base = ext;
	const char *picked = getenv("D2DS_DATA_DIR");
	const bool custom = picked && *picked;
	const std::string data = custom ? std::string(picked) : base + "/data";
	const std::string user = base + "/user/";
	if (!custom)
		mkdir(data.c_str(), 0775);
	mkdir(user.c_str(), 0775);
	setenv("D2X_REBIRTH_HOME", user.c_str(), 1);

	SDL_DisplayMode dm{};
	int w = 1920, h = 1080;
	if (SDL_GetDesktopDisplayMode(0, &dm) == 0 && dm.w > 0 && dm.h > 0) {
		w = dm.w > dm.h ? dm.w : dm.h;   /* landscape */
		h = dm.w > dm.h ? dm.h : dm.w;
	}
	{
		int a = w, b = h;
		while (b) { const int t = a % b; a = b; b = t; }
		char cfg[256];
		snprintf(cfg, sizeof cfg, "ResolutionX=%d\nResolutionY=%d\nAspectX=%d\nAspectY=%d\nWindowMode=0\nVSync=1\n",
		         w, h, h / a, w / a);
		write_if_missing(user + "descent.cfg", cfg);
	}
	/* Music through libADLMIDI (OPL3 FM, like the DOS game on an AdLib/SB card):
	 * bank 6 = "HMI (Descent 2)", 2 chips (DXX's default of 6 is heavy for this CPU).
	 * Added to configs that predate it, so existing installs get it too. */
	append_cfg_if_missing(user + "descent.cfg", "ADLMIDI_Enabled", "1");
	append_cfg_if_missing(user + "descent.cfg", "ADLMIDI_Bank", "6");
	append_cfg_if_missing(user + "descent.cfg", "ADLMIDI_NumberOfChips", "2");
	LOG("Descent2-DS %s", D2DS_VERSION);
	LOG("data dir %s%s, user dir %s, screen %dx%d", data.c_str(), custom ? " (picked)" : "", user.c_str(), w, h);

	std::string hog;
	if (!dir_has(data, {"descent2.hog", "d2demo.hog"}, &hog)) {
		LOG("no descent2.hog / d2demo.hog in %s", data.c_str());
		const std::string msg =
			"Descent 2 game files were not found.\n\n"
			"Copy descent2.hog, descent2.ham, the *.pig files and descent2.s11 / .s22 "
			"from your Descent 2 installation into:\n\n" + data +
			"\n\nor pick the folder that holds them on the game data screen, "
			"then start the game again.";
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Descent 2: game data missing", msg.c_str(), nullptr);
		return 0;
	}
	LOG("found %s, starting D2X-Rebirth", hog.c_str());
	SDL_AddEventWatch(log_input_events, nullptr);

	std::vector<char *> args;
	args.push_back(argv[0]);
	static std::string hogdir_flag = "-hogdir";
	args.push_back(hogdir_flag.data());
	args.push_back(const_cast<char *>(data.c_str()));
	for (int i = 1; i < argc; i++)
		args.push_back(argv[i]);
	args.push_back(nullptr);
	const int rc = d2x_engine_main(static_cast<int>(args.size() - 1), args.data());
	LOG("D2X-Rebirth returned %d", rc);
	return rc;
}
