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
    static native void nTouch(int action, int pointers, float x0, float y0, float x1, float y1);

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
        // The first two pointers of every event, normalised; the engine does the gestures.
        final float w = Math.max(1, v.getWidth()), h = Math.max(1, v.getHeight());
        final int n = e.getPointerCount();
        int a = e.getActionMasked();
        float x0 = e.getX(0) / w, y0 = e.getY(0) / h;
        float x1 = n > 1 ? e.getX(1) / w : x0, y1 = n > 1 ? e.getY(1) / h : y0;
        if (a == MotionEvent.ACTION_POINTER_DOWN || a == MotionEvent.ACTION_POINTER_UP) {
            // put the pointer that went down/up first, so a dot is drawn where it is
            final int i = e.getActionIndex();
            if (i > 0) { x0 = e.getX(i) / w; y0 = e.getY(i) / h; }
        }
        try { nTouch(a, n, x0, y0, x1, y1); } catch (UnsatisfiedLinkError ignored) {}
        return true;
    }
}
