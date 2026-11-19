package io.github.sergeshack.descent2ds.probe;

import android.app.Presentation;
import android.content.Context;
import android.os.Bundle;
import android.view.Display;
import android.view.KeyEvent;
import android.util.Log;
import android.view.WindowManager;

/** Bottom screen, path A: a Presentation holding the SurfaceView. */
final class BottomPresentation extends Presentation {
    BottomPresentation(Context outer, Display display) {
        super(outer, display);
    }

    @Override protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        setContentView(BottomSurface.create(getContext(), "presentation"));
    }

    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        if (Probe.isPad(e.getSource()))
            Log.w(Probe.TAG, "PAD key reached the BOTTOM presentation: " + Probe.key(e));
        return super.dispatchKeyEvent(e);
    }
}
