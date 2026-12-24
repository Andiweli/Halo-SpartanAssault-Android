package com.ast.halospartan;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.zip.GZIPInputStream;
import java.util.zip.GZIPOutputStream;

/**
 * Button pictures and texts for the OUYA controller: O, U, Y, A in place of A, X, Y, B. Made once from the player's own game files,
 * into the folder "ouya". The game files stay as they are, the native side opens the files of this folder instead (altFiles).
 */
final class OuyaButtons {
    /** Reads and writes the pictures, so that the drawing itself does not depend on Android. */
    interface Pictures { int[] read(File f, int[] size) throws IOException; void write(File f, int[] px, int w, int h) throws IOException; }

    private static final String VERSION = "1", UI = "Scaleform/GFx/vanguard.bootcamp.ui.", TUT = "Scaleform/GFx/tutorial_", TEXTS = "core.BlueResourceiOS.gz";
    // parts of the colour in red, green and blue
    private static final float[] GREEN = {.05f, .78f, .3f}, YELLOW = {1.05f, .98f, -.1f};
    // letters as lines in a box of 1 x 1, NaN lifts the pen
    private static final float N = Float.NaN;
    private static final float[] O = {.3f, 0, .7f, 0, 1, .2f, 1, .8f, .7f, 1, .3f, 1, 0, .8f, 0, .2f, .3f, 0}, U = {0, 0, 0, .8f, .3f, 1, .7f, 1, 1, .8f, 1, 0},
        Y = {0, 0, 0, .2f, .5f, .55f, 1, .2f, 1, 0, N, N, .5f, .55f, .5f, 1}, A = {0, 1, 0, .3f, .3f, 0, .7f, 0, 1, .3f, 1, 1, N, N, 0, .62f, 1, .62f};
    // texts that name a button (the same key in all languages) and the letter in them
    private static final long[] KEY_X = {0xe31b4e0f72507d9dL, 0xe272e2dcaad9dfd6L, 0x1e67a2d83ce79a76L, 0x9994b26e71b73f7cL, 0x942db47463e951caL, 0x95d7e49bec27f3bbL},
        KEY_B = {0x0f10e71a18f861eaL, 0xac2fd328f68707c3L}, KEY_A = {0x756aef07e9fbef16L};

    /** Returns true when the folder is complete. */
    static boolean prepare(File files, Pictures p) throws IOException {
        File out = new File(files, "ouya"), app = new File(files, "Game.app"), ok = new File(out, "ok");
        if (ok.isFile() && new String(all(new FileInputStream(ok)), "UTF-8").equals(VERSION)) return true;
        if (!out.isDirectory() && !out.mkdirs()) throw new IOException("no folder " + out);
        if (ok.exists() && !ok.delete()) throw new IOException("cannot replace " + ok);
        int[] s = new int[2], red = p.read(new File(app, UI + "xbox.A.tga"), s), blue = p.read(new File(app, UI + "xbox.Y.tga"), s);
        int w = s[0], h = s[1];
        if (w != 68 || h != 68) throw new IOException("other pictures than expected");
        p.write(new File(out, "vanguard.bootcamp.ui.xbox.B.tga"), red, w, h); // the red A is there already
        p.write(new File(out, "vanguard.bootcamp.ui.xbox.Y.tga"), recolour(blue, YELLOW), w, h);
        p.write(new File(out, "vanguard.bootcamp.ui.xbox.A.tga"), big(recolour(red, GREEN), w, O), w, h);
        p.write(new File(out, "vanguard.bootcamp.ui.xbox.X.tga"), big(blue.clone(), w, U), w, h);
        // tutorial: single buttons, lit
        for (int i = 0; i < 2; i++) {
            String n = i == 0 ? "I37.tga" : "I3A.tga";
            int[] m = p.read(new File(app, TUT + n), s);
            small(m, s[0], 27, 27, i == 0 ? A : U, 0xff403011, .75f);
            p.write(new File(out, "tutorial_" + n), m, s[0], s[1]);
        }
        // tutorial: the whole controller
        int[] m = p.read(new File(app, TUT + "I24.tga"), s);
        small(m, s[0], 178, 66, U, 0xa000e8fb, .7f); small(m, s[0], 208, 66, A, 0xa000e8fb, .7f); small(m, s[0], 193, 81, O, 0xa000e8fb, .7f);
        p.write(new File(out, "tutorial_I24.tga"), m, s[0], s[1]);
        // settings: overview of the controls
        m = p.read(new File(app, UI + "Controls_Controller_CenterFx.tga"), s);
        small(m, s[0], 275, 134, U, 0xff00f2ff, .7f); small(m, s[0], 320, 133, A, 0xff00f2ff, .7f); small(m, s[0], 297, 156, O, 0xff00f2ff, .7f);
        p.write(new File(out, "vanguard.bootcamp.ui.Controls_Controller_CenterFx.tga"), m, s[0], s[1]);
        texts(new File(app, TEXTS), new File(out, TEXTS));
        FileOutputStream f = new FileOutputStream(ok);
        try { f.write(VERSION.getBytes("UTF-8")); } finally { f.close(); }
        return true;
    }

    private static int[] recolour(int[] px, float[] c) {
        int[] r = new int[px.length];
        for (int i = 0; i < r.length; i++) {
            int v = px[i], a = v >> 16 & 255, g = v >> 8 & 255, b = v & 255, lo = Math.min(a, Math.min(g, b)), d = Math.max(a, Math.max(g, b)) - lo;
            r[i] = v & 0xff000000 | clamp(lo + d * c[0]) << 16 | clamp(lo + d * c[1]) << 8 | clamp(lo + d * c[2]);
        }
        return r;
    }

