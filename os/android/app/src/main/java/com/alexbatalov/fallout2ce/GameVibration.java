package com.alexbatalov.fallout2ce;

import android.content.Context;
import android.media.AudioAttributes;
import android.os.Build;
import android.os.VibrationEffect;
import android.os.Vibrator;

// The device's motor for the game (src/vibration.cc).
final class GameVibration {
    // As a game's: the system's touch feedback setting is about its own
    // buttons, the game has settings of its own.
    private static final AudioAttributes ATTRIBUTES = new AudioAttributes.Builder()
            .setUsage(AudioAttributes.USAGE_GAME)
            .build();

    private GameVibration() {
    }

    // False if there is no motor. 0 ms only asks.
    @SuppressWarnings("deprecation")
    static boolean play(Context context, int milliseconds, int strength) {
        Vibrator vibrator = (Vibrator) context.getSystemService(Context.VIBRATOR_SERVICE);
        if (vibrator == null || !vibrator.hasVibrator()) {
            return false;
        }
        if (milliseconds <= 0) {
            return true;
        }

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            int amplitude = vibrator.hasAmplitudeControl()
                    ? Math.max(1, Math.min(255, strength))
                    : VibrationEffect.DEFAULT_AMPLITUDE;
            vibrator.vibrate(VibrationEffect.createOneShot(milliseconds, amplitude), ATTRIBUTES);
        } else {
            vibrator.vibrate(milliseconds, ATTRIBUTES);
        }
        return true;
    }
}
