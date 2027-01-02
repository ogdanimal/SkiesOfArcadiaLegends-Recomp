// SPDX-License-Identifier: GPL-3.0-or-later
package org.dolphinemu.dolphinemu.skies;

import android.app.Presentation;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.hardware.display.DisplayManager;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.util.Log;
import android.view.Display;
import android.view.View;
import android.view.WindowManager;

/** Read-only chart on the Thor's built-in lower display. The game keeps the controls and focus. */
final class ThorChart implements DisplayManager.DisplayListener, Runnable {
  private static final int WIDTH = 448, HEIGHT = 384, AREA = 128, CELLS = 14 * 12;
  private final SkiesGameActivity owner;
  private final DisplayManager displays;
  private final Handler handler = new Handler(Looper.getMainLooper());
  // Player or ship x/y/heading, then (sailing only) number of known places, cover mask, then place coordinates
  private final float[] state = new float[4 + CELLS + 2 * 29];
  private final int[] pixels = new int[WIDTH * HEIGHT];
  private final Bitmap chart = Bitmap.createBitmap(WIDTH, HEIGHT, Bitmap.Config.ARGB_8888);
  // Negative revisions carry two square layers in the same transfer buffer.
  private final Bitmap ground = Bitmap.createBitmap(AREA, AREA, Bitmap.Config.ARGB_8888);
  private final Bitmap detail = Bitmap.createBitmap(AREA, AREA, Bitmap.Config.ARGB_8888);
  private int revision;
  private boolean active;
  private Display lower;
  private Presentation window;
  private ChartView view;

  static boolean supported() {
    return "AYN".equalsIgnoreCase(Build.MANUFACTURER) && "AYN Thor".equalsIgnoreCase(Build.MODEL);
  }

  ThorChart(SkiesGameActivity owner) {
    this.owner = owner;
    displays = owner.getSystemService(DisplayManager.class);
    SkiesGameActivity.nativeThor(true);
  }

