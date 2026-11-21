package io.github.sergeshack.descent2ds;

import android.app.Activity;
import android.graphics.PixelFormat;
import android.os.Bundle;
import android.util.Log;
import android.view.Gravity;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowManager;

import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLControllerManager;

/**
 * The bottom screen: an Activity of its own task on the PRESENTATION display,
 * holding only the SurfaceView the engine draws into (SecondScreen).
 *
 * Focus rules from OpenMW-DS / LBA2-DS and the stage 0 probe (measured on the
 * Duo Lite): the window must be focusable while it comes up (a display with a
 * focused app and no focusable window gets an input ANR), but must not stay
 * focusable or a tap pulls focus here and the gamepad follows it. So once
 * focused it adds a 1x1 untouchable panel (focus anchor) and only then sets
 * FLAG_NOT_FOCUSABLE. Pad input that still lands here is handed to SDL.
 * A Activity rather than a Presentation: it can hide the bottom navigation bar.
 */
public class CompanionActivity extends Activity {
    static volatile CompanionActivity instance;
    private boolean dropped;
    private View anchor;

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        instance = this;
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON
                | WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL);
        setContentView(SecondScreen.create(this));
        immersive();
        Log.e(DualScreen.TAG, "bottom screen activity on display " + getWindowManager().getDefaultDisplay().getDisplayId());
    }

    @Override protected void onStart() {
        super.onStart();
        DualScreen.setCompanionStarted(true);
        dropped = false;
        try { getWindow().clearFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE); } catch (RuntimeException ignored) {}
    }

    @Override protected void onResume() {
        super.onResume();
        immersive();
    }

    @Override protected void onStop() {
        super.onStop();
        DualScreen.setCompanionStarted(false);
        if (!isFinishing()) {
            GameActivity g = GameActivity.instance;
            if (g != null) g.onCompanionBackgrounded();
        }
    }

    @Override protected void onDestroy() {
        if (anchor != null) {
            try { getWindowManager().removeView(anchor); } catch (RuntimeException ignored) {}
            anchor = null;
        }
        if (instance == this) instance = null;
        super.onDestroy();
    }

    static void finishIfRunning() {
        CompanionActivity c = instance;
        DualScreen.setCompanionStarted(false);
        if (c != null) c.finish();
    }

    @Override public void onWindowFocusChanged(boolean has) {
        super.onWindowFocusChanged(has);
        if (has) {
            immersive();
            if (!dropped) {
                dropped = true;
                getWindow().getDecorView().post(this::dropFocusability);
            }
        }
    }

    private void dropFocusability() {
        if (!addAnchor()) {
            dropped = false;
            Log.e(DualScreen.TAG, "bottom screen: no focus anchor; staying focusable rather than risking an ANR");
            return;
        }
        try {
            getWindow().addFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE);
            immersive();
        } catch (RuntimeException e) {
            dropped = false;
            Log.e(DualScreen.TAG, "bottom screen: could not drop focusability", e);
        }
    }

    private boolean addAnchor() {
        if (anchor != null) return true;
        if (getWindow().getDecorView().getWindowToken() == null) return false;
        WindowManager.LayoutParams lp = new WindowManager.LayoutParams(1, 1,
                WindowManager.LayoutParams.TYPE_APPLICATION_PANEL,
                WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE | WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL,
                PixelFormat.TRANSPARENT);
        lp.token = getWindow().getDecorView().getWindowToken();
        lp.gravity = Gravity.TOP | Gravity.START;
        View v = new View(this) {
            @Override public boolean dispatchKeyEvent(KeyEvent e) { return forwardKey(e) || super.dispatchKeyEvent(e); }
            @Override public boolean dispatchGenericMotionEvent(MotionEvent e) { return forwardMotion(e) || super.dispatchGenericMotionEvent(e); }
        };
        try {
            getWindowManager().addView(v, lp);
            anchor = v;
            return true;
        } catch (RuntimeException e) {
            Log.e(DualScreen.TAG, "bottom screen: anchor addView failed", e);
            return false;
        }
    }

    @Override public boolean dispatchKeyEvent(KeyEvent e) { return forwardKey(e) || super.dispatchKeyEvent(e); }
    @Override public boolean dispatchGenericMotionEvent(MotionEvent e) { return forwardMotion(e) || super.dispatchGenericMotionEvent(e); }

    /** Pad input that reached the bottom screen goes to the game (SDL). */
    private static boolean forwardKey(KeyEvent e) {
        if (SDLActivity.mBrokenLibraries) return false;
        try {
            return SDLControllerManager.isDeviceSDLJoystick(e.getDeviceId())
                    && SDLActivity.handleKeyEvent(null, e.getKeyCode(), e, null);
        } catch (RuntimeException | UnsatisfiedLinkError err) {
            return false;
        }
    }

    private static boolean forwardMotion(MotionEvent e) {
        if (SDLActivity.mBrokenLibraries) return false;
        if ((e.getSource() & InputDevice.SOURCE_JOYSTICK) != InputDevice.SOURCE_JOYSTICK) return false;
        try {
            return SDLControllerManager.handleJoystickMotionEvent(e);
        } catch (RuntimeException | UnsatisfiedLinkError err) {
            return false;
        }
    }

    @SuppressWarnings("deprecation")
    private void immersive() {
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
    }
}
