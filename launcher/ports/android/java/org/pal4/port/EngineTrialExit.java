package org.pal4.port;

/**
 * One per imported snapshot, driven by the two Activities on the UI thread.
 * A receipt on disk is not proof that SDL has released the snapshot. Likewise,
 * resuming the caller from Overview is not proof that the game has ended.
 */
final class EngineTrialExit {
    enum Action { WAIT, RESTORE_TASK, VERIFY, DISCARD }
    private boolean resumed, closed, abandoned, dispatched;

    void pause() { resumed = false; }

    Action resume() {
        resumed = true;
        return next(false);
    }

    Action shutdown(boolean userExit) {
        if (closed) return Action.WAIT;
        closed = true;
        return next(userExit);
    }

    Action abandon() {
        abandoned = true;
        return next(false);
    }

    private Action next(boolean restore) {
        if (!closed || dispatched) return Action.WAIT;
        if (!abandoned && !resumed) return restore ? Action.RESTORE_TASK : Action.WAIT;
        dispatched = true;
        return abandoned ? Action.DISCARD : Action.VERIFY;
    }
}