  private Display findLower() {
    // An HDMI or cast target can also accept a Presentation. Never select the first display by default.
    Display match = null;
    Display primary = owner.getWindow().getDecorView().getDisplay();
    if (primary == null || primary.getDisplayId() != Display.DEFAULT_DISPLAY)
      return null;
    for (Display d : displays.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION)) {
      int required = Display.FLAG_PRESENTATION | Display.FLAG_SECURE | Display.FLAG_SUPPORTS_PROTECTED_BUFFERS;
      if (!d.isValid() || d.getState() != Display.STATE_ON || d.getDisplayId() == Display.DEFAULT_DISPLAY || !"Screen-2".equals(d.getName())
          || (d.getFlags() & (required | Display.FLAG_PRIVATE)) != required)
        continue;
      Display.Mode mode = d.getMode();
      int w = mode.getPhysicalWidth(), h = mode.getPhysicalHeight();
      if (Math.min(w, h) != 1080 || Math.max(w, h) != 1240)
        continue;
      if (match != null)
        return null;
      match = d;
    }
    return match;
  }

  void start() {
    if (active)
      return;
    active = true;
    displays.registerDisplayListener(this, handler);
    handler.post(this);
  }

  void stop() {
    active = false;
    handler.removeCallbacks(this);
    displays.unregisterDisplayListener(this);
    close();
    lower = null;
  }

  void destroy() {
    stop();
    SkiesGameActivity.nativeThor(false);
  }

  private void close() {
    if (window != null) {
      SkiesGameActivity.nativeChart(state, pixels, revision, false);
      window.dismiss();
    }
    window = null;
    view = null;
  }

  private void refresh() {
    if (!active)
      return;
    lower = null;
    handler.removeCallbacks(this);
    handler.post(this);
  }
  @Override public void onDisplayAdded(int id) { refresh(); }
  @Override public void onDisplayRemoved(int id) { refresh(); }
  @Override public void onDisplayChanged(int id) { refresh(); }

  @Override public void run() {
    if (!active)
      return;
    if (lower == null || !lower.isValid() || lower.getState() != Display.STATE_ON)
      lower = findLower();
    if (window != null && (!window.isShowing() || lower == null ||
        window.getDisplay().getDisplayId() != lower.getDisplayId()))
      close();
    int next = lower == null ? 0 :
        SkiesGameActivity.nativeChart(state, pixels, revision, window != null && view.presenting());
    if (next == 0) {
      close();
    } else {
      if (revision != next) {
        if (next < 0) {
          ground.setPixels(pixels, 0, AREA, 0, 0, AREA, AREA);
          detail.setPixels(pixels, AREA * AREA, AREA, 0, 0, AREA, AREA);
        } else {
          chart.setPixels(pixels, 0, WIDTH, 0, 0, WIDTH, HEIGHT);
        }
        revision = next;
      }
      if (window == null) {
        try {
          window = new Presentation(owner, lower);
          window.getWindow().addFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE |
                                      WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE);
          view = new ChartView(window.getContext());
          window.setContentView(view);
          window.show();
          Log.i("ThorChart", "Map on display " + lower.getDisplayId());
        } catch (WindowManager.InvalidDisplayException | WindowManager.BadTokenException | SecurityException e) {
          Log.w("ThorChart", "Lower display unavailable", e);
          close();
          lower = null;
          handler.postDelayed(this, 2000);
          return;
        }
      }
      view.postInvalidateOnAnimation();
    }
    handler.postDelayed(this, lower == null ? 1000 : next == 0 ? 150 : 33);
  }

  private final class ChartView extends View {
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    private long lastDraw;
    private int drawnRevision;

    boolean presenting() {
      return isShown() && drawnRevision == revision && SystemClock.uptimeMillis() - lastDraw < 150;
    }

    private final Path ship = new Path();
    private final RectF bounds = new RectF(0, 0, WIDTH, HEIGHT);
    private final RectF square = new RectF(0, 0, AREA, AREA);

    ChartView(Context context) {
      super(context);
      setBackgroundColor(Color.rgb(33, 24, 16));
      ship.moveTo(0, -10);
      ship.lineTo(6, 6);
      ship.lineTo(0, 4);
      ship.lineTo(-6, 6);
      ship.close();
    }

    @Override protected void onDraw(Canvas canvas) {
      super.onDraw(canvas);
      boolean local = revision < 0;
      RectF rect = local ? square : bounds;
      float scale = Math.min(getWidth() / (rect.width() + 4f), getHeight() / (rect.height() + 4f));
      canvas.save();
      canvas.translate((getWidth() - scale * rect.width()) / 2f, (getHeight() - scale * rect.height()) / 2f);
      canvas.scale(scale, scale);
      paint.setStyle(Paint.Style.FILL);
      paint.setColor(Color.WHITE);
      if (local) {
        canvas.drawBitmap(ground, null, square, paint);
        canvas.drawBitmap(detail, null, square, paint);
      } else {
        drawWorld(canvas);
      }
      canvas.translate(state[0], state[1]);
      canvas.rotate(-state[2] * (360f / 65536));
      if (local)
        canvas.scale(.65f, .65f);
      paint.setColor(0xffdd2715);
      canvas.drawPath(ship, paint);
      paint.setStyle(Paint.Style.STROKE);
      paint.setStrokeWidth(1.25f);
      paint.setColor(0xfffff5dd);
      canvas.drawPath(ship, paint);
      canvas.restore();
      drawnRevision = revision;
      lastDraw = SystemClock.uptimeMillis();
    }

    private void drawWorld(Canvas canvas) {
      canvas.drawBitmap(chart, null, bounds, paint);
      // Draw opaque parchment before markers. Overlap the edges to prevent seams at fractional scales.
      for (int i = 0; i < CELLS; i++) {
        if (state[4 + i] == 0)
          continue;
        int x = i % 14 * 32, y = i / 14 * 32;
        paint.setColor(0xffd6be96);
        canvas.drawRect(x - .5f, y - .5f, x + 32.5f, y + 32.5f, paint);
        paint.setColor(0xffaa8455);
        paint.setStrokeWidth(.5f);
        paint.setStyle(Paint.Style.STROKE);
        canvas.drawRect(x, y, x + 32, y + 32, paint);
        paint.setStyle(Paint.Style.FILL);
      }
      for (int i = 0; i < (int) state[3]; i++) {
        int j = 4 + CELLS + 2 * i;
        paint.setColor(0xfffff0cc);
        canvas.drawCircle(state[j], state[j + 1], 4, paint);
        paint.setColor(0xff922917);
        canvas.drawCircle(state[j], state[j + 1], 2.8f, paint);
      }
    }
  }
}
