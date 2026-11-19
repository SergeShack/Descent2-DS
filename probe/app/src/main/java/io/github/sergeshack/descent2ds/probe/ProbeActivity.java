package io.github.sergeshack.descent2ds.probe;

import android.app.ActivityOptions;
import android.content.Context;
import android.content.Intent;
import android.hardware.display.DisplayManager;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.system.Os;
import android.util.Log;
import android.view.Display;
import android.view.KeyEvent;
import android.view.MotionEvent;

import org.libsdl.app.SDLActivity;

/**
 * Top screen: SDL2 with an OpenGL ES 1.x context (native main in probe.c).
 * Also opens the bottom screen: a Presentation by default (extra mode=presentation),
 * or an Activity on that display (mode=activity, and the fallback if the
 * Presentation cannot be shown).
 */
public class ProbeActivity extends SDLActivity {
    private BottomPresentation presentation;
    private String mode = "presentation";
    private int padMotions;
    private DisplayManager.DisplayListener displayListener;

    @Override protected String[] getLibraries() {
        return new String[] { "SDL2", "main" };
    }

    @Override protected void onCreate(Bundle savedInstanceState) {
        // The bottom window may hold focus on the other display; keep pad input flowing to SDL.
        try { Os.setenv("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS", "1", true); } catch (Exception ignored) {}
        super.onCreate(savedInstanceState);
        String m = getIntent().getStringExtra("mode");
        if (m != null) mode = m;
        Log.e(Probe.TAG, "PROBE top activity on display " + getWindowManager().getDefaultDisplay().getDisplayId()
                + ", bottom mode=" + mode + ", sdk=" + android.os.Build.VERSION.SDK_INT
                + ", device=" + android.os.Build.MANUFACTURER + " " + android.os.Build.MODEL);
        Probe.logDisplays(this, "start");
        DisplayManager dm = (DisplayManager) getSystemService(Context.DISPLAY_SERVICE);
        displayListener = new DisplayManager.DisplayListener() {
            @Override public void onDisplayAdded(int id) { Log.e(Probe.TAG, "DISPLAY added " + id); Probe.logDisplays(ProbeActivity.this, "added " + id); }
            @Override public void onDisplayRemoved(int id) { Log.e(Probe.TAG, "DISPLAY removed " + id); }
            @Override public void onDisplayChanged(int id) {
                Display d = dm.getDisplay(id);
                Log.e(Probe.TAG, "DISPLAY changed " + id + (d != null ? " state=" + d.getState() : ""));
            }
        };
        dm.registerDisplayListener(displayListener, new Handler(Looper.getMainLooper()));
        // onResume opens the bottom screen (ensureBottom).
    }

    /** The bottom window can vanish on its own (HOME on the bottom screen); bring it back. */
    private void ensureBottom(String why) {
        boolean up = (presentation != null && presentation.isShowing()) || BottomActivity.instance != null;
        if (up) return;
        Log.e(Probe.TAG, "BOTTOM missing on " + why + ", reopening");
        presentation = null;
        openBottom();
    }

    @Override protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        String m = intent.getStringExtra("mode");
        if (m != null) mode = m;
        getWindow().getDecorView().post(() -> ensureBottom("newIntent"));
    }

    @Override protected void onResume() {
        super.onResume();
        getWindow().getDecorView().post(() -> ensureBottom("resume"));
    }

    private void openBottom() {
        Display d = Probe.pickBottom(this);
        if (d == null) {
            Log.e(Probe.TAG, "BOTTOM no second display found; running top only");
            return;
        }
        Log.e(Probe.TAG, "BOTTOM target display id=" + d.getDisplayId() + " \"" + d.getName() + "\" mode=" + mode);
        if ("activity".equals(mode)) {
            startBottomActivity(d);
            return;
        }
        try {
            presentation = new BottomPresentation(this, d);
            presentation.setOnDismissListener(x -> Log.e(Probe.TAG, "BOTTOM presentation dismissed"));
            presentation.show();
            Log.e(Probe.TAG, "BOTTOM presentation shown on display " + d.getDisplayId());
        } catch (RuntimeException e) {
            Log.e(Probe.TAG, "BOTTOM presentation failed, falling back to an Activity", e);
            presentation = null;
            startBottomActivity(d);
        }
    }

    private void startBottomActivity(Display d) {
        Intent i = new Intent(this, BottomActivity.class)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_MULTIPLE_TASK);
        try {
            startActivity(i, ActivityOptions.makeBasic().setLaunchDisplayId(d.getDisplayId()).toBundle());
            Log.e(Probe.TAG, "BOTTOM activity start requested on display " + d.getDisplayId());
        } catch (RuntimeException e) {
            Log.e(Probe.TAG, "BOTTOM activity start failed", e);
        }
    }

    @Override protected void onDestroy() {
        if (presentation != null) {
            presentation.dismiss();
            presentation = null;
        }
        BottomActivity.finishIfAny();
        if (displayListener != null)
            ((DisplayManager) getSystemService(Context.DISPLAY_SERVICE)).unregisterDisplayListener(displayListener);
        super.onDestroy();
    }

    @Override public void onWindowFocusChanged(boolean hasFocus) {
        Log.e(Probe.TAG, "PROBE top focus=" + hasFocus);
        super.onWindowFocusChanged(hasFocus);
    }

    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        if (Probe.isPad(e.getSource()))
            Log.e(Probe.TAG, "PAD key on TOP: " + Probe.key(e) + " focus=" + hasWindowFocus());
        return super.dispatchKeyEvent(e);
    }

    @Override public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if (Probe.isPad(e.getSource()) && (padMotions++ % 200) == 0)
            Log.e(Probe.TAG, "PAD motion on TOP #" + padMotions + " src=0x" + Integer.toHexString(e.getSource()));
        return super.dispatchGenericMotionEvent(e);
    }
}
