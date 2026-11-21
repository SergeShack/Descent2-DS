package io.github.sergeshack.descent2ds;

import android.content.res.Configuration;
import android.os.Bundle;
import android.system.Os;
import android.util.Log;

import org.libsdl.app.SDLActivity;

/**
 * D2X-Rebirth on the top screen (SDL2, GLES 1.x), and the lifecycle of the
 * bottom screen (CompanionActivity), which the engine draws through
 * SecondScreen with the same GL context.
 */
public class GameActivity extends SDLActivity {
    static volatile GameActivity instance;
    private DualScreen dual;
    private boolean stopped;

    @Override protected String[] getLibraries() {
        // ADLMIDI is dlopen()ed by the engine; loading it here first makes that lookup trivial.
        return new String[] { "SDL2", "SDL2_mixer", "SDL2_image", "ADLMIDI", "main" };
    }

    @Override protected void onCreate(Bundle savedInstanceState) {
        try {
            // Pads go through Android's input path; SDL 2.30's hidapi throws on Android 14+
            // (RECEIVER_EXPORTED) and is not needed.
            Os.setenv("SDL_JOYSTICK_HIDAPI", "0", true);
            // SDL lists the accelerometer as a joystick by default; DXX then reads the
            // handheld's tilt as stick input (constant turning, stray button events).
            Os.setenv("SDL_ACCELEROMETER_AS_JOYSTICK", "0", true);
            // The bottom screen's focus anchor holds focus on the other display.
            Os.setenv("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS", "1", true);
        } catch (Exception e) {
            Log.e(DualScreen.TAG, "setenv failed", e);
        }
        super.onCreate(savedInstanceState);
        instance = this;
        DualScreen.companionClass = CompanionActivity.class;
        dual = new DualScreen(this);
        Log.e(DualScreen.TAG, "GameActivity on display " + getWindowManager().getDefaultDisplay().getDisplayId()
                + ", files dir " + getExternalFilesDir(null));
    }

    @Override protected void onStart() {
        super.onStart();
        stopped = false;
    }

    @Override protected void onResume() {
        super.onResume();
        dual.returnToGameDisplayIfMoved("resume");
        getWindow().getDecorView().post(() -> dual.ensureCompanion("resume", stopped));
    }

    @Override protected void onPause() {
        Log.e(DualScreen.TAG, "GameActivity paused");
        super.onPause();
    }

    @Override protected void onStop() {
        super.onStop();
        stopped = true;
    }

    @Override protected void onDestroy() {
        CompanionActivity.finishIfRunning();
        if (instance == this) instance = null;
        super.onDestroy();
    }

    @Override public void onConfigurationChanged(Configuration newConfig) {
        super.onConfigurationChanged(newConfig);
        dual.returnToGameDisplayIfMoved("configuration");
        getWindow().getDecorView().post(() -> dual.ensureCompanion("configuration", stopped));
    }

    /**
     * With the bottom screen up, this window loses focus whenever that display
     * takes it (at its launch, on taps). SDL would pass that on as a focus loss
     * and the engine would treat it like leaving the game. Leaving the app still
     * pauses the game, through onPause.
     */
    @Override public void onWindowFocusChanged(boolean hasFocus) {
        Log.e(DualScreen.TAG, "GameActivity focus=" + hasFocus);
        if (!hasFocus && !isFinishing() && CompanionActivity.instance != null && DualScreen.companion(this) != null) {
            Log.e(DualScreen.TAG, "focus went to the bottom screen; the game keeps running");
            return;
        }
        super.onWindowFocusChanged(hasFocus);
    }

    /** CompanionActivity went to the background on its own (HOME pressed on the bottom screen). */
    void onCompanionBackgrounded() {
        dual.onCompanionBackgrounded(stopped);
    }
}
