package io.github.sergeshack.descent2ds;

import android.Manifest;
import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.res.ColorStateList;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.Settings;
import android.util.Log;
import android.util.TypedValue;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ListView;
import android.widget.TextView;

import java.io.File;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

/**
 * The game data screen: shows which folder the game reads its data from and
 * lets the user pick another one with a folder browser (as in OpenMW-DS: a
 * plain-path browser over the storage, with All files access, and a folder is
 * only taken if it holds the game files). It comes up at launch when no game
 * files are found, and from the engine's Options menu (GameActivity.openDataFolder).
 * Gamepad: D-pad moves, A chooses, B goes back.
 */
public class DataFolderActivity extends Activity {
    private static final int REQ_READ = 1;
    private static final int COL_BG = 0xff101418, COL_TEXT = 0xffe8e8e8, COL_DIM = 0xff9aa4ad,
            COL_OK = 0xff7fdc7f, COL_WARN = 0xffffb050, COL_FOCUS = 0xffff9c2a;

    private boolean fromGame, waitingForAccess, changed;
    private TextView folderView, stateView, noteView, pathView, hereView;
    private Button start, choose, useApp, quit, useHere, cancel;
    private LinearLayout mainPanel, browserPanel;
    private ListView list;
    private File dir;               // the browser's folder; null = the list of storage volumes
    private final List<File> entries = new ArrayList<>();
    private ArrayAdapter<String> adapter;

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        fromGame = GameActivity.instance != null;
        setContentView(build());
        immersive();
        refresh();
        Log.e(DualScreen.TAG, "game data screen" + (fromGame ? " (from the game)" : "") + ", folder " + DataFolder.current(this));
    }

    @Override protected void onResume() {
        super.onResume();
        immersive();
        if (waitingForAccess) {
            waitingForAccess = false;
            if (DataFolder.hasStorageAccess(this)) openBrowser();
            else note("All files access is off, so only the app's own folder can be used.", COL_WARN);
        }
        refresh();
    }

    // ---- main panel ----

    private void refresh() {
        File cur = DataFolder.current(this);
        boolean custom = DataFolder.custom(this) != null;
        boolean access = !custom || DataFolder.hasStorageAccess(this);
        String hog = access ? DataFolder.gameFile(cur) : null;
        folderView.setText(cur.getAbsolutePath() + (custom ? "" : "\n(the app's own folder)"));
        if (hog != null) state("Game files found (" + hog + ").", COL_OK);
        else if (!access) state("The app may not read this folder: choose it again to allow access.", COL_WARN);
        else state("No Descent 2 game files in this folder.", COL_WARN);
        useApp.setVisibility(custom ? View.VISIBLE : View.GONE);
        start.setVisibility(fromGame ? View.GONE : View.VISIBLE);
        start.setEnabled(hog != null);
        quit.setText(fromGame ? "Back to the game" : "Quit");
        if (fromGame && changed)
            note("The game uses the new folder from its next start: quit Descent 2 from its main menu and start it again.", COL_TEXT);
        else if (noteView.getText().length() == 0 && hog == null)
            note("Copy the game files (descent2.hog, descent2.ham, the *.pig files and descent2.s11 / .s22, "
                    + "or the demo's d2demo.*) into the folder above, or into a folder of your own "
                    + "(e.g. /sdcard/Descent2) and choose it.", COL_DIM);
        if (browserPanel.getVisibility() != View.VISIBLE) {
            View f = getCurrentFocus();
            if (f == null || !f.isEnabled() || f.getVisibility() != View.VISIBLE)
                (start.isEnabled() && start.getVisibility() == View.VISIBLE ? start : choose).requestFocus();
        }
    }

    private void startGame() {
        Intent i = new Intent(this, GameActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        if (getIntent().getExtras() != null) i.putExtras(getIntent().getExtras());
        try {
            startActivity(i, DualScreen.on(DualScreen.GAME));
        } catch (RuntimeException e) {
            startActivity(i);
        }
        finish();
    }

    private void chooseFolder() {
        if (DataFolder.hasStorageAccess(this)) {
            openBrowser();
            return;
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            note("To read a folder outside its own, the app needs All files access. "
                    + "Turn it on in the settings page that opens now, then come back.", COL_TEXT);
            waitingForAccess = true;
            Uri pkg = Uri.parse("package:" + getPackageName());
            try {
                startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, pkg));
            } catch (ActivityNotFoundException e) {
                try {
                    startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
                } catch (ActivityNotFoundException e2) {
                    waitingForAccess = false;
                    note("This device has no settings page for All files access.", COL_WARN);
                }
            }
        } else {
            requestPermissions(new String[] { Manifest.permission.READ_EXTERNAL_STORAGE }, REQ_READ);
        }
    }

    @Override public void onRequestPermissionsResult(int req, String[] perms, int[] res) {
        if (req != REQ_READ) return;
        if (res.length > 0 && res[0] == PackageManager.PERMISSION_GRANTED) openBrowser();
        else note("Without storage access only the app's own folder can be used.", COL_WARN);
    }

    private void choose(File folder) {
        File before = DataFolder.current(this);
        DataFolder.set(this, folder);
        changed |= !before.equals(DataFolder.current(this));
        noteView.setText("");
        refresh();
    }

    // ---- folder browser ----

    private void openBrowser() {
        File cur = DataFolder.custom(this);
        File startAt = cur != null && cur.isDirectory() ? cur : Environment.getExternalStorageDirectory();
        noteView.setText("");
        mainPanel.setVisibility(View.GONE);
        browserPanel.setVisibility(View.VISIBLE);
        show(startAt);
    }

    private void closeBrowser() {
        browserPanel.setVisibility(View.GONE);
        mainPanel.setVisibility(View.VISIBLE);
        choose.requestFocus();
    }

    private void show(File folder) {
        dir = folder;
        entries.clear();
        List<String> labels = new ArrayList<>();
        List<File> roots = DataFolder.storageRoots(this);
        if (folder == null) {
            for (int i = 0; i < roots.size(); i++) {
                entries.add(roots.get(i));
                labels.add((i == 0 ? "Internal storage" : "Storage " + roots.get(i).getName()) + "   " + roots.get(i));
            }
            pathView.setText("Storage");
            here(null);
        } else {
            entries.add(roots.contains(folder) ? null : folder.getParentFile());
            labels.add(".. (up)");
            File[] subs = folder.listFiles(File::isDirectory);
            if (subs != null) {
                Arrays.sort(subs, (a, c) -> a.getName().compareToIgnoreCase(c.getName()));
                for (File s : subs) {
                    if (s.getName().startsWith(".")) continue;
                    entries.add(s);
                    labels.add(s.getName() + "/");
                }
            }
            pathView.setText(folder.getAbsolutePath());
            here(DataFolder.gameFile(folder));
        }
        adapter.clear();
        adapter.addAll(labels);
        list.setSelection(0);
        // a folder with the game files: straight to "Use this folder" (D-pad up goes back to the list)
        if (useHere.isEnabled()) useHere.requestFocus();
        else list.requestFocus();
    }

    private void here(String hog) {
        boolean ok = hog != null;
        useHere.setEnabled(ok);
        list.setNextFocusDownId(ok ? useHere.getId() : cancel.getId());
        if (dir == null) hereView.setText("Pick a storage volume.");
        else if (ok) hereView.setText("Game files here (" + hog + "): \"Use this folder\" takes it.");
        else hereView.setText("No descent2.hog or d2demo.hog in this folder.");
        hereView.setTextColor(ok ? COL_OK : COL_DIM);
    }

    // ---- input ----

    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        // gamepad A / B as select / back, also where Android has no fallback for them
        int k = e.getKeyCode();
        if (k == KeyEvent.KEYCODE_BUTTON_A) return super.dispatchKeyEvent(remap(e, KeyEvent.KEYCODE_DPAD_CENTER));
        if (k == KeyEvent.KEYCODE_BUTTON_B) return super.dispatchKeyEvent(remap(e, KeyEvent.KEYCODE_BACK));
        return super.dispatchKeyEvent(e);
    }

    private static KeyEvent remap(KeyEvent e, int code) {
        return new KeyEvent(e.getDownTime(), e.getEventTime(), e.getAction(), code, e.getRepeatCount(),
                e.getMetaState(), e.getDeviceId(), e.getScanCode(), e.getFlags(), e.getSource());
    }

    @SuppressWarnings("deprecation")
    @Override public void onBackPressed() {
        if (browserPanel.getVisibility() == View.VISIBLE) closeBrowser();
        else super.onBackPressed();
    }

    // ---- layout ----

    private View build() {
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(COL_BG);
        int pad = dp(32);
        root.setPadding(pad, dp(24), pad, dp(24));

        TextView title = text(28, COL_TEXT);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        title.setText("Descent 2 DS: game data folder");
        root.addView(title);

        mainPanel = vertical();
        folderView = text(22, COL_TEXT);
        stateView = text(20, COL_OK);
        noteView = text(18, COL_DIM);
        mainPanel.addView(gap(folderView, 16));
        mainPanel.addView(gap(stateView, 8));
        mainPanel.addView(gap(noteView, 16));
        LinearLayout row = horizontal();
        start = button("Start game", v -> startGame());
        choose = button("Choose folder…", v -> chooseFolder());
        useApp = button("Use the app's folder", v -> choose(null));
        quit = button("Quit", v -> finish());
        row.addView(start);
        row.addView(choose);
        row.addView(useApp);
        row.addView(quit);
        mainPanel.addView(gap(row, 24));
        root.addView(mainPanel, new LinearLayout.LayoutParams(-1, -2));

        browserPanel = vertical();
        browserPanel.setVisibility(View.GONE);
        pathView = text(22, COL_TEXT);
        hereView = text(18, COL_DIM);
        browserPanel.addView(gap(pathView, 12));
        browserPanel.addView(gap(hereView, 4));
        list = new ListView(this);
        list.setDivider(null);
        list.setSelector(focusDrawable(0x00000000, 0xff2a3440));
        list.setItemsCanFocus(false);
        adapter = new ArrayAdapter<String>(this, android.R.layout.simple_list_item_1) {
            @Override public View getView(int pos, View v, ViewGroup parent) {
                TextView t = (TextView) super.getView(pos, v, parent);
                t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
                t.setTextColor(COL_TEXT);
                t.setPadding(dp(12), dp(8), dp(12), dp(8));
                return t;
            }
        };
        list.setAdapter(adapter);
        list.setOnItemClickListener((p, v, pos, id) -> {
            if (pos < entries.size()) show(entries.get(pos));
        });
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, 0, 1f);
        lp.topMargin = dp(8);
        browserPanel.addView(list, lp);
        LinearLayout brow = horizontal();
        useHere = button("Use this folder", v -> { choose(dir); closeBrowser(); });
        cancel = button("Cancel", v -> closeBrowser());
        brow.addView(useHere);
        brow.addView(cancel);
        // down from the list lands on "Use this folder" when it can be used, else on "Cancel"
        useHere.setId(View.generateViewId());
        cancel.setId(View.generateViewId());
        list.setId(View.generateViewId());
        useHere.setNextFocusUpId(list.getId());
        cancel.setNextFocusUpId(list.getId());
        browserPanel.addView(gap(brow, 8));
        root.addView(browserPanel, new LinearLayout.LayoutParams(-1, 0, 1f));
        return root;
    }

    private LinearLayout vertical() {
        LinearLayout l = new LinearLayout(this);
        l.setOrientation(LinearLayout.VERTICAL);
        return l;
    }

    private LinearLayout horizontal() {
        LinearLayout l = new LinearLayout(this);
        l.setOrientation(LinearLayout.HORIZONTAL);
        return l;
    }

    private TextView text(int sp, int color) {
        TextView t = new TextView(this);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, sp);
        t.setTextColor(color);
        return t;
    }

    private <T extends View> T gap(T v, int topDp) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-2, -2);
        lp.topMargin = dp(topDp);
        v.setLayoutParams(lp);
        return v;
    }

    private Button button(String label, View.OnClickListener l) {
        Button b = new Button(this);
        b.setText(label);
        b.setAllCaps(false);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
        b.setTextColor(new ColorStateList(new int[][] { { -android.R.attr.state_enabled }, {} },
                new int[] { 0xff5a636b, COL_TEXT }));
        b.setBackground(focusDrawable(0xff26303a, 0xff3a4855));
        b.setPadding(dp(24), dp(12), dp(24), dp(12));
        b.setStateListAnimator(null);
        b.setOnClickListener(l);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-2, -2);
        lp.rightMargin = dp(16);
        b.setLayoutParams(lp);
        return b;
    }

    /** Fill colour, a lighter one when pressed, an orange frame when focused (gamepad). */
    private StateListDrawable focusDrawable(int fill, int pressed) {
        StateListDrawable s = new StateListDrawable();
        s.addState(new int[] { android.R.attr.state_pressed }, rect(pressed, COL_FOCUS));
        s.addState(new int[] { android.R.attr.state_focused }, rect(fill == 0 ? pressed : fill, COL_FOCUS));
        s.addState(new int[] { android.R.attr.state_selected }, rect(pressed, COL_FOCUS));
        s.addState(new int[] {}, rect(fill, 0));
        return s;
    }

    private GradientDrawable rect(int fill, int frame) {
        GradientDrawable g = new GradientDrawable();
        g.setColor(fill);
        g.setCornerRadius(dp(6));
        if (frame != 0) g.setStroke(dp(3), frame);
        return g;
    }

    private void state(String s, int color) { stateView.setText(s); stateView.setTextColor(color); }

    private void note(String s, int color) { noteView.setText(s); noteView.setTextColor(color); }

    private int dp(int v) { return Math.round(v * getResources().getDisplayMetrics().density); }

    @SuppressWarnings("deprecation")
    private void immersive() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            getWindow().setDecorFitsSystemWindows(false);
            WindowInsetsController c = getWindow().getInsetsController();
            if (c != null) {
                c.hide(WindowInsets.Type.systemBars());
                c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                    | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_FULLSCREEN);
        }
    }

    static void open(Context c) {
        Intent i = new Intent(c, DataFolderActivity.class);
        if (!(c instanceof Activity)) i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        try {
            c.startActivity(i, DualScreen.on(DualScreen.GAME));
        } catch (RuntimeException e) {
            c.startActivity(i);
        }
    }
}
