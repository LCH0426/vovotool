package com.qi.vovotool;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

public final class LeftAltHoldTest {
    private static void check(boolean condition, String message) {
        if (!condition) throw new AssertionError(message);
    }

    private static boolean up(LeftAltHold<Long> alt, int id, long down, long time, boolean canceled) {
        return alt.up(id, down, time, canceled, () -> time);
    }

    public static void main(String[] args) {
        List<Long> replayed = new ArrayList<>();
        LeftAltHold<Long> alt = new LeftAltHold<>(replayed::add);

        // RS 8: a synthetic cancel 5 ms after release, a real UP 2.77 s after DOWN.
        alt.down(24, 0, true);
        alt.releasingCapture(40);
        check(up(alt, 24, 0, 45, true), "matching capture cancellation deferred");
        check(alt.isHeld() && replayed.isEmpty(), "cancel does not release capture hold or game key");
        check(!up(alt, 24, 0, 2768, false), "ordinary UP must pass through");
        alt.clear();
        check(!alt.isHeld() && replayed.isEmpty(), "real UP supersedes the deferred event");

        alt.down(24, 3000, true);
        alt.releasingCapture(3001);
        check(!up(alt, 24, 3000, 3002, false), "a quick physical UP still ends the hold");
        check(!alt.isHeld(), "quick press is not sticky");

        alt.down(8, 4000, false);
        alt.releasingCapture(4040);
        check(!up(alt, 8, 4000, 4045, true), "keyboard-only cancellation passes through");
        check(!alt.isHeld(), "keyboard-only cancellation clears state");

        alt.down(24, 5000, true);
        check(!up(alt, 24, 5000, 5050, true), "cancel without a capture release passes through");
        check(!alt.isHeld(), "unrelated cancellation clears state");
        alt.down(24, 6000, true);
        alt.releasingCapture(6040);
        check(!up(alt, 24, 6000, 6500, true), "late cancellation passes through");
        check(!alt.isHeld(), "late cancellation clears state");

        alt.down(24, 7000, true);
        alt.releasingCapture(7040);
        alt.down(24, 7000, true); // Repeat does not replace the original press.
        alt.releasingCapture(7090); // First cancel was queued before this retry.
        check(up(alt, 24, 7000, 7045, true), "retry preserves the first release boundary");
        alt.releasingCapture(7091);
        check(!up(alt, 24, 7000, 7092, true), "retry cannot re-arm a consumed cancellation");
        check(!alt.isHeld() && replayed.isEmpty(), "another cancellation supersedes the deferred event");

        alt.down(24, 8000, true);
        alt.releasingCapture(8040);
        check(up(alt, 24, 8000, 8045, true), "old press cancellation deferred");
        alt.down(24, 9000, true);
        check(replayed.equals(Arrays.asList(8045L)), "replacement DOWN releases the prior game key");
        up(alt, 24, 8000, 9001, false);
        check(alt.isHeld(), "stale UP cannot clear a new press");
        alt.releasingCapture(9040);
        check(up(alt, 24, 9000, 9045, true), "new press can defer its own cancellation");
        alt.down(8, 9050, false);
        alt.removeMissingDevices(id -> id != 24);
        check(alt.isHeld(), "unplug does not clear a different keyboard's hold");
        check(replayed.equals(Arrays.asList(8045L, 9045L)), "unplug replays only the missing device's cancel");
        up(alt, 8, 9050, 9060, false);
        check(!alt.isHeld(), "other keyboard's own UP ends its hold");

        alt.down(24, 10000, true);
        alt.releasingCapture(10040);
        check(up(alt, 24, 10000, 10045, true), "defers cancellation before focus loss");
        alt.clear();
        alt.clear();
        check(!alt.isHeld(), "focus loss clears pending holds");
        check(replayed.equals(Arrays.asList(8045L, 9045L, 10045L)), "focus loss replays the deferred cancel once");
        System.out.println("LeftAltHoldTest OK");
    }
}
