package com.qi.vovotool;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.function.Consumer;
import java.util.function.IntPredicate;
import java.util.function.Supplier;

/** Tracks physical left Alt and defers its pointer-capture cancellation. */
final class LeftAltHold<T> {
    // Limits which cancellations we attribute to a release we just requested. This
    // is not a hold timeout: after a matched cancellation, wait for the real UP.
    private static final long CAPTURE_CANCEL_WINDOW_MS = 250;

    private static final class Press<T> {
        final long downTime;
        final boolean hasPointer;
        long captureReleaseAt = -1;
        T deferredUp;

        Press(long downTime, boolean hasPointer) {
            this.downTime = downTime;
            this.hasPointer = hasPointer;
        }
    }

    private final Map<Integer, Press<T>> presses = new HashMap<>();
    private final Consumer<T> dispatchCancel;

    LeftAltHold(Consumer<T> dispatchCancel) {
        this.dispatchCancel = dispatchCancel;
    }

    void down(int deviceId, long downTime, boolean hasPointer) {
        Press<T> press = presses.get(deviceId);
        if (press == null || press.downTime != downTime) {
            presses.put(deviceId, new Press<>(downTime, hasPointer));
            if (press != null && press.deferredUp != null) dispatchCancel.accept(press.deferredUp);
        }
    }

    void releasingCapture(long now) {
        for (Press<T> press : presses.values()) {
            // A retry while Android is still releasing capture must not move
            // the boundary past a cancellation already queued for delivery.
            if (press.hasPointer && press.captureReleaseAt < 0) press.captureReleaseAt = now;
        }
    }

    // Returns true to defer the matching synthetic UP. A genuine UP goes to
    // the game as-is and supersedes the saved cancellation.
    boolean up(int deviceId, long downTime, long eventTime, boolean canceled, Supplier<T> copyUp) {
        Press<T> press = presses.get(deviceId);
        if (press == null || press.downTime != downTime) return false;
        if (canceled && press.deferredUp == null && press.captureReleaseAt >= 0
                && eventTime >= press.captureReleaseAt
                && eventTime - press.captureReleaseAt <= CAPTURE_CANCEL_WINDOW_MS) {
            press.deferredUp = copyUp.get();
            return true;
        }
        presses.remove(deviceId);
        return false;
    }

    boolean isHeld() {
        return !presses.isEmpty();
    }

    void removeMissingDevices(IntPredicate exists) {
        abandon(id -> !exists.test(id));
    }

    void clear() {
        abandon(id -> true);
    }

    private void abandon(IntPredicate shouldAbandon) {
        if (presses.isEmpty()) return;
        List<T> pending = new ArrayList<>();
        presses.entrySet().removeIf(entry -> {
            if (!shouldAbandon.test(entry.getKey())) return false;
            T deferredUp = entry.getValue().deferredUp;
            if (deferredUp != null) pending.add(deferredUp);
            return true;
        });
        // Drop the corresponding hold before dispatch, which can re-enter up().
        pending.forEach(dispatchCancel);
    }
}
