package org.pal4.port;

import static org.pal4.port.EngineTrialExit.Action.*;

public final class EngineTrialExitContract {
    private static void require(boolean value) {
        if (!value) throw new AssertionError("unexpected trial exit order");
    }

    public static void main(String[] args) {
        EngineTrialExit fast = new EngineTrialExit();
        require(fast.resume() == WAIT);     // caller resumes before SDL teardown
        require(fast.shutdown(true) == VERIFY);
        require(fast.shutdown(true) == WAIT && fast.resume() == WAIT && fast.abandon() == WAIT);

        EngineTrialExit slow = new EngineTrialExit();
        require(slow.shutdown(true) == RESTORE_TASK);
        require(slow.shutdown(true) == WAIT);
        require(slow.resume() == VERIFY && slow.resume() == WAIT);

        EngineTrialExit background = new EngineTrialExit();
        require(background.resume() == WAIT); // Overview while still in game
        background.pause();
        require(background.shutdown(false) == WAIT); // HOME never pulls a task forward
        require(background.resume() == VERIFY);

        EngineTrialExit cancelled = new EngineTrialExit();
        require(cancelled.abandon() == WAIT && cancelled.resume() == WAIT);
        require(cancelled.shutdown(true) == DISCARD && cancelled.abandon() == WAIT);

        EngineTrialExit expired = new EngineTrialExit();
        require(expired.shutdown(true) == RESTORE_TASK);
        require(expired.abandon() == DISCARD && expired.resume() == WAIT);
        System.out.println("Engine trial teardown and exact-once delivery passed");
    }
}
