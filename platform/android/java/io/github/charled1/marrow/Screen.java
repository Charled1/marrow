// SPDX-License-Identifier: MPL-2.0
package io.github.charled1.marrow;

import android.app.NativeActivity;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.view.WindowManager;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

/**
 * A game's window that can also ask the player for a file, with the phone's own windows and without a permission.
 * Android answers such a question only to a class. Everything passes through the game's own folder, so an answer
 * still counts when the system has closed the game meanwhile: `file.out` leaves, `file.in` arrives, and `file.told`
 * says what happened. The other half is files.c.
 */
public class Screen extends NativeActivity {
    private static final int GIVE = 7001, TAKE = 7002, MOST = 1 << 16;

    /**
     * With {@code <meta-data android:name="whole_screen" android:value="true"/>} in its manifest a game also fills the strip beside a
     * camera hole. It should then keep its buttons clear of it; see edge.h.
     */
    @Override
    protected void onCreate(Bundle state) {
        if (wholeScreen()) {
            WindowManager.LayoutParams how = getWindow().getAttributes();
            how.layoutInDisplayCutoutMode = Build.VERSION.SDK_INT >= 30
                ? WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS
                : WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            getWindow().setAttributes(how);
        }
        super.onCreate(state);
    }

    private boolean wholeScreen() {
        try {
            Bundle said = getPackageManager().getActivityInfo(getComponentName(), PackageManager.GET_META_DATA).metaData;
            return said != null && said.getBoolean("whole_screen");
        } catch (PackageManager.NameNotFoundException e) { // it is this one
            return false;
        }
    }

    /** Asks where `file.out` should go. Called from files.c. */
    public void give(String name) {
        ask(new Intent(Intent.ACTION_CREATE_DOCUMENT).setType("application/octet-stream").putExtra(Intent.EXTRA_TITLE, name), GIVE);
    }

    /** Asks which file should become `file.in`. Called from files.c. */
    public void take() {
        ask(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*"), TAKE);
    }

    /** Opens a page or a letter in the app the player uses for it. Called from files.c. */
    public void link(String address) {
        try {
            boolean letter = address.startsWith("mailto:");
            if (letter) address = address.replace("{about}", Uri.encode(about()));
            startActivity(new Intent(letter ? Intent.ACTION_SENDTO : Intent.ACTION_VIEW, Uri.parse(address)));
        } catch (RuntimeException e) { // no mail app and no browser
            android.util.Log.w("Marrow", "no app for it");
        }
    }

    private String about() {
        String version = "?";
        try { version = getPackageManager().getPackageInfo(getPackageName(), 0).versionName; } catch (PackageManager.NameNotFoundException e) { /* it is this one */ }
        return version + ", " + Build.MANUFACTURER + " " + Build.MODEL + ", Android " + Build.VERSION.RELEASE;
    }

    private void ask(Intent question, int code) {
        try {
            startActivityForResult(question.addCategory(Intent.CATEGORY_OPENABLE), code);
        } catch (RuntimeException e) { // a phone without a window for files
            tell('2');
        }
    }

    @Override
    protected void onActivityResult(int code, int result, Intent answer) {
        super.onActivityResult(code, result, answer);
        if (code != GIVE && code != TAKE || result != RESULT_OK || answer == null || answer.getData() == null) return;
        Uri where = answer.getData();
        // The file may lie in a cloud.
        new Thread(() -> {
            try {
                if (code == GIVE) write(where); else read(where);
                tell(code == GIVE ? '1' : '3');
            } catch (IOException | RuntimeException e) {
                android.util.Log.w("Marrow", "the chosen file", e);
                tell('2');
            }
        }).start();
    }

    private void write(Uri where) throws IOException {
        byte[] all;
        try (InputStream in = new FileInputStream(new File(getFilesDir(), "file.out"))) { all = all(in); }
        try (OutputStream out = getContentResolver().openOutputStream(where, "wt")) {
            if (out == null) throw new IOException("closed");
            out.write(all);
        }
    }

    private void read(Uri where) throws IOException {
        byte[] all;
        try (InputStream in = getContentResolver().openInputStream(where)) {
            if (in == null) throw new IOException("closed");
            all = all(in);
        }
        try (OutputStream out = new FileOutputStream(new File(getFilesDir(), "file.in"))) { out.write(all); }
    }

    /** Stops one byte after the most a save may have; the game then refuses it. */
    private static byte[] all(InputStream in) throws IOException {
        ByteArrayOutputStream all = new ByteArrayOutputStream();
        byte[] part = new byte[8192];
        int n;
        while (all.size() <= MOST && (n = in.read(part)) > 0) all.write(part, 0, n);
        return all.toByteArray();
    }

    private void tell(char what) {
        File fresh = new File(getFilesDir(), "file.new");
        try (OutputStream out = new FileOutputStream(fresh)) { out.write(what); } catch (IOException e) { return; }
        fresh.renameTo(new File(getFilesDir(), "file.told"));
    }
}
