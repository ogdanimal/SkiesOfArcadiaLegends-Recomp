package org.dolphinemu.dolphinemu.skies;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.Process;
import android.os.Vibrator;
import android.os.VibratorManager;
import android.util.Log;
import android.view.InputDevice;
import android.view.InputEvent;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.RelativeLayout;

import org.libsdl.app.SDLActivity;

/**
 * The game in the branded app: the emulator-free host (libskies.so, SDL and Aurora linked in) in a process of its
 * own (":game", AndroidManifest), so Dolphin's libmain.so (the launcher's imports and settings) never shares one with
 * it. SkiesLauncherActivity starts it through SkiesGame with the host's command line in EXTRA_ARGS.
 * <p>
 * SDL runs the native main once per process (a second start in the same process exits), so the process ends with the
 * activity. Closing: Quit game in the in-game menu, or the launcher's ACTION_CLOSE broadcast (before an import, a
 * new disc, ...): both let main return, so the memory card is flushed, then SDL finishes the activity. Back opens the
 * in-game menu, as in the Dolphin build.
 */
public class SkiesGameActivity extends SDLActivity {
  public static final String EXTRA_ARGS = "org.dolphinemu.dolphinemu.skies.GAME_ARGS";
  public static final String ACTION_CLOSE = "org.dolphinemu.dolphinemu.skies.CLOSE_GAME";
  /** The result for the launcher: the in-game menu's Language restart wants the game started again. */
  public static final int RESULT_RESTART = RESULT_FIRST_USER + 1;
  private static final String TAG = "SkiesGame";
  /** After a close request, how long main gets to return before the activity is finished anyway. */
  private static final long CLOSE_TIMEOUT_MS = 10000;

  /** The in-game menu (Back, and the touch controls' menu button). */
  static native void nativeBack();
  static native void nativeThor(boolean active);
  static native int nativeChart(float[] state, int[] pixels, int revision, boolean showing);
  private ThorChart mChart;

  /** A touch no touch control took, at (x, y) as fractions of the screen: true when the in-game menu took it. */
  static native boolean nativeMenuTap(float x, float y);

  // SDL runs main once per process: a start that lands in the process of a game that is still ending (Quit game,
  // then Continue at once) was ended by SDL, without a word. Now a main that still runs gets time to
  // write its card, and this file tells the launcher (SkiesGame.takeStartAgain) to start the game in a new process.
  private static final String START_AGAIN = "skies-start-again";
  private static final long LAST_GAME_MS = 3000;  // Android calls an app hung after 5 s
  private static boolean sProcessUsed = false;

  private void waitForLastGame() {
    Log.w(TAG, "started while the last game is still ending: waiting for it, then again in a new process");
    final Thread last = SDLActivity.mSDLThread;
    if (last != null) {
      SDLActivity.nativeSendQuit();
      try {
        last.join(LAST_GAME_MS);
      } catch (InterruptedException e) {
        Thread.currentThread().interrupt();
      }
      Log.i(TAG, last.isAlive() ? "the last game didn't end in time" : "the last game has ended");
    }
    try {
      java.nio.file.Files.write(new java.io.File(getFilesDir(), START_AGAIN).toPath(), new byte[] {'1'});
    } catch (java.io.IOException e) {
      Log.w(TAG, "couldn't ask for the new start", e);
    }
  }

  private final Handler mHandler = new Handler(Looper.getMainLooper());
  private boolean mClosing = false;
  private boolean mStopped = false;
  private SkiesTouchControls mTouch;

  private final BroadcastReceiver mCloseReceiver = new BroadcastReceiver() {
    @Override
    public void onReceive(Context context, Intent intent) {
      requestClose();
    }
  };

  @Override
  protected String[] getLibraries() {
    return new String[] {"skies"};
  }

  @Override
  protected String[] getArguments() {
    final String[] args = getIntent().getStringArrayExtra(EXTRA_ARGS);
    return args != null ? args : new String[0];
  }

  // The custom GPU driver's crash safeguard (SkiesDriverGuard's marker files; its NativeConfig isn't loaded in
  // this process): the launcher writes PENDING when the game starts with a custom driver; it goes after 30 s
  // for a driver the player kept, and at a normal exit, after which the launcher asks to keep a new driver.
  // A PENDING still there when the launcher comes back reads as a crash, and it goes back to the system driver.
  private static final String DRIVER_PENDING = "skies-driver-boot-pending";
  private static final String DRIVER_KEPT = "skies-driver-kept";
  private static final String DRIVER_SESSION_DONE = "skies-driver-session-done";
  private static final long DRIVER_SURVIVED_MS = 30000;

