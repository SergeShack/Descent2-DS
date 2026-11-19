package io.github.sergeshack.descent2ds.probe;

import android.util.Log;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;

/**
 * The bottom screen's SurfaceView, shared by the Presentation and the Activity
 * paths. Its Surface goes to native code, which draws it from the SDL thread
 * with SDL's EGL context; surfaceDestroyed waits for native to let go of it.
 */
final class BottomSurface implements SurfaceHolder.Callback, View.OnTouchListener {
    private final String who;
    private int moves;

    private BottomSurface(String who) { this.who = who; }

    static SurfaceView create(android.content.Context c, String who) {
        SurfaceView sv = new SurfaceView(c);
        BottomSurface cb = new BottomSurface(who);
        sv.getHolder().addCallback(cb);
        sv.setOnTouchListener(cb);
        sv.setFocusable(false);
        return sv;
    }

    @Override public void surfaceCreated(SurfaceHolder h) {
        Log.i(Probe.TAG, "BOTTOM surfaceCreated (" + who + ")");
    }

    @Override public void surfaceChanged(SurfaceHolder h, int format, int w, int hh) {
        Log.i(Probe.TAG, "BOTTOM surfaceChanged (" + who + ") " + w + "x" + hh + " format=" + format);
        Probe.bottomSurfaceChanged(h.getSurface(), w, hh, who);
    }

    @Override public void surfaceDestroyed(SurfaceHolder h) {
        Log.i(Probe.TAG, "BOTTOM surfaceDestroyed (" + who + ")");
        Probe.bottomSurfaceDestroyed(who);
    }

    @Override public boolean onTouch(View v, MotionEvent e) {
        int a = e.getActionMasked();
        float nx = e.getX() / Math.max(1, v.getWidth()), ny = e.getY() / Math.max(1, v.getHeight());
        if (a != MotionEvent.ACTION_MOVE || (moves++ % 20) == 0)
            Log.i(Probe.TAG, "BOTTOM touch " + MotionEvent.actionToString(a) + " x=" + e.getX() + " y=" + e.getY()
                + " n=(" + String.format("%.3f,%.3f", nx, ny) + ") pointers=" + e.getPointerCount()
                + " (" + who + ")");
        Probe.bottomTouch(nx, ny, a, e.getPointerCount());
        return true;
    }
}
