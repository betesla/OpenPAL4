package org.pal4.port;

public final class CombatTiltGestureContract {
    private CombatTiltGesture g;
    private boolean reversed;
    private long time = 1_000_000_000L;

    private void expect(int actual, int expected) {
        if (reversed && Math.abs(expected) == 1) expected = -expected;
        if (actual != expected) throw new AssertionError("expected " + expected + ", got " + actual);
    }
    private int sample(double degrees, int sign) {
        double a = Math.toRadians(degrees) / 2;
        return g.rotation(time += 20_000_000L, (float)Math.sin(a)*sign, 0, 0, (float)Math.cos(a)*sign);
    }
    private void run(boolean reversed) {
        this.reversed = reversed;
        expect(CombatTiltGesture.DEFAULT_DEGREES, 10);
        for (int invalid : new int[]{-1, 0, 3, 21, Integer.MAX_VALUE})
            expect(CombatTiltGesture.degrees(invalid), 10);
        for (int threshold = 4; threshold <= 20; threshold++) {
            g = new CombatTiltGesture(threshold, reversed);
            g.setDisplayRotation(1);
            expect(sample(0, 1), 0);
            expect(sample(threshold - .1, 1), 0);
            expect(sample(threshold, 1), 1);
            time += 500_000_000L; // Batch gap while tilted must not shift the neutral pose.
            expect(sample(threshold + 1, -1), 0);
            expect(sample(threshold * .5, 1), 0);
            expect(sample(threshold, 1), 0);
            expect(sample(0, 1), 0);
            expect(sample(-threshold + .1, 1), 0);
            expect(sample(-threshold, -1), -1);
            expect(sample(0, 1), 0);
            g.reset();
            expect(g.gyro(time+=20_000_000L,0,0),0);
            float rate = (float)Math.toRadians(threshold)*10;
            expect(g.gyro(time+=100_000_000L,rate,0),1);
            expect(g.gyro(time+=500_000_000L,rate,0),0);
            expect(g.gyro(time+=100_000_000L,-rate,0),0);
            expect(g.gyro(time+=100_000_000L,-rate,0),-1);
        }
        g = new CombatTiltGesture(CombatTiltGesture.DEFAULT_DEGREES, reversed);
        // Lower left / raise right => next (+1); lower right => previous (-1).
        // Android rotation 0/180 (landscape tablet) and 90/270 (phone).
        // A Z turn with no seesaw must never change the selected target.
        int[] dx = {0, 1, 0, -1}, dy = {-1, 0, 1, 0};
        for (int rotation = 0; rotation < 4; rotation++) {
            g.setDisplayRotation(rotation);
            expect(g.rotation(time+=20_000_000L,0,0,0,1),0);
            expect(g.rotation(time+=20_000_000L,0,0,.5f,.8660254f),0);
            float x = dx[rotation] * .08715574f, y = dy[rotation] * .08715574f;
            expect(g.rotation(time+=20_000_000L,x,y,0,.9961947f),1);
            expect(g.rotation(time+=300_000_000L,0,0,0,1),0);
            expect(g.rotation(time+=20_000_000L,-x,-y,0,.9961947f),-1);
            g.reset();
            expect(g.gyro(time+=20_000_000L,0,0),0);
            expect(g.gyro(time+=100_000_000L,dx[rotation]*2,dy[rotation]*2),1);
            expect(g.gyro(time+=100_000_000L,-dx[rotation]*2,-dy[rotation]*2),0);
            expect(g.gyro(time+=130_000_000L,-dx[rotation]*2,-dy[rotation]*2),-1);
        }
        g.setDisplayRotation(1);
        // Neutral grip pitched 45 degrees, then local X by +10 (q0 * qx).
        expect(g.rotation(time+=20_000_000L,0,.38268343f,0,.92387953f),0);
        expect(g.rotation(time+=20_000_000L,.08052141f,.38122721f,-.03335306f,.92036389f),1);
        expect(g.rotation(time+=300_000_000L,-.08052141f,.38122721f,.03335306f,.92036389f),-1);
        for (int home : new int[]{0, 90, -90, 173}) {
            g.reset();
            expect(sample(home, 1), 0);
            expect(sample(home+9, 1), 0);
            expect(sample(home+10, -1), 1);
            for(int i=0;i<60;i++)expect(sample(home+16, 1), 0);
            expect(sample(home+6, 1), 0);
            expect(sample(home+13, 1), 0);
            expect(sample(home+3, 1), 0);
            expect(sample(home-15, 1), -1);
            expect(sample(home, 1), 0);
            expect(sample(home-15, 1), 0); // debounce
            time += 500_000_000L;
            g.reset(); // A new selection session establishes a new neutral pose.
            expect(sample(home+22, 1), 0);
            expect(sample(home+22, 1), 0);
        }
        g.reset();
        expect(sample(0, 1), 0);
        expect(g.rotation(time+=20_000_000L,0,0,.5f,.8660254f),0); // steering
        expect(g.rotation(time+=20_000_000L, 0,.5f,0,.8660254f),0);
        expect(g.rotation(time+=20_000_000L, 0,0,Float.NaN,0),0);
        expect(g.rotation(time-20_000_100L, 0,0,.5f,.8660254f),0);
        g.reset();
        for(int i=0;i<100;i++)expect(g.gyro(time+=20_000_000L,.02f,0),0);
        expect(g.gyro(time+=100_000_000L,2.5f,0),1);
        for(int i=0;i<30;i++)expect(g.gyro(time+=20_000_000L,0,0),0);
        expect(g.gyro(time+=100_000_000L,-2.5f,0),0);
        expect(g.gyro(time+=100_000_000L,-2.5f,0),-1);
        expect(g.gyro(time+=500_000_000L,5,0),0);
        System.out.println("Combat tilt gesture: rotation vector and gyro passed, reversed=" + reversed);
    }
    public static void main(String[] args) {
        new CombatTiltGestureContract().run(false);
        new CombatTiltGestureContract().run(true);
    }
}