  private String readMarker(String name) {
    final java.io.File f = new java.io.File(getFilesDir(), name);
    if (!f.isFile())
      return null;
    try {
      return new String(java.nio.file.Files.readAllBytes(f.toPath()), java.nio.charset.StandardCharsets.UTF_8);
    } catch (java.io.IOException e) {
      return null;
    }
  }

  private boolean driverKept(String pending) {
    return pending != null && pending.equals(readMarker(DRIVER_KEPT));
  }

  private void driverCleanExit() {
    final String pending = readMarker(DRIVER_PENDING);
    if (pending == null)
      return;
    new java.io.File(getFilesDir(), DRIVER_PENDING).delete();
    if (!driverKept(pending)) {
      try {
        java.nio.file.Files.write(new java.io.File(getFilesDir(), DRIVER_SESSION_DONE).toPath(),
                                  pending.getBytes(java.nio.charset.StandardCharsets.UTF_8));
      } catch (java.io.IOException e) {
        // the launcher then just won't ask to keep it
      }
    }
  }

  @Override
  protected void onCreate(Bundle savedInstanceState) {
    if (sProcessUsed)
      waitForLastGame();  // super.onCreate then ends this process
    else
      new java.io.File(getFilesDir(), START_AGAIN).delete();
    sProcessUsed = true;
    // For the custom GPU driver (main.cpp LoadCustomGpuDriver): where libadrenotools' hook libraries and the shim
    // are, and the launcher's driver folder (Dolphin's DirectoryInitialization: files/GPUDrivers)
    try {
      android.system.Os.setenv("SKIES_NATIVE_LIB_DIR", getApplicationInfo().nativeLibraryDir, true);
      android.system.Os.setenv("SKIES_GPU_DRIVER_DIR", new java.io.File(getFilesDir(), "GPUDrivers").getPath(), true);
    } catch (android.system.ErrnoException e) {
      Log.w(TAG, "couldn't pass the GPU driver folders", e);
    }
    super.onCreate(savedInstanceState);
    mHandler.postDelayed(() -> {
      final String pending = readMarker(DRIVER_PENDING);
      if (driverKept(pending))
        new java.io.File(getFilesDir(), DRIVER_PENDING).delete();
    }, DRIVER_SURVIVED_MS);
    hideSystemBars();
    // The touch controls over the game's surface (SDL's layout holds it; null when the libraries didn't load)
    if (mLayout != null && !SDLActivity.mBrokenLibraries) {
      if (ThorChart.supported())
        mChart = new ThorChart(this);
      mTouch = new SkiesTouchControls(this);
      mLayout.addView(mTouch, new RelativeLayout.LayoutParams(RelativeLayout.LayoutParams.MATCH_PARENT,
                                                              RelativeLayout.LayoutParams.MATCH_PARENT));
    }
    final IntentFilter filter = new IntentFilter(ACTION_CLOSE);
    // Only the launcher may send it: the sender must hold the app's signature permission (AndroidManifest.xml),
    // and from Android 13 the receiver isn't exported at all
    final String permission = getPackageName() + ".permission.CLOSE_GAME";
    if (Build.VERSION.SDK_INT >= 33) {
      registerReceiver(mCloseReceiver, filter, permission, null, Context.RECEIVER_NOT_EXPORTED);
    } else {
      registerReceiver(mCloseReceiver, filter, permission, null);
    }
  }

  /** Lets main return (SDL's quit event: the host saves its card and shuts down), then SDL finishes this. */
  private void requestClose() {
    if (mClosing) {
      return;
    }
    mClosing = true;
    Log.i(TAG, "close requested");
    SDLActivity.nativeSendQuit();
    mHandler.postDelayed(() -> {
      if (!isFinishing()) {
        Log.w(TAG, "the game didn't end in time");
        finish();
      }
    }, CLOSE_TIMEOUT_MS);
  }

  // The Language restart (main.cpp Restart, on the game's thread just before main returns): the launcher starts
  // the game again once this process has ended.
  public void restartGame() {
    setResult(RESULT_RESTART);
  }

