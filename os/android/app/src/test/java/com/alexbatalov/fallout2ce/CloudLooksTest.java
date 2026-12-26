package com.alexbatalov.fallout2ce;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import org.junit.Test;

import java.io.IOException;

// The looks at a file whose app shows its newest version late.
public class CloudLooksTest {
    private static class Drive implements CloudLooks.File {
        long now;
        // The app shows version 2 from then on, 1 before.
        long newerAt = Long.MAX_VALUE;
        long offlineUntil;
        // The newer version appears during a reading.
        boolean newerDuringRead;
        long until = 1000000;

        int read;
        int syncs;
        long receivedAt = -1;
        long doneAt = -1;
        boolean failed;

        private int shown() {
            return now >= newerAt ? 2 : 1;
        }

        @Override
        public String stamp() {
            return Integer.toString(shown());
        }

        @Override
        public int sync(boolean first) throws IOException {
            assertEquals(syncs == 0, first);
            syncs++;
            if (now < offlineUntil) {
                throw new IOException("offline");
            }
            int before = read;
            read = shown();
            if (newerDuringRead) {
                newerDuringRead = false;
                newerAt = now;
            }
            if (read == 2 && before != 2) {
                receivedAt = now;
                return 1;
            }
            return 0;
        }

        @Override
        public boolean sleep(long ms) {
            now += ms;
            return now < until;
        }

        @Override
        public void looked(boolean synced, boolean done) {
            failed = !synced;
            if (done && doneAt == -1) {
                doneAt = now;
            }
        }
    }

    @Test
    public void newerFromTheStart() {
        Drive drive = new Drive();
        drive.newerAt = 0;
        CloudLooks.run(drive);
        assertEquals(0, drive.receivedAt);
        assertEquals(0, drive.doneAt);
    }

    // The app learns of the newer file while the old one is read: Continue
    // waits for the second reading.
    @Test
    public void newerDuringTheFirstReading() {
        Drive drive = new Drive();
        drive.newerDuringRead = true;
        CloudLooks.run(drive);
        assertEquals(4000, drive.receivedAt);
        assertEquals(4000, drive.doneAt);
    }

    // The same at any later reading.
    @Test
    public void newerAtAnyTime() {
        for (long at = 0; at < 600000; at += 500) {
            Drive drive = new Drive();
            drive.newerAt = at;
            CloudLooks.run(drive);
            assertTrue("at " + at + ": " + drive.receivedAt, drive.receivedAt >= at && drive.receivedAt <= at + CloudLooks.ASK_ON_MS);
        }
    }

    @Test
    public void unchangedIsNotReadOverAndOver() {
        Drive drive = new Drive();
        CloudLooks.run(drive);
        assertEquals(3, drive.syncs);
    }

    @Test
    public void offlineIsTriedAgain() {
        Drive drive = new Drive();
        drive.newerAt = 0;
        drive.offlineUntil = 100000;
        CloudLooks.run(drive);
        assertEquals(0, drive.doneAt);
        assertTrue(drive.receivedAt >= 100000 && drive.receivedAt < 230000);
        assertEquals(false, drive.failed);
    }

    @Test
    public void stopsWhenTheGameIsLeft() {
        Drive drive = new Drive();
        drive.until = 3000;
        CloudLooks.run(drive);
        assertEquals(1, drive.syncs);
    }
}
