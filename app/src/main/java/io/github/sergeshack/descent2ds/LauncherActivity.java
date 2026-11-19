package io.github.sergeshack.descent2ds;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.util.Log;

/**
 * Launcher entry: starts the game on the top screen and goes. The icon is
 * often tapped on the bottom launcher, and SDLActivity cannot change display
 * once its native thread runs, so the display is chosen here.
 */
public class LauncherActivity extends Activity {
    @Override protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        @SuppressWarnings("deprecation")
        int here = getWindowManager().getDefaultDisplay().getDisplayId();
        Log.e(DualScreen.TAG, "launcher on display " + here + ", starting the game on " + DualScreen.GAME);
        Intent i = new Intent(this, GameActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        if (getIntent().getExtras() != null) i.putExtras(getIntent().getExtras());
        try {
            startActivity(i, DualScreen.on(DualScreen.GAME));
        } catch (RuntimeException e) {
            Log.e(DualScreen.TAG, "could not start on the top screen, starting here", e);
            startActivity(i);
        }
        finish();
    }
}
