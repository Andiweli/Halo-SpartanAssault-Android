package com.ast.halospartan;

import android.graphics.SurfaceTexture;
import android.media.AudioManager;
import android.media.MediaPlayer;
import android.util.Log;
import android.view.Surface;
import java.io.FileInputStream;

/** One film of the game. The static methods are called by the native part, in the thread that draws. */
final class Film implements MediaPlayer.OnPreparedListener, MediaPlayer.OnCompletionListener, MediaPlayer.OnErrorListener, SurfaceTexture.OnFrameAvailableListener {
    static native void nEnd(boolean ok);
    private static Film now;
    private static boolean background;
    private final MediaPlayer player = new MediaPlayer();
    private SurfaceTexture texture;
    private Surface surface;
    private volatile int count;
    private boolean ready, playing = true, over;

    static synchronized void open(String path, int name, boolean quiet) throws Exception {
        close();
        Film f = new Film();
        now = f;
        f.texture = new SurfaceTexture(name);
        f.texture.setOnFrameAvailableListener(f);
        f.surface = new Surface(f.texture);
        FileInputStream in = new FileInputStream(path);
        try { f.player.setDataSource(in.getFD()); } finally { in.close(); }
        f.player.setAudioStreamType(AudioManager.STREAM_MUSIC);
        f.player.setSurface(f.surface);
        if (quiet) f.player.setVolume(0, 0);
        f.player.setOnPreparedListener(f);
        f.player.setOnCompletionListener(f);
        f.player.setOnErrorListener(f);
        f.player.prepareAsync();
    }
    static int frames() { Film f = now; return f == null ? 0 : f.count; }
    static synchronized void update(float[] m) { Film f = now; if (f != null) { f.texture.updateTexImage(); f.texture.getTransformMatrix(m); } }
    static synchronized int time() { Film f = now; return f == null || !f.ready ? 0 : f.player.getCurrentPosition(); }
    static synchronized void play(boolean on) { Film f = now; if (f != null) { f.playing = on; f.apply(); } }
    /** The app goes to the background or comes back. */
    static synchronized void background(boolean on) { background = on; if (now != null) now.apply(); }
    static synchronized void close() {
        Film f = now;
        now = null;
        if (f == null) return;
        f.over = true;
        f.player.release();
        f.surface.release();
        f.texture.release();
    }
    private void apply() {
        if (!ready || over) return;
        boolean on = playing && !background;
        if (on && !player.isPlaying()) player.start();
        else if (!on && player.isPlaying()) player.pause();
    }
    @Override public void onPrepared(MediaPlayer p) { synchronized (Film.class) { if (now == this) { ready = true; apply(); } } }
    @Override public void onCompletion(MediaPlayer p) { end(true); }
    @Override public boolean onError(MediaPlayer p, int what, int extra) { Log.w("HSA", "film error " + what + " " + extra); end(false); return true; }
    private void end(boolean ok) { synchronized (Film.class) { if (now != this || over) return; over = true; } nEnd(ok); }
    @Override public void onFrameAvailable(SurfaceTexture t) { count++; }
}
