/*
 * Android's on-screen keyboard for the engine's text fields: pilot name, save
 * description, demo name and so on (patch 0021).
 *
 * A menu reports its text field on every frame it draws it as being edited;
 * after the frame the keyboard is opened or closed to match. So it also goes
 * away with the menu, however the menu was closed. SDL turns what is typed into
 * key events, which the engine's menus take as they are. The field's place goes
 * to SDL, which puts its text view there: GameActivity moves the picture up when
 * the keyboard would cover it.
 */
#include <SDL.h>
#include <SDL_system.h>
#include <jni.h>
#include "text_input.h"

namespace {

constexpr Uint32 retry_ms = 250, retry_for_ms = 4000;

const void *g_drawn;	/* the field drawn in the current frame */
const void *g_open;	/* the field the keyboard was opened for */
SDL_Rect g_rect;		/* where it is */
bool g_tapped;
bool g_shown;		/* it came up for g_open: do not open it again after Back */
Uint32 g_opened_at, g_tried_at;

/* GameActivity.prepareKeyboard(): gives the top screen the focus if the keyboard
 * has not come up yet. True if it has, for this field. */
bool prepare_keyboard(const bool new_field)
{
	JNIEnv *const env = static_cast<JNIEnv *>(SDL_AndroidGetJNIEnv());
	const jobject activity = static_cast<jobject>(SDL_AndroidGetActivity());
	if (!env || !activity)
		return false;
	const jclass cls = env->GetObjectClass(activity);
	const jmethodID m = env->GetMethodID(cls, "prepareKeyboard", "(Z)Z");
	const bool up = m && env->CallBooleanMethod(activity, m, static_cast<jboolean>(new_field));
	if (env->ExceptionCheck()) {
		env->ExceptionDescribe();
		env->ExceptionClear();
	}
	env->DeleteLocalRef(cls);
	env->DeleteLocalRef(activity);
	return up;
}

}

void d2ds_text_field_drawn(const void *const field, const int x, const int y, const int w, const int h)
{
	g_drawn = field;
	g_rect = {x, y, w, h};
}

void d2ds_text_field_tapped()
{
	g_tapped = true;
}

void d2ds_text_input_after_swap()
{
	const void *const field = g_drawn;
	const bool tapped = g_tapped;
	g_drawn = nullptr;
	g_tapped = false;
	const Uint32 now = SDL_GetTicks();
	if (!field) {
		if (g_open)
			SDL_StopTextInput();
		g_open = nullptr;
		return;
	}
	if (field != g_open || tapped) {
		g_open = field;
		g_shown = false;
		g_opened_at = g_tried_at = now;
		SDL_SetTextInputRect(&g_rect);
		prepare_keyboard(true);
		SDL_StartTextInput();
		return;
	}
	if (g_shown || now - g_opened_at >= retry_for_ms || now - g_tried_at < retry_ms)
		return;
	/* While the bottom screen has the focus (the game was started from there, or
	 * it was touched last) Android refuses the keyboard. SDL does not notice, so
	 * SDL_IsScreenKeyboardShown() is of no use here. */
	g_tried_at = now;
	g_shown = prepare_keyboard(false);
	if (!g_shown)
		SDL_StartTextInput();
}
