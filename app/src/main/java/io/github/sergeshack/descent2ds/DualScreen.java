package io.github.sergeshack.descent2ds;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.ActivityOptions;
import android.content.Context;
import android.content.Intent;
import android.hardware.display.DisplayManager;
import android.os.Bundle;
import android.os.SystemClock;
import android.util.Log;
import android.view.Display;

/**
 * Display bookkeeping for the Retroid Pocket Duo Lite, ported from LBA2-DS
 * (GameActivity / Displays), where it was found on this same device:
 *
 * - the game lives on display 0 (top, 1920x1080); the bottom panel (1280x960)
 *   is the display Android lists in the PRESENTATION category;
 * - Android may move the game's task to the other display (e.g. when the icon
 *   is tapped on the bottom launcher): {@link #returnToGameDisplayIfMoved};
 * - the bottom-screen companion activity is (re)launched until it is actually
 *   up, since a refused start is silent: {@link #ensureCompanion};
 * - HOME pressed on the bottom screen sends the companion away and, after the
 *   post-home app-switch lock, it cannot be relaunched; so the game goes home
 *   too: {@link #onCompanionBackgrounded}.
 *
 * Stage 1 runs single-screen: no companion class is set, so ensureCompanion is
 * a no-op. Stage 2 sets {@link #companionClass} and reports the companion's
 * state through {@link #setCompanionStarted}.
 */
public final class DualScreen {
    static final String TAG = "D2DS";
    public static final int GAME = Display.DEFAULT_DISPLAY;

    /** Stage 2: the bottom-screen Activity. Null = single screen. */
    public static volatile Class<? extends Activity> companionClass;
    private static volatile boolean companionStarted;

    private final Activity game;
    private long gameDisplayRequestAt;

    public DualScreen(Activity game) { this.game = game; }

    public static Display companion(Context c) {
        DisplayManager dm = (DisplayManager) c.getSystemService(Context.DISPLAY_SERVICE);
        if (dm == null) return null;
        for (Display d : dm.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION))
            if (d.getDisplayId() != GAME) return d;
        return null;
    }

    public static Bundle on(int displayId) {
        return ActivityOptions.makeBasic().setLaunchDisplayId(displayId).toBundle();
    }

    public static void setCompanionStarted(boolean started) { companionStarted = started; }

    @SuppressWarnings("deprecation")
    private boolean onGameDisplay() {
        return game.getWindowManager().getDefaultDisplay().getDisplayId() == GAME;
    }

    private boolean gone() { return game.isFinishing() || game.isDestroyed(); }

    public void returnToGameDisplayIfMoved(String reason) {
        if (gone() || onGameDisplay()) return;
        long now = SystemClock.uptimeMillis();
        if (now - gameDisplayRequestAt < 2000) return;
        gameDisplayRequestAt = now;
        ActivityManager am = game.getSystemService(ActivityManager.class);
        if (am == null) return;
        for (ActivityManager.AppTask t : am.getAppTasks()) {
            try {
                if (t.getTaskInfo().taskId != game.getTaskId()) continue;
                Log.e(TAG, "game is on another display; moving it back (" + reason + ")");
                Intent i = new Intent(game, game.getClass()).addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP);
                t.startActivity(game, i, on(GAME));
            } catch (RuntimeException e) {
                Log.e(TAG, "could not move the game back", e);
            }
            return;
        }
    }

    /** Moves the system's focus from the bottom screen to the game's. */
    public void focusGame() {
        if (gone() || !onGameDisplay()) return;
        ActivityManager am = game.getSystemService(ActivityManager.class);
        if (am == null) return;
        for (ActivityManager.AppTask t : am.getAppTasks()) {
            try {
                if (t.getTaskInfo().taskId != game.getTaskId()) continue;
                Log.e(TAG, "taking the focus for the keyboard");
                t.moveToFront();
            } catch (RuntimeException e) {
                Log.e(TAG, "could not take the focus", e);
            }
            return;
        }
    }

    /** Call from onResume / onConfigurationChanged (posted), with stopped = the activity's stop state. */
    public void ensureCompanion(String reason, boolean stopped) { ensureCompanion(reason, stopped, 0); }

    private void ensureCompanion(String reason, boolean stopped, int attempt) {
        Class<? extends Activity> cls = companionClass;
        if (cls == null || gone() || stopped || !onGameDisplay() || companionStarted) return;
        Display target = companion(game);
        if (target == null) {
            Log.e(TAG, "no second display; single screen");
            return;
        }
        if (attempt >= 5) {
            Log.e(TAG, "gave up bringing the bottom screen up (" + reason + ")");
            return;
        }
        Log.e(TAG, "starting the bottom screen on display " + target.getDisplayId() + " (" + reason + ", try " + (attempt + 1) + ")");
        try {
            game.startActivity(new Intent(game, cls).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK), on(target.getDisplayId()));
        } catch (RuntimeException e) {
            Log.e(TAG, "bottom screen launch failed", e);
        }
        game.getWindow().getDecorView().postDelayed(() -> ensureCompanion(reason, stopped, attempt + 1), 600);
    }

    /** Call from the companion's onStop (not finishing): HOME on the bottom screen sends the game home too. */
    public void onCompanionBackgrounded(boolean gameStopped) {
        game.getWindow().getDecorView().postDelayed(() -> {
            if (gone() || gameStopped || companionStarted) return;
            Log.e(TAG, "bottom screen sent home; sending the game home too");
            try { game.moveTaskToBack(true); } catch (RuntimeException ignored) {}
        }, 400);
    }
}
