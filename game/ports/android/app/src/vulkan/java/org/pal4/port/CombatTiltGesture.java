package org.pal4.port;

/** Seesaw gesture: lower one screen edge, not a steering-wheel turn. */
final class CombatTiltGesture {
    static final int MIN_DEGREES = 4, MAX_DEGREES = 20, DEFAULT_DEGREES = 10;
    private final double trigger, center;
    private final boolean reversed;
    // Quaternion components and rates arrive as floats. Treat the exact
    // boundary as inclusive even after conversion to radians.
    private static final double EPSILON = 1e-6;
    private static final long MAX_GAP = 250_000_000L;
    private static final long DEBOUNCE = 220_000_000L;
    private long last, nextStep;
    private int displayRotation, latchedSide;
    private double x0, y0, z0, w0, roll;

    static int degrees(int value) {
        return value >= MIN_DEGREES && value <= MAX_DEGREES ? value : DEFAULT_DEGREES;
    }

    CombatTiltGesture(int threshold, boolean reversed) {
        this.reversed = reversed;
        trigger = Math.toRadians(degrees(threshold));
        center = trigger * .4;
    }

    void reset() {
        last = nextStep = 0;
        roll = 0;
        latchedSide = 0;
    }

    // Surface.ROTATION_* counts quarter turns from the natural display.
    // A landscape-native tablet may report 0 rather than 1 or 3.
    void setDisplayRotation(int rotation) {
        if (rotation == displayRotation) return;
        displayRotation = rotation;
        reset();
    }

    // Project onto negative screen-up. Positive means left edge down.
    private double seesaw(double x, double y) {
        switch (displayRotation) {
            case 1: return x;
            case 2: return y;
            case 3: return -x;
            default: return -y;
        }
    }

    // Rotation vector q and -q describe the same orientation. Extract only
    // the screen-vertical twist of inverse(q0) * q in device coordinates.
    int rotation(long time, float x, float y, float z, float w) {
        double norm = x*x + y*y + z*z + w*w;
        if (!(norm > .9 && norm < 1.1)) return 0;
        // A missed batch does not change the neutral pose. Recentring on
        // a tilted sample would turn the return motion into an opposite step.
        if (last == 0) {
            x0 = x; y0 = y; z0 = z; w0 = w;
            last = time;
            return 0;
        }
        if (time <= last) return 0;
        last = time;
        double twist = seesaw(w0*x - x0*w - y0*z + z0*y,
                               w0*y - y0*w - z0*x + x0*z);
        double scalar = w0*w + x0*x + y0*y + z0*z;
        if (Math.abs(scalar) < .5) return 0;
        return step(time, 2 * Math.atan(twist / scalar));
    }

    // Devices without a fused rotation sensor can still provide a calibrated
    // angular rate in rad/s. Never integrate over a pause or stale event.
    int gyro(long time, float x, float y) {
        double rate = seesaw(x, y);
        if (!Double.isFinite(rate) || time <= last) return 0;
        if (last == 0 || time - last > MAX_GAP) {
            // Skip unknown motion without resetting a held gesture.
            last = time;
            return 0;
        }
        if (Math.abs(rate) > .025) roll += rate * (time - last) * 1e-9;
        last = time;
        return step(time, roll);
    }

    private int step(long time, double radians) {
        double angle = Math.abs(radians);
        if (angle <= center + EPSILON) {
            latchedSide = 0;
            return 0; // Re-arm only; the game owns the selected target.
        }
        // Map the raised edge to the target-cycle key. Do this once for
        // both sensors, after accounting for the current display rotation.
        int side = radians > 0 ? 1 : -1;
        // Rapid reversals may cross the entire centre band between samples.
        // The opposite side must still reach its full trigger angle.
        if (side == latchedSide || time < nextStep || angle + EPSILON < trigger) return 0;
        latchedSide = side;
        nextStep = time + DEBOUNCE;
        return reversed ? -side : side;
    }
}