  @Override
  public void onBackPressed() {
    // The in-game menu, as Esc on the desktop (Quit game is in it); not SDL's default, which ends the game
    if (SDLActivity.mBrokenLibraries) {
      super.onBackPressed();
      return;
    }
    Log.i(TAG, "Back: the menu");
    nativeBack();
  }

  // A controller's buttons and sticks: the touch controls step aside until the screen is touched again
  private static boolean FromController(InputEvent event) {
    return (event.getSource() & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD ||
           (event.getSource() & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK;
  }

  @Override
  public boolean dispatchKeyEvent(KeyEvent event) {
    if (mTouch != null && FromController(event) && event.getKeyCode() != KeyEvent.KEYCODE_BACK)
      mTouch.onControllerInput();
    return super.dispatchKeyEvent(event);
  }

  @Override
  public boolean dispatchGenericMotionEvent(MotionEvent event) {
    if (mTouch != null && FromController(event))
      mTouch.onControllerInput();
    return super.dispatchGenericMotionEvent(event);
  }

  @Override
  protected void onPause() {
    if (mChart != null)
      mChart.stop();
    super.onPause();
  }

  @Override
  protected void onResume() {
    super.onResume();
    if (mChart != null)
      mChart.start();
  }

  // To the background: SDL's thread sleeps until the app comes back, and a rumble that is on at that moment would go on
  // for seconds. It is ended here, on Android's thread: from SDL's own (its event watch) the call can wait for ever for
  // the controllers' lock. The game plays on for some pictures after this, hence again a little later.
  @Override
  protected void onStop() {
    super.onStop();
    mStopped = true;
    stillMotors();
    mHandler.postDelayed(this::stillMotors, 100);
    mHandler.postDelayed(this::stillMotors, 500);
  }

  @Override
  protected void onStart() {
    super.onStart();
    mStopped = false;
  }

  /** The device's motor and the controllers', by the objects SDL started them with (Android ends only one's own). */
  private void stillMotors() {
    if (!mStopped)
      return;
    try {
      final Vibrator own = (Vibrator) getSystemService(Context.VIBRATOR_SERVICE);
      if (own != null)
        own.cancel();
      for (int id : InputDevice.getDeviceIds()) {
        final InputDevice device = InputDevice.getDevice(id);
        if (device == null)
          continue;
        if (Build.VERSION.SDK_INT >= 31 /* Android 12 */) {
          final VibratorManager motors = device.getVibratorManager();
          for (int motor : motors.getVibratorIds())
            motors.getVibrator(motor).cancel();
        } else {
          device.getVibrator().cancel();
        }
      }
    } catch (RuntimeException e) {
      Log.w(TAG, "a rumble could not be ended: " + e);
    }
  }

  @Override
  protected void onDestroy() {
    if (mChart != null)
      mChart.destroy();
    if (mTouch != null)
      mTouch.release();
    try {
      unregisterReceiver(mCloseReceiver);
    } catch (IllegalArgumentException e) {
      // not registered (onCreate stopped early)
    }
    super.onDestroy();
    // SDL can't run main a second time in this process: end it with the activity
    if (isFinishing()) {
      driverCleanExit();
      Log.i(TAG, "game ended");
      Process.killProcess(Process.myPid());
    }
  }

  // Immersive from the start: the surface is the whole screen before Aurora sizes its swap chain (resizing it later
  // recreates the EFB and drops the copies that live only on the GPU). A swipe shows the bars for a while.
  @Override
  public void onWindowFocusChanged(boolean hasFocus) {
    super.onWindowFocusChanged(hasFocus);
    if (hasFocus) {
      hideSystemBars();
    } else if (mTouch != null) {
      mTouch.onFocusLost();  // no button stays held
    }
  }

  private void hideSystemBars() {
    final Window window = getWindow();
    window.getAttributes().layoutInDisplayCutoutMode =
        WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
    window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
      window.setDecorFitsSystemWindows(false);
      final WindowInsetsController controller = window.getInsetsController();
      if (controller != null) {
        controller.hide(WindowInsets.Type.systemBars());
        controller.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
      }
    } else {
      window.getDecorView().setSystemUiVisibility(
          View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION |
          View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN |
          View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
    }
  }
}
