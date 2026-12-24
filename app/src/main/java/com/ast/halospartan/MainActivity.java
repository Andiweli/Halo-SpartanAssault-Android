package com.ast.halospartan;

import android.app.Activity;
import android.app.ActivityManager;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowManager;
import java.io.File;
import java.util.Locale;

/** Test shell: one surface, the game's own code draws into it. */
public class MainActivity extends Activity implements SurfaceHolder.Callback {
    static native void nInit(String dir, String lang, String country, boolean tablet, int memMb);
    static native void nSurface(Object surface, int w, int h);
    static native void nTouch(int id, int phase, float x, float y);
    static native void nAxes(float lx, float ly, float rx, float ry, float lt, float rt);
    static native void nButton(int button, boolean down);
    static native void nPad(boolean connected);
    static native void nQuiet(boolean quiet);
    static native void nActive(boolean active);
    static native boolean nHome();

    private int width, height;
    private float scaleX = 1, scaleY = 1;
    private boolean padSeen, hatUp, hatDown, hatLeft, hatRight;

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        if (!ImportActivity.done(this)) { // first start: the game files come from the user's own IPA
            startActivity(new android.content.Intent(this, ImportActivity.class));
            finish();
            return;
        }
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON | WindowManager.LayoutParams.FLAG_FULLSCREEN);
        System.loadLibrary("c++_shared");
        System.loadLibrary("hsa");
        File dir = getExternalFilesDir(null);
        boolean tablet = getIntent().getBooleanExtra("tablet", false);
        height = getIntent().getIntExtra("height", 720);
        int mem = 1024;
        if (Build.VERSION.SDK_INT >= 16) {
            ActivityManager.MemoryInfo mi = new ActivityManager.MemoryInfo();
            ((ActivityManager) getSystemService(Context.ACTIVITY_SERVICE)).getMemoryInfo(mi);
            mem = (int) (mi.totalMem >> 20);
        }
        // up to 1 GB: the game's own half-size texture mode for 512 MB devices
        mem = mem < 1100 ? 512 : 1024;
        String lang = getIntent().getStringExtra("lang");
        if ("OUYA".equalsIgnoreCase(Build.MANUFACTURER)) ouyaButtons(dir);
        nQuiet(getIntent().getBooleanExtra("quiet", false));
        nInit(dir.getAbsolutePath(), lang != null ? lang : Locale.getDefault().getLanguage(), Locale.getDefault().getCountry(), tablet, mem);
        SurfaceView v = new SurfaceView(this);
        v.getHolder().addCallback(this);
        setContentView(v);
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice d = InputDevice.getDevice(id);
            if (d != null && (d.getSources() & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD && !d.getName().startsWith("uinput-") && getIntent().getBooleanExtra("pad", true)) pad();
            if (d != null) Log.i("HSA", "input device " + d.getName() + " sources " + Integer.toHexString(d.getSources()));
        }
    }

    /** O, U, Y, A on the OUYA. If that fails the game just shows its own pictures. */
    private static void ouyaButtons(File dir) {
        long t = System.currentTimeMillis();
        try {
            OuyaButtons.prepare(dir, new OuyaButtons.Pictures() {
                @Override public int[] read(File f, int[] size) throws java.io.IOException {
                    BitmapFactory.Options o = new BitmapFactory.Options();
                    o.inScaled = false;
                    o.inPreferredConfig = Bitmap.Config.ARGB_8888;
                    Bitmap b = BitmapFactory.decodeFile(f.getPath(), o);
                    if (b == null) throw new java.io.IOException("not a picture: " + f);
                    int w = size[0] = b.getWidth(), h = size[1] = b.getHeight();
                    int[] px = new int[w * h];
                    b.getPixels(px, 0, w, 0, 0, w, h);
                    b.recycle();
                    return px;
                }
                @Override public void write(File f, int[] px, int w, int h) throws java.io.IOException {
                    Bitmap b = Bitmap.createBitmap(px, w, h, Bitmap.Config.ARGB_8888);
                    java.io.FileOutputStream o = new java.io.FileOutputStream(f);
                    try { if (!b.compress(Bitmap.CompressFormat.PNG, 100, o)) throw new java.io.IOException("cannot write " + f); } finally { o.close(); }
                    b.recycle();
                }
            });
            Log.i("HSA", "OUYA buttons ready after " + (System.currentTimeMillis() - t) + " ms");
        } catch (Exception e) { Log.w("HSA", "OUYA buttons: " + e); }
    }

    private void immersive() {
        if (Build.VERSION.SDK_INT >= 19) getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
            | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
            | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN);
    }
    @Override public void onWindowFocusChanged(boolean f) { super.onWindowFocusChanged(f); if (f) immersive(); }

    @Override public void surfaceCreated(SurfaceHolder h) { }
    @Override public void surfaceChanged(SurfaceHolder h, int f, int w, int hh) {
        if (hh <= 0 || w < hh) return;
        if (width == 0) { // the first size still lacks the area of the system bars: take the whole display
            android.graphics.Point p = new android.graphics.Point(w, hh);
            if (Build.VERSION.SDK_INT >= 19) getWindowManager().getDefaultDisplay().getRealSize(p);
            width = Math.round((float) Math.max(p.x, p.y) * height / Math.min(p.x, p.y) / 2) * 2;
        }
        scaleX = (float) width / w; scaleY = (float) height / hh;
        nSurface(h.getSurface(), width, height);
    }
    @Override public void surfaceDestroyed(SurfaceHolder h) { nSurface(null, 0, 0); }
    private boolean wasPaused;
    @Override protected void onPause() { super.onPause(); if (isFinishing() && width == 0) return; wasPaused = true; Film.background(true); nActive(false); }
    @Override protected void onResume() { super.onResume(); if (wasPaused) { wasPaused = false; Film.background(false); nActive(true); } }

    @Override public boolean onTouchEvent(MotionEvent e) {
        int a = e.getActionMasked(), i = e.getActionIndex();
        if (a == MotionEvent.ACTION_DOWN || a == MotionEvent.ACTION_POINTER_DOWN) touch(e, i, 0);
        else if (a == MotionEvent.ACTION_MOVE) for (int k = 0; k < e.getPointerCount(); k++) touch(e, k, 1);
        else if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_POINTER_UP) touch(e, i, 3);
        else if (a == MotionEvent.ACTION_CANCEL) for (int k = 0; k < e.getPointerCount(); k++) touch(e, k, 4);
        return true;
    }
    private void touch(MotionEvent e, int i, int phase) { nTouch(e.getPointerId(i), phase, e.getX(i) * scaleX, e.getY(i) * scaleY); }

    private static int map(int k) {
        switch (k) {
            case KeyEvent.KEYCODE_BUTTON_A: case KeyEvent.KEYCODE_DPAD_CENTER: case KeyEvent.KEYCODE_ENTER: return 0;
            case KeyEvent.KEYCODE_BUTTON_B: case KeyEvent.KEYCODE_BACK: return 1;
            case KeyEvent.KEYCODE_BUTTON_X: return 2;
            case KeyEvent.KEYCODE_BUTTON_Y: return 3;
            case KeyEvent.KEYCODE_BUTTON_L1: return 4;
            case KeyEvent.KEYCODE_BUTTON_R1: return 5;
            case KeyEvent.KEYCODE_DPAD_UP: return 6;
            case KeyEvent.KEYCODE_DPAD_DOWN: return 7;
            case KeyEvent.KEYCODE_DPAD_LEFT: return 8;
            case KeyEvent.KEYCODE_DPAD_RIGHT: return 9;
            case KeyEvent.KEYCODE_BUTTON_L2: return 10;
            case KeyEvent.KEYCODE_BUTTON_R2: return 11;
            case KeyEvent.KEYCODE_BUTTON_SELECT: return 13;
            case KeyEvent.KEYCODE_BUTTON_START: case KeyEvent.KEYCODE_MENU: return 12;
            default: return -1;
        }
    }
    private void pad() { if (!padSeen) { padSeen = true; nPad(true); } }
    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        int b = map(e.getKeyCode());
        if (b < 0) return super.dispatchKeyEvent(e);
        pad();
        if (b == 1 && e.getAction() == KeyEvent.ACTION_DOWN && e.getRepeatCount() == 0 && nHome()) { quit(); return true; }
        if (e.getRepeatCount() == 0) nButton(b, e.getAction() == KeyEvent.ACTION_DOWN);
        return true;
    }
    /** B in the main menu ends the app. The game saves in onPause, then the process goes: its code cannot be started twice in one process. */
    private boolean quitting;
    private void quit() { Log.i("HSA", "quit from the main menu"); quitting = true; finish(); }
    @Override protected void onDestroy() {
        super.onDestroy();
        if (quitting) new Thread() { @Override public void run() { android.os.SystemClock.sleep(400); android.os.Process.killProcess(android.os.Process.myPid()); } }.start();
    }
    /** Opened from the launcher while a silent test run is still there: with sound again. */
    @Override protected void onNewIntent(android.content.Intent i) { super.onNewIntent(i); nQuiet(i.getBooleanExtra("quiet", false)); }
    private static float dead(float v) { return Math.abs(v) < 0.15f ? 0 : v; }
    private boolean hat(boolean old, boolean now, int b) { if (old != now) nButton(b, now); return now; }
    @Override public boolean onGenericMotionEvent(MotionEvent e) {
        if ((e.getSource() & InputDevice.SOURCE_JOYSTICK) != InputDevice.SOURCE_JOYSTICK) return super.onGenericMotionEvent(e);
        pad();
        float lt = Math.max(e.getAxisValue(MotionEvent.AXIS_LTRIGGER), e.getAxisValue(MotionEvent.AXIS_BRAKE));
        float rt = Math.max(e.getAxisValue(MotionEvent.AXIS_RTRIGGER), e.getAxisValue(MotionEvent.AXIS_GAS));
        nAxes(dead(e.getAxisValue(MotionEvent.AXIS_X)), -dead(e.getAxisValue(MotionEvent.AXIS_Y)), dead(e.getAxisValue(MotionEvent.AXIS_Z)), -dead(e.getAxisValue(MotionEvent.AXIS_RZ)), lt, rt);
        float hx = e.getAxisValue(MotionEvent.AXIS_HAT_X), hy = e.getAxisValue(MotionEvent.AXIS_HAT_Y);
        hatLeft = hat(hatLeft, hx < -0.5f, 8); hatRight = hat(hatRight, hx > 0.5f, 9);
        hatUp = hat(hatUp, hy < -0.5f, 6); hatDown = hat(hatDown, hy > 0.5f, 7);
        return true;
    }
}
