package io.github.sergeshack.descent2ds;

import android.Manifest;
import android.content.Context;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.Environment;
import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

/**
 * Where the game data is, as in OpenMW-DS: the folder is a plain path, kept in
 * the app's preferences and handed to the engine (D2DS_DATA_DIR, read by
 * android_main.cpp, which passes it on as -hogdir). By default it is the app's
 * own folder, Android/data/<package>/files/data/, which needs no permission. A
 * folder anywhere else on the storage (e.g. /sdcard/Descent2) is read with
 * All files access (MANAGE_EXTERNAL_STORAGE, Android 11+) or storage
 * read permission (Android 8-10), which the picker asks for.
 *
 * Configuration, pilots and saves stay in the app's own folder (files/user/)
 * whichever data folder is chosen.
 */
public final class DataFolder {
    private static final String PREFS = "d2ds";
    private static final String KEY = "data_dir";
    /** The files the engine looks for first; one of them is enough to start. */
    private static final String[] HOGS = { "descent2.hog", "d2demo.hog" };

    private DataFolder() {}

    /** The app's own data folder (created if missing, with a README.txt). */
    public static File appFolder(Context c) {
        File base = c.getExternalFilesDir(null);
        if (base == null) base = new File(c.getFilesDir(), "external");
        File d = new File(base, "data");
        if (!d.isDirectory() && !d.mkdirs()) Log.e(DualScreen.TAG, "could not create " + d);
        writeReadme(d);
        return d;
    }

    /** The custom folder the user picked, or null for the app's folder. */
    public static File custom(Context c) {
        String p = prefs(c).getString(KEY, null);
        return p == null || p.isEmpty() ? null : new File(p);
    }

    /** The folder the game reads its data from. */
    public static File current(Context c) {
        File f = custom(c);
        return f != null ? f : appFolder(c);
    }

    /** Saves the folder (null = the app's own folder again). */
    public static void set(Context c, File folder) {
        SharedPreferences.Editor e = prefs(c).edit();
        if (folder == null || isAppFolder(c, folder)) e.remove(KEY);
        else e.putString(KEY, folder.getAbsolutePath());
        e.commit();
        Log.e(DualScreen.TAG, "data folder set to " + current(c));
    }

    public static boolean isAppFolder(Context c, File folder) {
        try {
            return folder.getCanonicalPath().equals(appFolder(c).getCanonicalPath());
        } catch (IOException e) {
            return folder.getAbsolutePath().equals(appFolder(c).getAbsolutePath());
        }
    }

    /** The game file found in the folder (descent2.hog or d2demo.hog, any case), or null. */
    public static String gameFile(File folder) {
        String[] names = folder == null ? null : folder.list();
        if (names == null) return null;
        for (String want : HOGS)
            for (String n : names)
                if (n.equalsIgnoreCase(want)) return n;
        return null;
    }

    /** True if folders outside the app's own can be read. */
    public static boolean hasStorageAccess(Context c) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) return Environment.isExternalStorageManager();
        return c.checkSelfPermission(Manifest.permission.READ_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED;
    }

    /** The roots of the storage volumes (internal storage, SD card), for the folder browser. */
    public static List<File> storageRoots(Context c) {
        List<File> roots = new ArrayList<>();
        for (File f : c.getExternalFilesDirs(null)) {
            if (f == null) continue;
            String p = f.getAbsolutePath();
            int i = p.indexOf("/Android/data/");
            File root = new File(i > 0 ? p.substring(0, i) : p);
            if (!roots.contains(root)) roots.add(root);
        }
        File primary = Environment.getExternalStorageDirectory();
        if (primary != null && !roots.contains(primary)) roots.add(0, primary);
        return roots;
    }

    private static SharedPreferences prefs(Context c) {
        return c.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
    }

    private static final String README =
        "Descent 2 game data goes in this folder.\n"
        + "\n"
        + "From a Descent 2 installation (CD, GOG or Steam) copy:\n"
        + "  descent2.hog  descent2.ham  descent2.s11  descent2.s22\n"
        + "  alien1.pig  alien2.pig  fire.pig  groupa.pig  ice.pig  water.pig\n"
        + "Optional: the movies (*.mvl) and the music. File name case does not matter.\n"
        + "The shareware d2demo.hog / d2demo.pig / d2demo.ham also work.\n"
        + "\n"
        + "The files can also be in a folder of your choice (e.g. /sdcard/Descent2):\n"
        + "pick it on the game data screen, which comes up when no game files are\n"
        + "found, or in Options > Game data folder.\n";

    private static void writeReadme(File dir) {
        File f = new File(dir, "README.txt");
        if (f.exists() || !dir.isDirectory()) return;
        try (FileOutputStream o = new FileOutputStream(f)) {
            o.write(README.getBytes(StandardCharsets.UTF_8));
        } catch (IOException e) {
            Log.e(DualScreen.TAG, "could not write " + f, e);
        }
    }
}
