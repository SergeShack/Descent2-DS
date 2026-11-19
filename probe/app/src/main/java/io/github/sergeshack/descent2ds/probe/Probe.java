package io.github.sergeshack.descent2ds.probe;

import android.content.Context;
import android.graphics.Point;
import android.hardware.display.DisplayManager;
import android.util.DisplayMetrics;
import android.util.Log;
import android.view.Display;
import android.view.InputDevice;
import android.view.KeyEvent;

import java.lang.reflect.Method;

/** Shared bits: the log tag, display enumeration, the native entry points. */
final class Probe {
    static final String TAG = "D2DS";

    private Probe() {}

    // ---- native (libmain.so, loaded by SDLActivity) ----
    static native void nBottomSurfaceChanged(android.view.Surface s, int w, int h, String who);
    static native void nBottomSurfaceDestroyed(String who);
    static native void nBottomTouch(float nx, float ny, int action, int pointers);

    static void bottomSurfaceChanged(android.view.Surface s, int w, int h, String who) {
        try { nBottomSurfaceChanged(s, w, h, who); } catch (UnsatisfiedLinkError e) { Log.e(TAG, "native not loaded", e); }
    }
    static void bottomSurfaceDestroyed(String who) {
        try { nBottomSurfaceDestroyed(who); } catch (UnsatisfiedLinkError e) { Log.e(TAG, "native not loaded", e); }
    }
    static void bottomTouch(float nx, float ny, int action, int pointers) {
        try { nBottomTouch(nx, ny, action, pointers); } catch (UnsatisfiedLinkError ignored) {}
    }

    // ---- displays ----
    static String flags(int f) {
        StringBuilder b = new StringBuilder();
        if ((f & Display.FLAG_SUPPORTS_PROTECTED_BUFFERS) != 0) b.append("PROTECTED_BUFFERS|");
        if ((f & Display.FLAG_SECURE) != 0) b.append("SECURE|");
        if ((f & Display.FLAG_PRIVATE) != 0) b.append("PRIVATE|");
        if ((f & Display.FLAG_PRESENTATION) != 0) b.append("PRESENTATION|");
        if ((f & Display.FLAG_ROUND) != 0) b.append("ROUND|");
        if (b.length() == 0) return "0";
        b.setLength(b.length() - 1);
        return b + " (0x" + Integer.toHexString(f) + ")";
    }

    /** Display.getType() is hidden; read it by reflection. */
    static String type(Display d) {
        try {
            Method m = Display.class.getMethod("getType");
            int t = (Integer) m.invoke(d);
            switch (t) {
                case 1: return "INTERNAL";
                case 2: return "EXTERNAL";
                case 3: return "WIFI";
                case 4: return "OVERLAY";
                case 5: return "VIRTUAL";
                default: return "UNKNOWN(" + t + ")";
            }
        } catch (Throwable e) {
            return "n/a";
        }
    }

    static void logDisplays(Context c, String why) {
        DisplayManager dm = (DisplayManager) c.getSystemService(Context.DISPLAY_SERVICE);
        Display[] all = dm.getDisplays();
        Display[] pres = dm.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION);
        StringBuilder presIds = new StringBuilder();
        for (Display p : pres) presIds.append(p.getDisplayId()).append(' ');
        Log.e(TAG, "DISPLAY list (" + why + "): " + all.length + " displays, PRESENTATION category: [" + presIds.toString().trim() + "]");
        for (Display d : all) {
            Point real = new Point();
            d.getRealSize(real);
            DisplayMetrics m = new DisplayMetrics();
            d.getRealMetrics(m);
            Display.Mode mode = d.getMode();
            StringBuilder modes = new StringBuilder();
            for (Display.Mode sm : d.getSupportedModes())
                modes.append(sm.getPhysicalWidth()).append('x').append(sm.getPhysicalHeight())
                     .append('@').append(Math.round(sm.getRefreshRate())).append(' ');
            Log.e(TAG, "DISPLAY id=" + d.getDisplayId()
                    + " name=\"" + d.getName() + "\""
                    + " flags=" + flags(d.getFlags())
                    + " type=" + type(d)
                    + " size=" + real.x + "x" + real.y
                    + " mode=" + mode.getPhysicalWidth() + "x" + mode.getPhysicalHeight() + "@" + mode.getRefreshRate()
                    + " modes=[" + modes.toString().trim() + "]"
                    + " dpi=" + m.densityDpi + " (" + m.xdpi + "x" + m.ydpi + ")"
                    + " rotation=" + d.getRotation()
                    + " state=" + d.getState()
                    + " valid=" + d.isValid());
            Log.e(TAG, "DISPLAY raw id=" + d.getDisplayId() + ": " + d);
        }
    }

    /** The bottom screen: first PRESENTATION display that is not 0, else any non-default one. */
    static Display pickBottom(Context c) {
        DisplayManager dm = (DisplayManager) c.getSystemService(Context.DISPLAY_SERVICE);
        for (Display d : dm.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION))
            if (d.getDisplayId() != Display.DEFAULT_DISPLAY) return d;
        for (Display d : dm.getDisplays())
            if (d.getDisplayId() != Display.DEFAULT_DISPLAY) return d;
        return null;
    }

    static boolean isPad(int source) {
        return (source & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
            || (source & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK
            || (source & InputDevice.SOURCE_DPAD) == InputDevice.SOURCE_DPAD;
    }

    static String key(KeyEvent e) {
        InputDevice dev = e.getDevice();
        return KeyEvent.keyCodeToString(e.getKeyCode())
            + (e.getAction() == KeyEvent.ACTION_DOWN ? " down" : " up")
            + " dev=" + e.getDeviceId() + (dev != null ? " \"" + dev.getName() + "\"" : "")
            + " src=0x" + Integer.toHexString(e.getSource());
    }
}
