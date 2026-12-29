package com.alexbatalov.fallout2ce;

import android.annotation.TargetApi;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;

// Keeps the status and navigation bars off the game. SDL hides them once by
// the window's flags; setting the same flags again does nothing, so bars the
// system leaves shown (some phones do after the display is turned) stayed over
// the game's top. Android 11+, older versions have SDL's flags alone.
class SystemBars {
    // The display's turn has ended by then.
    private static final int TURN_MS = 700;
    private static final int CHECK_MS = 500;
    // Bars that can't be hidden (a desktop mode) are left alone after these.
    private static final int MAX_ATTEMPTS = 3;

    private final Window window;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Runnable afterTurn = this::requestAgain;
    private final Runnable check = this::check;
    private int attempts = 0;

    SystemBars(Window window) {
        this.window = window;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            window.getDecorView().setOnApplyWindowInsetsListener((view, insets) -> {
                if (areShown(insets)) {
                    checkLater();
                } else {
                    attempts = 0;
                }
                return view.onApplyWindowInsets(insets);
            });
        }
    }

    // The game is in front again (after a dialog, another app).
    void focused() {
        attempts = 0;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            hide();
            checkLater();
        }
    }

    // The display is turned. The system may show the bars while the app's
    // side has them hidden: nothing tells that, so they are always asked for
    // again.
    void turned() {
        attempts = 0;
        handler.removeCallbacks(afterTurn);
        handler.postDelayed(afterTurn, TURN_MS);
    }

    void stop() {
        handler.removeCallbacksAndMessages(null);
    }

    private void checkLater() {
        handler.removeCallbacks(check);
        handler.postDelayed(check, CHECK_MS);
    }

    private void check() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R || attempts >= MAX_ATTEMPTS) {
            return;
        }
        WindowInsets insets = window.getDecorView().getRootWindowInsets();
        if (insets != null && areShown(insets)) {
            attempts++;
            requestAgain();
            checkLater();
        }
    }

    // Hiding what is already asked to be hidden is ignored: shown first, in
    // the same frame.
    private void requestAgain() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R || !window.getDecorView().hasWindowFocus()) {
            return;
        }
        WindowInsets insets = window.getDecorView().getRootWindowInsets();
        WindowInsetsController controller = window.getInsetsController();
        if (controller == null || (insets != null && insets.isVisible(WindowInsets.Type.ime()))) {
            return;
        }
        controller.show(WindowInsets.Type.systemBars());
        hide();
    }

    @TargetApi(Build.VERSION_CODES.R)
    private void hide() {
        WindowInsetsController controller = window.getInsetsController();
        if (controller != null) {
            controller.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            controller.hide(WindowInsets.Type.systemBars());
        }
    }

    // Not with the keyboard, which brings the navigation bar with it. Bars
    // swiped in for a moment aren't told as visible.
    @TargetApi(Build.VERSION_CODES.R)
    private static boolean areShown(WindowInsets insets) {
        return !insets.isVisible(WindowInsets.Type.ime())
            && (insets.isVisible(WindowInsets.Type.statusBars()) || insets.isVisible(WindowInsets.Type.navigationBars()));
    }
}
