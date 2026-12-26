package com.alexbatalov.fallout2ce;

import java.io.IOException;

// When the shared file (CloudSaves) is read while the game is in front.
//
// Drive's app may answer the first reading with the copy it has, from before
// the other device's last save, and learn of the newer one in that moment. So
// the file is read again soon whatever it says of itself, and later whenever
// it says it changed since before the last reading (not since after it: a
// newer file that came in between was missed for good).
//
// No Android here, for the unit tests.
final class CloudLooks {
    // Read again after this; the game's Continue waits for the first.
    static final long[] READ_AGAIN_MS = { 4000, 15000 };
    // Then asked whether it changed.
    static final long[] ASK_MS = { 20000, 40000, 60000 };
    static final long ASK_ON_MS = 120000;

    private CloudLooks() {
    }

    interface File {
        // What tells its versions apart, "" - not known.
        String stamp();

        // The number of saves received.
        int sync(boolean first) throws IOException;

        // False: the game isn't in front any more.
        boolean sleep(long ms);

        // After a sync: whether it worked; [done]: the game needn't wait.
        void looked(boolean synced, boolean done);
    }

    static void run(File file) {
        String stamp = "";
        boolean synced = false;
        for (int look = 0;; look++) {
            if (look > 0 && !file.sleep(delay(look))) {
                return;
            }
            String now = file.stamp();
            if (look > READ_AGAIN_MS.length && synced && now.equals(stamp)) {
                continue;
            }
            int received = 0;
            try {
                received = file.sync(look == 0);
                synced = true;
            } catch (IOException e) {
                // Its own journal has it.
                synced = false;
            }
            stamp = now;
            file.looked(synced, look > 0 || received > 0 || !synced);
        }
    }

    private static long delay(int look) {
        int index = look - 1;
        if (index < READ_AGAIN_MS.length) {
            return READ_AGAIN_MS[index];
        }
        index -= READ_AGAIN_MS.length;
        return index < ASK_MS.length ? ASK_MS[index] : ASK_ON_MS;
    }
}
