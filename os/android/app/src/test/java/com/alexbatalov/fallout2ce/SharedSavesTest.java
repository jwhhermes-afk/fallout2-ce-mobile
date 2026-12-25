package com.alexbatalov.fallout2ce;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;
import static org.junit.Assert.fail;

import org.junit.Before;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.LinkedHashSet;
import java.util.Map;
import java.util.Set;
import java.util.TreeSet;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

// Two devices sharing saves through one file.
public class SharedSavesTest {
    @Rule
    public TemporaryFolder temporary = new TemporaryFolder();

    // The file on Drive.
    private static final class Cloud implements SharedSaves.Remote {
        byte[] data = new byte[0];
        int writes;
        boolean offline;

        @Override
        public void read(File file) throws IOException {
            if (offline) {
                throw new IOException("offline");
            }
            SharedSaves.copy(new ByteArrayInputStream(data), file);
        }

        @Override
        public void write(File file) throws IOException {
            data = GameSaves.readAll(file);
            writes++;
        }
    }

    private final class Device {
        final File game;
        final File data;
        final Set<String> seen = new LinkedHashSet<>();

        Device(String name) throws IOException {
            game = temporary.newFolder(name);
            data = temporary.newFolder(name + "-data");
        }

        File records() {
            return new File(data, GameSaves.RECORDS);
        }

        File slot(int slot) {
            return new File(GameSaves.savesFolder(game), GameSaves.slotName(slot));
        }

        // As the game saves: over what is in the slot.
        void save(int slot, String tag, long order) throws IOException {
            put(new File(slot(slot), "SAVE.DAT"), GameSavesTest.saveDat("Chosen", tag, 1, 2, 2025, (int) order));
            put(new File(slot(slot), "MAPS/ARTEMPLE.SAV"), ("map " + order).getBytes(StandardCharsets.ISO_8859_1));
            Map<Integer, GameSaves.Record> known = GameSaves.readRecords(records());
            GameSaves.Record record = new GameSaves.Record();
            record.id = GameSaves.idOf(slot(slot));
            record.created = order;
            record.order = order * 1000000;
            record.composition = "*";
            known.put(slot, record);
            GameSaves.writeRecords(records(), known);
        }

        SharedSaves.Result sync(Cloud cloud) throws IOException {
            return SharedSaves.sync(game, data, new File(data, "work"), "game", cloud, seen, false);
        }

        int syncAndCommit(Cloud cloud) throws IOException {
            sync(cloud);
            return SharedSaves.commit(game, data);
        }

        // The orders of its saves, by the records that match them.
        Set<Long> orders() {
            Set<Long> orders = new TreeSet<>();
            Map<Integer, GameSaves.Record> known = GameSaves.readRecords(records());
            for (Map.Entry<Integer, File> it : GameSaves.installedSaves(game).entrySet()) {
                GameSaves.Record record = known.get(it.getKey());
                assertTrue("no record of " + it.getValue(), record != null && record.id.equals(GameSaves.idOf(it.getValue())));
                orders.add(record.order / 1000000);
            }
            return orders;
        }
    }

    private Device phone;
    private Device tablet;
    private Cloud cloud;

    @Before
    public void makeDevices() throws IOException {
        phone = new Device("phone");
        tablet = new Device("tablet");
        cloud = new Cloud();
    }

    private static void put(File file, byte[] data) throws IOException {
        file.getParentFile().mkdirs();
        try (FileOutputStream out = new FileOutputStream(file)) {
            out.write(data);
        }
    }

    private static Set<Long> range(long first, long last) {
        Set<Long> orders = new TreeSet<>();
        for (long order = first; order <= last; order++) {
            orders.add(order);
        }
        return orders;
    }

    @Test
    public void goesOnOnTheOtherDeviceAndBack() throws IOException {
        phone.save(0, "phone", 100);
        assertEquals(0, phone.syncAndCommit(cloud));
        tablet.save(0, "tablet", 50);
        assertEquals(1, tablet.syncAndCommit(cloud));
        assertEquals(new TreeSet<>(java.util.Arrays.asList(50L, 100L)), tablet.orders());
        // Whole, in a slot of its own, the tablet's save where it was.
        assertEquals("map 100", new String(GameSaves.readAll(new File(tablet.slot(SharedSaves.FIRST_SLOT), "MAPS/ARTEMPLE.SAV")), StandardCharsets.ISO_8859_1));
        assertEquals("map 50", new String(GameSaves.readAll(new File(tablet.slot(0), "MAPS/ARTEMPLE.SAV")), StandardCharsets.ISO_8859_1));
        assertEquals("game", GameSaves.readRecords(tablet.records()).get(SharedSaves.FIRST_SLOT).composition);

        tablet.save(1, "later", 200);
        tablet.syncAndCommit(cloud);
        phone.syncAndCommit(cloud);
        assertTrue(phone.orders().contains(200L));
        assertFalse(SharedSaves.hasIncoming(phone.game));
    }

    @Test
    public void writesOnlyWhatIsNew() throws IOException {
        phone.save(0, "phone", 100);
        phone.syncAndCommit(cloud);
        tablet.syncAndCommit(cloud);
        phone.syncAndCommit(cloud);
        tablet.syncAndCommit(cloud);
        assertEquals(1, cloud.writes);
    }

