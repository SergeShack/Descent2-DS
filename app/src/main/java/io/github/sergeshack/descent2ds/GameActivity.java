package io.github.sergeshack.descent2ds;

import android.content.res.Configuration;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.system.Os;
import android.util.Log;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;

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
    private volatile boolean topResumed = Build.VERSION.SDK_INT < Build.VERSION_CODES.Q;
    private volatile boolean keyboardVisible, keyboardCameUp;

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
            // The data folder the user picked (DataFolder); unset = the app's own folder.
            java.io.File data = DataFolder.custom(this);
            if (data != null) Os.setenv("D2DS_DATA_DIR", data.getAbsolutePath(), true);
            else Os.unsetenv("D2DS_DATA_DIR");
        } catch (Exception e) {
            Log.e(DualScreen.TAG, "setenv failed", e);
        }
        super.onCreate(savedInstanceState);
        instance = this;
        // When the game's view takes the focus back from the text field after D-pad or key
        // input, Android draws its focus highlight, a translucent light layer, over the picture.
        if (mSurface != null) mSurface.setDefaultFocusHighlightEnabled(false);
        keepFullscreen();
        getWindow().getDecorView().setOnApplyWindowInsetsListener((v, insets) -> {
            // The bars come back whenever focus is on the other display; hide them again.
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R
                    && insets.isVisible(WindowInsets.Type.systemBars()))
                v.post(this::keepFullscreen);
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                keyboardVisible = insets.isVisible(WindowInsets.Type.ime());
                if (keyboardVisible) keyboardCameUp = true;
            }
            v.post(this::keepTextFieldVisible);
            return v.onApplyWindowInsets(insets);
        });
        // Also when the text field moves with the keyboard already up.
        mLayout.getViewTreeObserver().addOnGlobalLayoutListener(this::keepTextFieldVisible);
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
        keepFullscreen();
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
        final boolean quitting = isFinishing();
        CompanionActivity.finishIfRunning();
        if (instance == this) instance = null;
        super.onDestroy();
        if (quitting) {
            // The engine keeps a lot of process-wide state (PhysFS, SDL, game globals) and
            // cannot start twice in one process: the next launch failed with "Failed to init
            // PhysFS: already initialized". So the process ends with the game; the next
            // launch gets a fresh one. A short delay lets the bottom screen finish first.
            Log.e(DualScreen.TAG, "game finished; ending the process");
            new Handler(Looper.getMainLooper()).postDelayed(
                    () -> android.os.Process.killProcess(android.os.Process.myPid()), 300);
        }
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
        keepFullscreen();
        if (!hasFocus && !isFinishing() && CompanionActivity.instance != null && DualScreen.companion(this) != null) {
            Log.e(DualScreen.TAG, "focus went to the bottom screen; the game keeps running");
            return;
        }
        super.onWindowFocusChanged(hasFocus);
    }

    /**
     * The game's surface must stay 1920x1080. When the bottom screen holds focus,
     * Android shows the system bars on the top display; without this the window
     * is laid out around them, SDL's surface shrinks (to 1920x915) and the engine
     * draws its menus smaller. Laid out over the bars, the surface keeps its size,
     * and the bars are hidden again as soon as they show.
     */
    @SuppressWarnings("deprecation")
    private void keepFullscreen() {
        Window w = getWindow();
        w.addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            WindowManager.LayoutParams lp = w.getAttributes();
            lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            w.setAttributes(lp);
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            w.setDecorFitsSystemWindows(false);
            WindowInsetsController c = w.getInsetsController();
            if (c != null) {
                c.hide(WindowInsets.Type.systemBars());
                c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            w.getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                    | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
        }
    }

    /** True while this screen, not the bottom one, has the system's focus. */
    @Override public void onTopResumedActivityChanged(boolean isTopResumedActivity) {
        super.onTopResumedActivityChanged(isTopResumedActivity);
        topResumed = isTopResumedActivity;
    }

    /**
     * Called by the engine (text_input.cpp) with every request for the on-screen
     * keyboard. Android shows it only for the screen that has the focus, so this
     * one takes it if the bottom screen had it. Returns whether the keyboard has
     * come up since the call for a new field.
     */
    @SuppressWarnings("unused")
    public boolean prepareKeyboard(boolean newField) {
        if (newField) keyboardCameUp = keyboardVisible;
        if (!keyboardCameUp && !topResumed) runOnUiThread(() -> dual.focusGame());
        return keyboardCameUp;
    }

    /**
     * While the on-screen keyboard is up, the picture is moved up just enough to
     * show the text field above it. SDL's text view lies over the engine's field
     * (text_input.cpp). The surface keeps its size, and touches follow it.
     */
    private void keepTextFieldVisible() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R || mLayout == null) return;
        WindowInsets insets = getWindow().getDecorView().getRootWindowInsets();
        View field = mTextEdit;
        int shift = 0;
        if (insets != null && field != null && insets.isVisible(WindowInsets.Type.ime())) {
            int margin = mLayout.getHeight() / 40;
            int visible = mLayout.getHeight() - insets.getInsets(WindowInsets.Type.ime()).bottom;
            shift = Math.max(0, field.getBottom() + margin - visible);
        }
        if (mLayout.getTranslationY() != -shift) mLayout.setTranslationY(-shift);
    }

    /** Options > Game data folder in the engine (android_main.cpp); any thread. */
    @SuppressWarnings("unused")
    public void openDataFolder() {
        runOnUiThread(() -> DataFolderActivity.open(this));
    }

    /** CompanionActivity went to the background on its own (HOME pressed on the bottom screen). */
    void onCompanionBackgrounded() {
        dual.onCompanionBackgrounded(stopped);
    }
}