    /** Menu button: takes the letter out of the disc (its shade depends on the distance from the middle only) and draws another one. */
    private static int[] big(int[] px, int w, float[] letter) {
        final float mid = 33.5f;
        for (int y = 22; y < 46; y++) for (int x = 22; x < 46; x++) {
            double r = Math.sqrt((x - mid) * (x - mid) + (y - mid) * (y - mid));
            if (r > 11) continue;
            // the row through the middle, left of the letter
            double at = Math.min(mid - Math.max(r, 7.5), 26);
            int i = (int) at;
            px[y * w + x] = mix(px[33 * w + i], px[33 * w + i + 1], (float) (at - i));
        }
        int[] base = px.clone();
        for (int y = 22; y < 46; y++) for (int x = 22; x < 46; x++) {
            float d = distance(letter, (x - 30.6f) / 1, (y - 28.8f) / 1, 5.8f, 9.4f);
            int v = base[y * w + x], hi = Math.max(v >> 16 & 255, Math.max(v >> 8 & 255, v & 255));
            float k = hi == 0 ? 1 : 255f / hi;
            int light = v & 0xff000000 | clamp((v >> 16 & 255) * k + 14) << 16 | clamp((v >> 8 & 255) * k + 14) << 8 | clamp((v & 255) * k + 14);
            v = mix(v, light, Math.max(0, Math.min(1, (3.6f - d) / 1.6f)));
            px[y * w + x] = mix(v, 0xff0a0a12, Math.max(0, Math.min(1, 1.5f - d)));
        }
        return px;
    }

    /** Small letter (about 6 x 7 pixels, its corner at x, y): the old one is filled from its left and right edge. */
    private static void small(int[] px, int w, int x, int y, float[] letter, int colour, float half) {
        for (int j = y - 1; j < y + 9; j++) {
            int l = px[j * w + x - 1], r = px[j * w + x + 8];
            for (int i = 0; i < 8; i++) px[j * w + x + i] = mix(l, r, (i + 1) / 9f);
        }
        for (int j = -1; j < 9; j++) for (int i = -1; i < 8; i++) {
            float d = distance(letter, i - .7f, j - .5f, 4.6f, 6f);
            int at = (y + j) * w + x + i;
            px[at] = mix(px[at], colour, Math.max(0, Math.min(1, half + .5f - d)));
        }
    }

    private static float distance(float[] l, float x, float y, float w, float h) {
        float best = 1e9f;
        for (int i = 0; i + 3 < l.length; i += 2) {
            if (l[i] != l[i] || l[i + 2] != l[i + 2]) continue;
            float ax = l[i] * w, ay = l[i + 1] * h, bx = l[i + 2] * w - ax, by = l[i + 3] * h - ay, t = bx * bx + by * by;
            t = t == 0 ? 0 : Math.max(0, Math.min(1, ((x - ax) * bx + (y - ay) * by) / t));
            best = Math.min(best, (float) Math.sqrt((ax + bx * t - x) * (ax + bx * t - x) + (ay + by * t - y) * (ay + by * t - y)));
        }
        return best;
    }

    private static int mix(int a, int b, float t) {
        int r = 0;
        for (int s = 0; s < 32; s += 8) r |= clamp((a >>> s & 255) * (1 - t) + (b >>> s & 255) * t) << s;
        return r;
    }
    private static int clamp(float v) { return v <= 0 ? 0 : v >= 255 ? 255 : (int) (v + .5f); }

    /** The text file: key (8 bytes), length (4 bytes), text. Only single letters change, no length does. */
    private static void texts(File from, File to) throws IOException {
        byte[] d = all(new GZIPInputStream(new FileInputStream(from), 65536));
        int n = change(d, KEY_X, 'X', 'U') + change(d, KEY_B, 'B', 'A') + change(d, KEY_A, 'A', 'O');
        if (n == 0) throw new IOException("no button texts found");
        GZIPOutputStream z = new GZIPOutputStream(new FileOutputStream(to), 65536) { { def.setLevel(1); } };
        try { z.write(d); } finally { z.close(); }
    }

    private static int change(byte[] d, long[] keys, char from, char to) {
        int found = 0;
        for (long key : keys) {
            byte first = (byte) (key >>> 56);
            for (int i = 0; i + 12 < d.length; i++) {
                if (d[i] != first) continue;
                int k = 1;
                while (k < 8 && d[i + k] == (byte) (key >>> 56 - 8 * k)) k++;
                if (k < 8) continue;
                int n = d[i + 8] & 255 | (d[i + 9] & 255) << 8 | (d[i + 10] & 255) << 16 | d[i + 11] << 24, s = i + 12;
                if (n < 2 || n > 2000 || s + n > d.length || d[s + n - 1] != 0) continue;
                for (int j = s; j < s + n - 1; j++) if (d[j] == from && !letter(d, j - 1, s) && !letter(d, j + 1, s)) { d[j] = (byte) to; found++; }
            }
        }
        return found;
    }
    private static boolean letter(byte[] d, int i, int start) {
        if (i < start) return false;
        int c = d[i];
        return c >= 'a' && c <= 'z' || c >= 'A' && c <= 'Z' || c >= '0' && c <= '9' || c == '\'';
    }

    private static byte[] all(InputStream in) throws IOException {
        try {
            ByteArrayOutputStream o = new ByteArrayOutputStream(1 << 21);
            byte[] b = new byte[65536];
            for (int n; (n = in.read(b)) > 0; ) o.write(b, 0, n);
            return o.toByteArray();
        } finally { in.close(); }
    }
}