    // Both played before a sync, the file written over by a device that read
    // an old copy of it: nothing is lost.
    @Test
    public void bothPlayed() throws IOException {
        phone.save(0, "phone", 100);
        phone.syncAndCommit(cloud);
        byte[] old = cloud.data;
        phone.save(0, "phone", 110);
        phone.syncAndCommit(cloud);
        tablet.save(0, "tablet", 120);
        cloud.data = old;
        tablet.syncAndCommit(cloud);
        phone.syncAndCommit(cloud);
        tablet.syncAndCommit(cloud);
        assertTrue(phone.orders().containsAll(java.util.Arrays.asList(110L, 120L)));
        assertTrue(tablet.orders().containsAll(java.util.Arrays.asList(100L, 110L, 120L)));
    }

    @Test
    public void deletedStaysDeleted() throws IOException {
        phone.save(0, "a", 100);
        phone.save(1, "b", 101);
        phone.syncAndCommit(cloud);
        tablet.syncAndCommit(cloud);
        GameFiles.deleteRecursively(phone.slot(0));
        GameFiles.deleteRecursively(tablet.slot(SharedSaves.FIRST_SLOT));
        assertEquals(0, phone.syncAndCommit(cloud));
        assertEquals(0, tablet.syncAndCommit(cloud));
        assertEquals(range(101, 101), phone.orders());
    }

    // Many saves: ten slots go round, the newest stay, the player's own save
    // that got into them is never replaced.
    @Test
    public void slotsGoRound() throws IOException {
        tablet.save(SharedSaves.FIRST_SLOT + 3, "mine", 1);
        for (int order = 100; order < 130; order++) {
            phone.save(order - 100, "s" + order, order);
            phone.syncAndCommit(cloud);
            tablet.syncAndCommit(cloud);
        }
        Set<Long> expected = range(121, 129);
        expected.add(1L);
        assertEquals(expected, tablet.orders());
    }

    // Not taken into slots for a while (the game wasn't opened).
    @Test
    public void waitingSaves() throws IOException {
        for (int order = 100; order < 115; order++) {
            phone.save(order - 100, "s" + order, order);
            phone.sync(cloud);
            assertEquals(1, tablet.sync(cloud).received);
        }
        assertEquals(15, SharedSaves.commit(tablet.game, tablet.data));
        assertEquals(range(105, 114), tablet.orders());
        assertEquals(0, SharedSaves.commit(tablet.game, tablet.data));
    }

    // Automatic saves (no description) don't push the player's own out.
    @Test
    public void ownSavesAmongAutomatic() throws IOException {
        for (int order = 100; order < 106; order++) {
            phone.save(order - 100, "own", order);
        }
        for (int order = 200; order < 210; order++) {
            phone.save(990 + order - 200, "", order);
        }
        phone.syncAndCommit(cloud);
        tablet.syncAndCommit(cloud);
        Set<Long> expected = range(100, 105);
        expected.addAll(range(206, 209));
        assertEquals(expected, tablet.orders());
    }

    @Test
    public void cutShortFileIsWrittenAnew() throws IOException {
        phone.save(0, "a", 100);
        phone.syncAndCommit(cloud);
        cloud.data = java.util.Arrays.copyOf(cloud.data, cloud.data.length / 2);
        tablet.save(0, "b", 101);
        assertEquals(0, tablet.syncAndCommit(cloud));
        assertEquals(1, phone.syncAndCommit(cloud));
        assertEquals(1, tablet.syncAndCommit(cloud));
        assertEquals(range(100, 101), tablet.orders());
    }

    @Test
    public void anotherFileIsLeftAlone() throws IOException {
        cloud.data = "my letter".getBytes(StandardCharsets.UTF_8);
        phone.save(0, "a", 100);
        try {
            SharedSaves.sync(phone.game, phone.data, new File(phone.data, "work"), "", cloud, phone.seen, true);
            fail();
        } catch (SharedSaves.NotSavesException expected) {
            assertEquals(0, cloud.writes);
        }
    }

    @Test
    public void offlineChangesNothing() throws IOException {
        phone.save(0, "a", 100);
        cloud.offline = true;
        try {
            phone.sync(cloud);
            fail();
        } catch (IOException expected) {
            assertEquals(0, cloud.writes);
            assertTrue(phone.seen.isEmpty());
        }
    }

    // A file made by hand can't reach out of the saves' folder.
    @Test
    public void badPathsRefused() throws IOException {
        byte[] save = GameSavesTest.saveDat("Chosen", "x", 1, 2, 2025, 1);
        String id = GameSaves.saveId(save, save.length, save.length);
        for (String[] bad : new String[][] { { id, "../../../../out.txt" }, { "../../../out", "x.txt" } }) {
            ByteArrayOutputStream bytes = new ByteArrayOutputStream();
            try (ZipOutputStream zip = new ZipOutputStream(bytes)) {
                zip.putNextEntry(new ZipEntry("SAVEGAME/SLOT01/SAVE.DAT"));
                zip.write(save);
                zip.putNextEntry(new ZipEntry("SAVEGAME/SLOT01/" + bad[1]));
                zip.write(1);
                zip.putNextEntry(new ZipEntry(GameSaves.INFO));
                zip.write(("SLOT01\t" + bad[0] + "\t1\t1\t\t\n").getBytes(StandardCharsets.UTF_8));
            }
            cloud.data = bytes.toByteArray();
            try {
                tablet.syncAndCommit(cloud);
            } catch (IOException refused) {
                // As good as taking nothing.
            }
            assertTrue(tablet.orders().isEmpty());
            assertFalse(new File(temporary.getRoot(), "out.txt").exists());
            assertFalse(new File(tablet.game, "out.txt").exists());
        }
    }
}
