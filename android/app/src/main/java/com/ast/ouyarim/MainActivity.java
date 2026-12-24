package com.ast.ouyarim;

import android.app.Activity;
import android.os.Bundle;
import android.os.Environment;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.WindowManager;
import java.io.File;

/** Shows the game's surface and passes the controller on; the game itself is native. */
public class MainActivity extends Activity implements SurfaceHolder.Callback {
    static { System.loadLibrary("ouyarim"); }

    static native void nativeStart(String writeDir, String pakDir);
    static native void nativeSurface(Surface surface);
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
        setContentView(v);
        File write = new File(Environment.getExternalStorageDirectory(), "ouyaRim");
        write.mkdirs();
        File pak = new File("/mnt/usbdrive/ouyaRim");
        if (!pak.isDirectory()) pak = new File("/mnt/usbdrive/ouyaSky"); // its name before the port was renamed
        if (!pak.isDirectory()) pak = write;
        nativeStart(write.getPath(), pak.getPath());
    }

    @Override protected void onResume() { super.onResume(); nativePause(false); }
    @Override protected void onPause() { nativePause(true); super.onPause(); }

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
