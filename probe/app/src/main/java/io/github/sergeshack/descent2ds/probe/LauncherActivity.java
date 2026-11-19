package io.github.sergeshack.descent2ds.probe;

import android.app.Activity;
import android.app.ActivityOptions;
import android.content.Intent;
import android.os.Bundle;
import android.util.Log;
import android.view.Display;

/** Starts {@link ProbeActivity} on the top screen (display 0), passing the extras through. */
public class LauncherActivity extends Activity {
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        Display here = getWindowManager().getDefaultDisplay();
        Log.e(Probe.TAG, "launcher on display " + here.getDisplayId() + ", starting probe on 0");
        Intent i = new Intent(this, ProbeActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        if (getIntent().getExtras() != null) i.putExtras(getIntent().getExtras());
        try {
            startActivity(i, ActivityOptions.makeBasic().setLaunchDisplayId(Display.DEFAULT_DISPLAY).toBundle());
        } catch (RuntimeException e) {
            Log.e(Probe.TAG, "could not start on display 0, starting here", e);
            startActivity(i);
        }
        finish();
    }
}
