package com.ast.halospartan;

import android.annotation.TargetApi;
import android.app.Activity;
import android.content.Intent;
import android.graphics.Color;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.ParcelFileDescriptor;
import android.util.Log;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;
import java.io.File;
import java.util.ArrayList;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Locale;

/** First start: finds or asks for the IPA (iOS version 1.1.1) and lets the native importer store the game files. */
public class ImportActivity extends Activity {
    static native void nStart(int fd, String dir);
    static native int nResult();
    static native int nPermille();
    private static final int RUNNING = 1;
    private static boolean started;

    private final Handler handler = new Handler();
    private LinearLayout box;
    private ProgressBar bar;
    private TextView status;
    private View first;

    /** The file is written last. Its number is the storage format: raised when the importer changes, then the game files are read in again. */
    static boolean done(Activity a) {
        byte[] b = new byte[32];
        try {
            java.io.FileInputStream in = new java.io.FileInputStream(new File(a.getExternalFilesDir(null), "import.ok"));
            try { int n = in.read(b); return n > 0 && new String(b, 0, n, "US-ASCII").trim().endsWith(" " + FORMAT); } finally { in.close(); }
        } catch (java.io.IOException e) { return false; }
    }
    private static final int FORMAT = 2; // the same number as in import.cpp

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON | WindowManager.LayoutParams.FLAG_FULLSCREEN);
        System.loadLibrary("c++_shared");
        System.loadLibrary("hsa");
        box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setGravity(Gravity.CENTER);
        int p = dp(32);
        box.setPadding(p, p, p, p);
        ScrollView s = new ScrollView(this);
        s.setFillViewport(true);
        s.setFocusable(false); // no focus frame around the page while the bar runs
        s.setBackgroundColor(Color.rgb(2, 16, 24));
        s.addView(box, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        setContentView(s);
        if (started && nResult() == RUNNING) showProgress(); else search();
    }

    private int dp(int v) { return Math.round(v * getResources().getDisplayMetrics().density); }
    private TextView text(String t, int size, int colour) {
        TextView v = new TextView(this);
        v.setText(t);
        v.setTextColor(colour);
        v.setTextSize(TypedValue.COMPLEX_UNIT_SP, size);
        v.setGravity(Gravity.CENTER);
        v.setPadding(0, dp(6), 0, dp(6));
        box.addView(v, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        return v;
    }
    private static GradientDrawable plate(int fill, int line) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(fill);
        d.setStroke(3, line);
        return d;
    }
    @SuppressWarnings("deprecation")
    private Button button(String t, final Runnable r) {
        Button v = new Button(this);
        v.setText(t);
        v.setTextColor(Color.BLACK);
        v.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18);
        StateListDrawable d = new StateListDrawable();
        GradientDrawable on = plate(Color.rgb(255, 208, 96), Color.rgb(210, 150, 30));
        d.addState(new int[] {android.R.attr.state_pressed}, on);
        d.addState(new int[] {android.R.attr.state_focused}, on);
        d.addState(new int[] {}, plate(Color.rgb(130, 240, 250), Color.rgb(0, 200, 220)));
        v.setBackgroundDrawable(d);
        v.setPadding(dp(16), dp(10), dp(16), dp(10));
        v.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View x) { r.run(); } });
        LinearLayout.LayoutParams l = new LinearLayout.LayoutParams(dp(460), ViewGroup.LayoutParams.WRAP_CONTENT);
        l.topMargin = dp(10);
        box.addView(v, l);
        return v;
    }

    /** Folders an IPA is usually put in, without asking for a permission: own folder, shared storage and USB drives where they are readable. */
    private List<File> find() {
        LinkedHashSet<File> roots = new LinkedHashSet<File>();
        roots.add(getExternalFilesDir(null));
        roots.add(Environment.getExternalStorageDirectory());
        roots.add(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS));
        for (String m : new String[] {"/mnt/usbdrive", "/mnt/usb_storage", "/storage"}) {
            roots.add(new File(m));
            File[] sub = new File(m).listFiles();
            if (sub != null) for (File f : sub) if (f.isDirectory()) { roots.add(f); roots.add(new File(f, "Download")); }
        }
        List<File> r = new ArrayList<File>();
        LinkedHashSet<String> seen = new LinkedHashSet<String>();
        for (File d : roots) {
            File[] l = d == null ? null : d.listFiles();
            if (l != null) for (File f : l) if (f.isFile() && f.getName().toLowerCase(Locale.ROOT).endsWith(".ipa") && seen.add(f.getName() + f.length())) r.add(f);
        }
        return r;
    }
    private void search() {
        box.removeAllViews();
        text(getString(R.string.import_title), 26, Color.rgb(0, 230, 240));
        text(getString(R.string.import_searching), 18, Color.WHITE);
        new Thread() { @Override public void run() {
            final List<File> l = find();
            handler.post(new Runnable() { @Override public void run() { choose(l, 0); } });
        } }.start();
    }
    private void choose(List<File> found, int error) {
        if (isFinishing()) return;
        box.removeAllViews();
        text(getString(R.string.import_title), 26, Color.rgb(0, 230, 240));
        if (error != 0) {
            int id = getResources().getIdentifier("import_error_" + error, "string", getPackageName());
            text(getString(id != 0 ? id : R.string.import_error_6), 18, Color.rgb(255, 140, 110));
        }
        boolean picker = Build.VERSION.SDK_INT >= 19 && pickIntent().resolveActivity(getPackageManager()) != null;
        if (found.isEmpty()) text(getString(picker ? R.string.import_pick : R.string.import_copy), 18, Color.WHITE);
        else text(getString(R.string.import_found), 18, Color.WHITE);
        first = null;
        for (final File f : found) {
            Button x = button(f.getName(), new Runnable() { @Override public void run() { start(f); } });
            if (first == null) first = x;
        }
        if (picker) {
            Button x = button(getString(R.string.import_choose), new Runnable() { @Override public void run() { startActivityForResult(pickIntent(), 1); } });
            if (first == null) first = x;
        }
        Button again = button(getString(R.string.import_again), new Runnable() { @Override public void run() { search(); } });
        if (first == null) first = again;
        first.requestFocus();
    }
    @TargetApi(19) private static Intent pickIntent() { return new Intent("android.intent.action.OPEN_DOCUMENT").addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"); }
    @Override protected void onActivityResult(int q, int r, Intent i) {
        if (q != 1 || r != RESULT_OK || i == null || i.getData() == null) return;
        try {
            Uri u = i.getData();
            start(getContentResolver().openFileDescriptor(u, "r"));
        } catch (Exception e) { Log.w("HSA", "file not opened", e); choose(find(), 9); }
    }
    private void start(File f) {
        try { start(ParcelFileDescriptor.open(f, ParcelFileDescriptor.MODE_READ_ONLY)); }
        catch (Exception e) { Log.w("HSA", "file not opened", e); choose(find(), 6); }
    }
    private void start(ParcelFileDescriptor f) {
        started = true;
        nStart(f.detachFd(), getExternalFilesDir(null).getAbsolutePath());
        showProgress();
    }
    private void showProgress() {
        box.removeAllViews();
        first = null;
        text(getString(R.string.import_title), 26, Color.rgb(0, 230, 240));
        text(getString(R.string.import_running), 18, Color.WHITE);
        bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        bar.setMax(1000);
        box.addView(bar, new LinearLayout.LayoutParams(dp(460), dp(28)));
        status = text("", 20, Color.rgb(255, 208, 96));
        handler.post(tick);
    }
    private final Runnable tick = new Runnable() { @Override public void run() {
        int r = nResult();
        if (r == RUNNING) {
            bar.setProgress(nPermille());
            status.setText(nPermille() / 10 + " %");
            handler.postDelayed(this, 400);
        } else if (isFinishing()) return;
        else if (r == 0 && done(ImportActivity.this)) {
            startActivity(new Intent(ImportActivity.this, MainActivity.class));
            finish();
        } else choose(find(), r == 0 ? 6 : r);
    } };

    /** The buttons of a controller work like the enter key, B goes back. */
    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        int k = e.getKeyCode();
        if (k == KeyEvent.KEYCODE_BUTTON_A || k == KeyEvent.KEYCODE_BUTTON_START) {
            View f = getCurrentFocus();
            if (e.getAction() == KeyEvent.ACTION_UP) {
                if (f instanceof Button) f.performClick();
                else if (first != null) first.requestFocus(); // after a touch nothing is selected yet
            }
            return true;
        }
        if (k == KeyEvent.KEYCODE_BUTTON_B) { if (e.getAction() == KeyEvent.ACTION_UP) onBackPressed(); return true; }
        return super.dispatchKeyEvent(e);
    }
    /** An import keeps running in the background. */
    @Override public void onBackPressed() { if (nResult() == RUNNING) moveTaskToBack(true); else super.onBackPressed(); }
    @Override protected void onDestroy() { super.onDestroy(); handler.removeCallbacks(tick); }
}
