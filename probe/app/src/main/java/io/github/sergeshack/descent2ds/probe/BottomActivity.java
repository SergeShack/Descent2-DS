package io.github.sergeshack.descent2ds.probe;

import android.app.Activity;
import android.graphics.PixelFormat;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowManager;

import org.libsdl.app.SDLControllerManager;

/**
 * Bottom screen, path B: an Activity of its own task, started on the bottom
 * display with ActivityOptions.setLaunchDisplayId.
 *
 * Focus rules taken from OpenMW-DS / LBA2-DS (measured on the Duo Lite):
 * the window must be focusable while it comes up (a display with a focused app
 * and no focusable window gets an input ANR), but must not stay focusable or a
 * tap moves focus here and the controller follows. So once focused it adds a
 * 1x1 untouchable panel (focus anchor) and only then sets FLAG_NOT_FOCUSABLE.
 * Pad input that still lands here is logged and relayed to SDL.
 */
public class BottomActivity extends Activity {
    static BottomActivity instance;
    private boolean dropped;
    private View anchor;

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        instance = this;
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON
                | WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL);
        setContentView(BottomSurface.create(this, "activity"));
        immersive();
        Log.i(Probe.TAG, "BOTTOM activity created on display " + getWindowManager().getDefaultDisplay().getDisplayId());
    }

    @Override protected void onDestroy() {
        if (instance == this) instance = null;
        super.onDestroy();
    }

    static void finishIfAny() {
        if (instance != null) instance.finish();
    }

    @Override public void onWindowFocusChanged(boolean has) {
        super.onWindowFocusChanged(has);
        Log.i(Probe.TAG, "BOTTOM activity focus=" + has);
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
            Log.e(Probe.TAG, "BOTTOM no focus anchor; staying focusable");
            return;
        }
        try {
            getWindow().addFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE);
            Log.i(Probe.TAG, "BOTTOM activity now FLAG_NOT_FOCUSABLE (anchor added)");
        } catch (RuntimeException e) {
            dropped = false;
            Log.e(Probe.TAG, "BOTTOM could not drop focusability", e);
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
            @Override public boolean dispatchKeyEvent(KeyEvent e) { return relay(e, "anchor") || super.dispatchKeyEvent(e); }
        };
        try {
            getWindowManager().addView(v, lp);
            anchor = v;
            return true;
        } catch (RuntimeException e) {
            Log.e(Probe.TAG, "BOTTOM addView(anchor) failed", e);
            return false;
        }
    }

    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        return relay(e, "activity") || super.dispatchKeyEvent(e);
    }

    @Override public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if (Probe.isPad(e.getSource())) {
            Log.w(Probe.TAG, "PAD motion reached the BOTTOM " + "activity" + " src=0x" + Integer.toHexString(e.getSource()));
        }
        return super.dispatchGenericMotionEvent(e);
    }

    /** Pad keys that land on the bottom screen: log (focus leak) and hand to SDL. */
    private boolean relay(KeyEvent e, String where) {
        if (!Probe.isPad(e.getSource())) return false;
        Log.w(Probe.TAG, "PAD key reached the BOTTOM " + where + ": " + Probe.key(e));
        try {
            int r = e.getAction() == KeyEvent.ACTION_DOWN
                    ? SDLControllerManager.onNativePadDown(e.getDeviceId(), e.getKeyCode())
                    : SDLControllerManager.onNativePadUp(e.getDeviceId(), e.getKeyCode());
            return r == 0;
        } catch (UnsatisfiedLinkError err) {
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
