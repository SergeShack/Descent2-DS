package io.github.sergeshack.descent2ds;

import android.content.Context;
import android.util.Log;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;

/**
 * The bottom screen's SurfaceView. Its Surface goes to the engine
 * (second_screen_bridge.cpp), which draws it from the SDL thread with SDL's
 * own GL context; raw touches go to the engine as normalised coordinates.
 */
final class SecondScreen implements SurfaceHolder.Callback, View.OnTouchListener {
    private SecondScreen() {}

    static native void nSurfaceChanged(android.view.Surface s, int w, int h);
    static native void nSurfaceDestroyed();
    static native void nTouch(float x, float y, int action, int pointers);

    static SurfaceView create(Context c) {
        SurfaceView sv = new SurfaceView(c);
        SecondScreen cb = new SecondScreen();
        sv.getHolder().addCallback(cb);
        sv.setOnTouchListener(cb);
        sv.setFocusable(false);
        return sv;
    }

    @Override public void surfaceCreated(SurfaceHolder h) {}

    @Override public void surfaceChanged(SurfaceHolder h, int format, int w, int hh) {
        Log.e(DualScreen.TAG, "bottom surface " + w + "x" + hh);
        try { nSurfaceChanged(h.getSurface(), w, hh); } catch (UnsatisfiedLinkError e) { Log.e(DualScreen.TAG, "engine not loaded", e); }
    }

    @Override public void surfaceDestroyed(SurfaceHolder h) {
        Log.e(DualScreen.TAG, "bottom surface destroyed");
        try { nSurfaceDestroyed(); } catch (UnsatisfiedLinkError ignored) {}
    }

    @Override public boolean onTouch(View v, MotionEvent e) {
        final int a = e.getActionMasked();
        final int idx = e.getActionIndex();
        // Each finger that goes down or moves is reported with its own position.
        if (a == MotionEvent.ACTION_MOVE) {
            for (int i = 0; i < e.getPointerCount(); i++)
                send(v, e.getX(i), e.getY(i), a, e.getPointerCount());
        } else {
            send(v, e.getX(idx), e.getY(idx), a, e.getPointerCount());
        }
        return true;
    }

    private static void send(View v, float x, float y, int action, int pointers) {
        try {
            nTouch(x / Math.max(1, v.getWidth()), y / Math.max(1, v.getHeight()), action, pointers);
        } catch (UnsatisfiedLinkError ignored) {}
    }
}
