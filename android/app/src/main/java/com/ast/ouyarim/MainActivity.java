package com.ast.ouyarim;

import android.app.Activity;
import android.media.AudioManager;
import android.media.MediaPlayer;
import android.os.Bundle;
import android.os.Environment;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowManager;
import android.widget.FrameLayout;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;

/** Shows the game's surface and passes the controller on; the game itself is native. */
public class MainActivity extends Activity implements SurfaceHolder.Callback {
    static { System.loadLibrary("ouyarim"); }

    static native void nativeStart(String writeDir, String pakDir);
    static native void nativeSurface(Surface surface);
    static native void nativeIntro(boolean on);
    static native void nativePause(boolean paused);
    static native void nativeButton(int mask, boolean down);
    static native void nativeAxes(float lx, float ly, float rx, float ry);

    private static final int SELECT = 1, START = 8, UP = 0x10, RIGHT = 0x20, DOWN = 0x40, LEFT = 0x80, L = 0x100, R = 0x200,
            SPRINT = 0x400, SHOUT = 0x800, // OSK_BTN_EXT_L2 / OSK_BTN_EXT_R2 (game/settings.h)
            TRIANGLE = 0x1000, CIRCLE = 0x2000, CROSS = 0x4000, SQUARE = 0x8000;

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON | WindowManager.LayoutParams.FLAG_FULLSCREEN);
        SurfaceView v = new SurfaceView(this);
        v.getHolder().setFixedSize(960, 544);
        v.getHolder().addCallback(this);
        FrameLayout root = new FrameLayout(this);
        root.addView(v);
        setContentView(root);
        File write = new File(Environment.getExternalStorageDirectory(), "ouyaRim");
        write.mkdirs();
        File pak = pakFolder(new File("/mnt/usbdrive"), write);
        // The film before the title (intro.mp4, made by the player from the original's BGS_Logo.bik): it runs while the game loads.
        File intro = new File(pak, "intro.mp4");
        if (!intro.isFile()) intro = new File(write, "intro.mp4");
        if (!shown && intro.isFile() && !new File(write, "script.txt").exists()) playIntro(root, intro);
        shown = true;
        nativeStart(write.getPath(), pak.getPath());
    }

    /** The game data on the USB drive: "ouyaRim-1.5.0" goes before "ouyaRim", so that new data can lie beside the old. */
    private static File pakFolder(File usb, File none) {
        int[] best = null;
        File pak = new File(usb, "ouyaRim");
        String[] names = usb.list();
        for (String n : names != null ? names : new String[0]) {
            if (!n.matches("ouyaRim-\\d{1,3}\\.\\d{1,3}\\.\\d{1,3}") || !new File(usb, n + "/actors.osk").isFile()) continue;
            String[] t = n.substring(8).split("\\.");
            int[] v = {Integer.parseInt(t[0]), Integer.parseInt(t[1]), Integer.parseInt(t[2])};
            if (best == null || v[0] != best[0] ? best == null || v[0] > best[0] : v[1] != best[1] ? v[1] > best[1] : v[2] > best[2]) {
                best = v;
                pak = new File(usb, n);
            }
        }
        return pak.isDirectory() ? pak : none;
    }

    private static boolean shown; // once a start: the game itself outlives the activity
    private SurfaceView film; // while the intro is there
    private MediaPlayer player;

    private void playIntro(FrameLayout root, final File f) {
        nativeIntro(true); // the title waits for it
        film = new SurfaceView(this);
        film.setZOrderMediaOverlay(true); // over the game's surface
        film.getHolder().addCallback(new SurfaceHolder.Callback() {
            @Override public void surfaceCreated(SurfaceHolder h) {
                if (film == null || player != null) return;
                player = new MediaPlayer();
                try {
                    FileInputStream in = new FileInputStream(f); // the media server itself may not read the USB drive
                    try { player.setDataSource(in.getFD()); } finally { in.close(); }
                    player.setAudioStreamType(AudioManager.STREAM_MUSIC);
                    player.setDisplay(h);
                    player.setOnPreparedListener(new MediaPlayer.OnPreparedListener() {
                        @Override public void onPrepared(MediaPlayer m) { if (m == player) m.start(); }
                    });
                    player.setOnCompletionListener(new MediaPlayer.OnCompletionListener() {
                        @Override public void onCompletion(MediaPlayer m) { endIntro(); }
                    });
                    player.setOnErrorListener(new MediaPlayer.OnErrorListener() {
                        @Override public boolean onError(MediaPlayer m, int what, int extra) { endIntro(); return true; }
                    });
                    player.prepareAsync();
                } catch (IOException | RuntimeException e) { endIntro(); } // not a film: on without it
            }
            @Override public void surfaceChanged(SurfaceHolder h, int format, int w, int hgt) { }
            @Override public void surfaceDestroyed(SurfaceHolder h) { endIntro(); }
        });
        root.addView(film);
    }

    /** Over, skipped, broken, or the player went to the system's menu. */
    private void endIntro() {
        if (film == null) return;
        SurfaceView v = film;
        film = null;
        if (player != null) player.release();
        player = null;
        v.setVisibility(View.GONE);
        nativeIntro(false);
    }

    @Override protected void onResume() { super.onResume(); nativePause(false); }
    @Override protected void onPause() { endIntro(); nativePause(true); super.onPause(); }

    @Override public void surfaceCreated(SurfaceHolder h) { }
    @Override public void surfaceChanged(SurfaceHolder h, int format, int w, int hgt) { nativeSurface(h.getSurface()); }
    @Override public void surfaceDestroyed(SurfaceHolder h) { nativeSurface(null); }

    private static int button(int key) {
        switch (key) {
            case KeyEvent.KEYCODE_BUTTON_A: case KeyEvent.KEYCODE_DPAD_CENTER: case KeyEvent.KEYCODE_ENTER: return CROSS;   // O
            case KeyEvent.KEYCODE_BUTTON_B: case KeyEvent.KEYCODE_BACK: return CIRCLE;                                       // A
            case KeyEvent.KEYCODE_BUTTON_X: return SQUARE;                                                                   // U
            case KeyEvent.KEYCODE_BUTTON_Y: return TRIANGLE;                                                                 // Y
            case KeyEvent.KEYCODE_BUTTON_L2: return L;        // left hand
            case KeyEvent.KEYCODE_BUTTON_R2: return R;        // right hand
            case KeyEvent.KEYCODE_BUTTON_L1: return SPRINT;   // in menus the same as L2 / R2 (main_android.c)
            case KeyEvent.KEYCODE_BUTTON_R1: return SHOUT;
            case KeyEvent.KEYCODE_BUTTON_THUMBL: case KeyEvent.KEYCODE_BUTTON_SELECT: return SELECT;
            case KeyEvent.KEYCODE_BUTTON_THUMBR: case KeyEvent.KEYCODE_BUTTON_START: case KeyEvent.KEYCODE_MENU: return START;
            case KeyEvent.KEYCODE_DPAD_UP: return UP;
            case KeyEvent.KEYCODE_DPAD_DOWN: return DOWN;
            case KeyEvent.KEYCODE_DPAD_LEFT: return LEFT;
            case KeyEvent.KEYCODE_DPAD_RIGHT: return RIGHT;
            default: return 0;
        }
    }

    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        int m = button(e.getKeyCode());
        if (m == 0) return super.dispatchKeyEvent(e);
        if (film != null) { // any button skips the intro
            if (e.getAction() == KeyEvent.ACTION_DOWN && e.getRepeatCount() == 0) endIntro();
            return true;
        }
        if (e.getAction() == KeyEvent.ACTION_DOWN) { if (e.getRepeatCount() == 0) nativeButton(m, true); }
        else if (e.getAction() == KeyEvent.ACTION_UP) nativeButton(m, false);
        return true;
    }

    @Override public boolean onGenericMotionEvent(MotionEvent e) {
        if ((e.getSource() & InputDevice.SOURCE_CLASS_JOYSTICK) == 0 || e.getAction() != MotionEvent.ACTION_MOVE)
            return super.onGenericMotionEvent(e);
        nativeAxes(e.getAxisValue(MotionEvent.AXIS_X), -e.getAxisValue(MotionEvent.AXIS_Y),
                e.getAxisValue(MotionEvent.AXIS_Z), -e.getAxisValue(MotionEvent.AXIS_RZ));
        return true;
    }
}
