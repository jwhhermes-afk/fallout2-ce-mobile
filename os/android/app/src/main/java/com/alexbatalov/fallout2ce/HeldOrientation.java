package com.alexbatalov.fallout2ce;

// Upright or sideways, by the degrees of OrientationEventListener: decided
// near one of them only and held there a moment, so the screen doesn't turn
// back and forth on the way or by a short swing. Lying flat, half way or
// upside down it stays as it was.
final class HeldOrientation {
    static final int UNKNOWN = -1;
    static final int SIDEWAYS = 0;
    static final int UPRIGHT = 1;

    // To either side of a position's own angle.
    private static final int NEAR_DEGREES = 25;
    private static final long HOLD_MS = 350;

    private final boolean naturallyUpright;
    private int current = UNKNOWN;
    private int next = UNKNOWN;
    private long nextSince;

    HeldOrientation(boolean naturallyUpright) {
        this.naturallyUpright = naturallyUpright;
    }

    // The sensor's new angle (it tells changes only). [degrees]: clockwise
    // from the natural position, negative - unknown (lying flat).
    synchronized void turned(int degrees, long now) {
        settle(now);
        int position = position(degrees);
        if (position == UNKNOWN || position == current) {
            next = UNKNOWN;
        } else if (position != next) {
            next = position;
            nextSince = now;
        }
    }

    synchronized int current(long now) {
        settle(now);
        return current;
    }

    private void settle(long now) {
        if (next != UNKNOWN && now - nextSince >= HOLD_MS) {
            current = next;
            next = UNKNOWN;
        }
    }

    private int position(int degrees) {
        if (degrees < 0) {
            return UNKNOWN;
        }
        // A device naturally sideways is upright turned either way: which one
        // is its top isn't told.
        int fromNatural = Math.min(degrees % 180, 180 - degrees % 180);
        boolean natural = fromNatural <= NEAR_DEGREES;
        boolean across = fromNatural >= 90 - NEAR_DEGREES;
        if (!natural && !across) {
            return UNKNOWN;
        }
        if (naturallyUpright && natural && degrees > 90 && degrees < 270) {
            return UNKNOWN;
        }
        return natural == naturallyUpright ? UPRIGHT : SIDEWAYS;
    }
}
