package com.alexbatalov.fallout2ce;

import java.io.BufferedInputStream;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HashMap;
import java.util.HashSet;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.TreeMap;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;
import java.util.zip.ZipOutputStream;

// The game's newest saves shared by several devices through one file, which
// the player keeps where all of them see it (CloudSaves: Google Drive).
//
// The file is an export of saves (GameSaves), of the newest ones only. A sync
// takes in the saves this device hasn't seen, then writes the file when this
// device has newer ones. Nothing is ever replaced by it but copies it made
// itself: a file written over by another device, or an old copy of it read,
// costs nothing - every device still has its own saves and puts them there
// again at its next sync.
//
// The saves taken in wait in a folder next to the saves; the game moves them
// into slots of their own (`commit`, on its thread: it writes the records
// too). No Android here, for the unit tests.
final class SharedSaves {
    // Slots of the saves of other devices, before the automatic ones
    // (src/loadsave.cc kCloudFirstSlot, kCloudSlots).
    static final int FIRST_SLOT = 980;
    static final int SLOTS = 10;

    // Saves in the file: the newest of the player's own and of the automatic
    // ones (many, when much is walked), any others up to the whole number.
    static final int SHARED = 10;
    static final int SHARED_AUTOMATIC = 4;

    private static final String INCOMING = ".ce-cloud";
    private static final String PARTIAL = ".part";
    private static final String RECORD = "record.txt";
    private static final String FILES = "files";
    // The engine's writes under way (src/save_catalog.h).
    private static final String ENGINE_WRITE = ".ce-write-";
    // Saves `commit` put into the slots (the app's private folder): only they
    // are replaced.
    static final String PLACED = "cloud-placed.txt";

    private static final int SEEN_KEPT = 400;

    private SharedSaves() {
    }

    // Where the file is.
    interface Remote {
        // The file's contents into [file] (empty when it was just made).
        void read(File file) throws IOException;

        void write(File file) throws IOException;
    }

    // The file isn't one of these (another one was chosen).
    static final class NotSavesException extends IOException {
        NotSavesException() {
            super("not a file of saves");
        }
    }

    static final class Result {
        int received;
        int sent;
        // Saves in the file after it.
        int shared;
    }

    // A save of this device: in a slot, or taken in and not yet in one.
    private static final class Local {
        File folder;
        GameSaves.Record record;
        boolean automatic;
    }

    // One sync. [seen]: ids of saves this device has had (changed; the caller
    // keeps them), so one deleted or replaced here doesn't come back.
    // [work]: a folder for the file's copies. [strict]: a file that can't be
    // read as saves is an error, else (known to be the shared one, cut short)
    // it is written anew.
    static Result sync(File game, File data, File work, String composition, Remote remote, Set<String> seen, boolean strict) throws IOException {
        Result result = new Result();
        if (!work.isDirectory() && !work.mkdirs()) {
            throw new IOException("can't make " + work);
        }
        File incoming = new File(work, "cloud-in.zip");
        File outgoing = new File(work, "cloud-out.zip");
        try {
            remote.read(incoming);
            Map<Integer, GameSaves.Record> shared = incoming.length() > 0 ? readInfo(incoming) : new TreeMap<>();
            if (shared == null) {
                if (strict) {
                    throw new NotSavesException();
                }
                shared = new TreeMap<>();
            }

            Set<String> sharedIds = new LinkedHashSet<>();
            for (GameSaves.Record record : shared.values()) {
                sharedIds.add(record.id);
            }

            Set<String> known = new HashSet<>(seen);
            for (Local save : localSaves(game, data, composition)) {
                known.add(save.record.id);
            }
            Set<String> missed = new HashSet<>();
            Map<Integer, GameSaves.Record> wanted = new TreeMap<>();
            for (Map.Entry<Integer, GameSaves.Record> it : shared.entrySet()) {
                if (!known.contains(it.getValue().id)) {
                    wanted.put(it.getKey(), it.getValue());
                }
            }
            if (!wanted.isEmpty()) {
                Set<String> taken = takeIn(incoming, wanted, game);
                result.received = taken.size();
                // One that didn't come whole is tried again.
                for (GameSaves.Record record : wanted.values()) {
                    if (!taken.contains(record.id)) {
                        missed.add(record.id);
                    }
                }
            }

            List<Local> newest = newest(localSaves(game, data, composition));
            Set<String> newestIds = new LinkedHashSet<>();
            for (Local save : newest) {
                newestIds.add(save.record.id);
            }
            // Only for a save the file doesn't have: two devices would
            // otherwise write it in turns over a save deleted on one.
            if (!sharedIds.containsAll(newestIds)) {
                export(newest, outgoing);
                remote.write(outgoing);
                result.sent = newest.size();
                result.shared = newest.size();
            } else {
                result.shared = sharedIds.size();
            }

            sharedIds.removeAll(missed);
            remember(seen, sharedIds);
            remember(seen, newestIds);
            return result;
        } finally {
            //noinspection ResultOfMethodCallIgnored
            incoming.delete();
            //noinspection ResultOfMethodCallIgnored
            outgoing.delete();
        }
    }

    // The latest last, the oldest forgotten.
    private static void remember(Set<String> seen, Set<String> ids) {
        seen.removeAll(ids);
        seen.addAll(ids);
        List<String> all = new ArrayList<>(seen);
        if (all.size() > SEEN_KEPT) {
            seen.removeAll(new HashSet<>(all.subList(0, all.size() - SEEN_KEPT)));
        }
    }

    // The game writes a save now (its slot is empty meanwhile).
    static boolean isGameWriting(File game) {
        String[] names = GameSaves.savesFolder(game).list();
        if (names != null) {
            for (String name : names) {
                if (name.startsWith(ENGINE_WRITE)) {
                    return true;
                }
            }
        }
        return false;
    }

    // The saves taken in first: one moved into its slot meanwhile is then
    // found there.
    private static List<Local> localSaves(File game, File data, String composition) {
        List<Local> saves = new ArrayList<>();
        Set<String> ids = new HashSet<>();
        for (File folder : incomingSaves(game)) {
            GameSaves.Record record = readRecord(folder);
            if (record != null && ids.add(record.id)) {
                saves.add(local(new File(folder, FILES), record));
            }
        }

        Map<Integer, GameSaves.Record> known = GameSaves.readRecords(new File(data, GameSaves.RECORDS));
        for (Map.Entry<Integer, File> it : GameSaves.installedSaves(game).entrySet()) {
            GameSaves.Record record = GameSaves.recordOf(it.getValue(), known.get(it.getKey()), composition);
            if (!record.id.isEmpty() && ids.add(record.id)) {
                saves.add(local(it.getValue(), record));
            }
        }
        return saves;
    }

    private static Local local(File folder, GameSaves.Record record) {
        Local save = new Local();
        save.folder = folder;
        save.record = record;
        save.automatic = GameSaves.isAutomatic(folder);
        return save;
    }

    private static List<Local> newest(List<Local> saves) {
        Collections.sort(saves, (a, b) -> Long.compare(b.record.order, a.record.order));
        List<Local> chosen = new ArrayList<>();
        int automatic = 0;
        int own = 0;
        for (Local save : saves) {
            if (save.automatic ? automatic < SHARED_AUTOMATIC : own < SHARED - SHARED_AUTOMATIC) {
                chosen.add(save);
                if (save.automatic) {
                    automatic++;
                } else {
                    own++;
                }
            }
        }
        for (Local save : saves) {
            if (chosen.size() < SHARED && !chosen.contains(save)) {
                chosen.add(save);
            }
        }
        Collections.sort(chosen, (a, b) -> Long.compare(b.record.order, a.record.order));
        return chosen;
    }

    // Writes [saves] as GameSaves.export does. A save written again by the
    // game meanwhile is an error (the next sync takes it whole).
    private static void export(List<Local> saves, File file) throws IOException {
        StringBuilder info = new StringBuilder(GameSaves.INFO_HEADER);
        byte[] buffer = new byte[256 * 1024];
        try (ZipOutputStream zip = new ZipOutputStream(new FileOutputStream(file))) {
            for (int index = 0; index < saves.size(); index++) {
                Local save = saves.get(index);
                String name = GameSaves.slotName(index);
                GameSaves.addFolder(zip, save.folder, "SAVEGAME/" + name + "/", buffer, new long[1], 0, (done, total) -> {
                });
                if (!GameSaves.idOf(save.folder).equals(save.record.id)) {
                    throw new IOException("a save changed while it was read");
                }
                info.append(GameSaves.infoLine(name, save.record, false));
            }
            zip.putNextEntry(new ZipEntry(GameSaves.INFO));
            zip.write(info.toString().getBytes(StandardCharsets.UTF_8));
            zip.closeEntry();
        }
    }

    // The records of the file's saves, null: it isn't a whole file of saves
    // (they are its last entry).
    private static Map<Integer, GameSaves.Record> readInfo(File file) throws IOException {
        try (ZipInputStream zip = open(file)) {
            ZipEntry entry;
            while ((entry = zip.getNextEntry()) != null) {
                if (entry.getName().equals(GameSaves.INFO)) {
                    ByteArrayOutputStream text = new ByteArrayOutputStream();
                    byte[] buffer = new byte[16384];
                    int read;
                    while ((read = zip.read(buffer)) > 0) {
                        text.write(buffer, 0, read);
                    }
                    Map<Integer, GameSaves.Record> records = GameSaves.parseRecords(new String(text.toByteArray(), StandardCharsets.UTF_8));
                    // They name folders here.
                    records.values().removeIf(record -> !record.id.matches("[0-9a-f]{16}-\\d{1,12}"));
                    return records;
                }
            }
            return null;
        } catch (IOException | IllegalArgumentException e) {
            return null;
        }
    }

    private static ZipInputStream open(File file) throws IOException {
        return new ZipInputStream(new BufferedInputStream(new FileInputStream(file), 65536));
    }

    // The saves of [wanted] (slots in the file) into the waiting folder, each
    // appears there whole. Their ids.
    private static Set<String> takeIn(File file, Map<Integer, GameSaves.Record> wanted, File game) throws IOException {
        File root = new File(GameSaves.savesFolder(game), INCOMING);
        Map<Integer, File> folders = new HashMap<>();
        try {
            for (Map.Entry<Integer, GameSaves.Record> it : wanted.entrySet()) {
                File folder = new File(root, it.getValue().id + PARTIAL);
                GameFiles.deleteRecursively(folder);
                folders.put(it.getKey(), folder);
            }

            byte[] buffer = new byte[65536];
            try (ZipInputStream zip = open(file)) {
                ZipEntry entry;
                while ((entry = zip.getNextEntry()) != null) {
                    String[] parts = entry.getName().split("/", 3);
                    if (entry.isDirectory() || parts.length != 3 || !parts[0].equalsIgnoreCase("SAVEGAME")) {
                        continue;
                    }
                    File folder = folders.get(GameSaves.slotOf(parts[1]));
                    if (folder == null) {
                        continue;
                    }
                    // Refuses paths out of the folder.
                    File target = GameImport.targetFile(new File(folder, FILES), parts[2]);
                    File parent = target.getParentFile();
                    if (parent == null || (!parent.isDirectory() && !parent.mkdirs())) {
                        throw new IOException("can't make " + parent);
                    }
                    try (FileOutputStream out = new FileOutputStream(target)) {
                        int read;
                        while ((read = zip.read(buffer)) > 0) {
                            out.write(buffer, 0, read);
                        }
                        out.getFD().sync();
                    }
                }
            }

            Set<String> taken = new HashSet<>();
            for (Map.Entry<Integer, GameSaves.Record> it : wanted.entrySet()) {
                File folder = folders.get(it.getKey());
                GameSaves.Record record = it.getValue();
                if (!GameSaves.idOf(new File(folder, FILES)).equals(record.id)) {
                    continue;
                }
                writeText(new File(folder, RECORD), GameSaves.infoLine(GameSaves.slotName(0), record, false));
                if (folder.renameTo(new File(root, record.id))) {
                    taken.add(record.id);
                }
            }
            return taken;
        } finally {
            for (File folder : folders.values()) {
                GameFiles.deleteRecursively(folder);
            }
        }
    }

    private static List<File> incomingSaves(File game) {
        List<File> saves = new ArrayList<>();
        File[] children = new File(GameSaves.savesFolder(game), INCOMING).listFiles();
        if (children != null) {
            for (File child : children) {
                if (child.isDirectory() && !child.getName().endsWith(PARTIAL)) {
                    saves.add(child);
                }
            }
        }
        return saves;
    }

    static boolean hasIncoming(File game) {
        return !incomingSaves(game).isEmpty();
    }

    private static GameSaves.Record readRecord(File folder) {
        return GameSaves.readRecords(new File(folder, RECORD)).get(0);
    }

    // Moves the saves taken in into their slots: a free one, else the oldest
    // save `commit` put there itself. On the game's thread (the engine writes
    // the records too). The number of saves moved.
    static int commit(File game, File data) throws IOException {
        List<File> incoming = incomingSaves(game);
        if (incoming.isEmpty()) {
            return 0;
        }
        File saves = GameSaves.savesFolder(game);
        File recordsFile = new File(data, GameSaves.RECORDS);
        File placedFile = new File(data, PLACED);
        Map<Integer, GameSaves.Record> records = GameSaves.readRecords(recordsFile);
        Map<Integer, GameSaves.Record> placed = GameSaves.readRecords(placedFile);

        Map<File, GameSaves.Record> found = new HashMap<>();
        for (File folder : incoming) {
            GameSaves.Record record = readRecord(folder);
            if (record == null) {
                GameFiles.deleteRecursively(folder);
            } else {
                found.put(folder, record);
            }
        }
        List<File> order = new ArrayList<>(found.keySet());
        Collections.sort(order, (a, b) -> Long.compare(found.get(a).order, found.get(b).order));

        int count = 0;
        for (File folder : order) {
            GameSaves.Record record = found.get(folder);
            int slot = -1;
            long oldest = Long.MAX_VALUE;
            for (int index = FIRST_SLOT; index < FIRST_SLOT + SLOTS; index++) {
                File there = new File(saves, GameSaves.slotName(index));
                if (!there.exists()) {
                    slot = index;
                    break;
                }
                GameSaves.Record mine = placed.get(index);
                if (mine != null && mine.order < oldest && mine.order < record.order && mine.id.equals(GameSaves.idOf(there))) {
                    oldest = mine.order;
                    slot = index;
                }
            }
            if (slot != -1) {
                File there = new File(saves, GameSaves.slotName(slot));
                // The records first: until the save is there they don't match
                // it and are ignored.
                records.put(slot, record);
                GameSaves.writeRecords(recordsFile, records);
                placed.put(slot, record);
                GameSaves.writeRecords(placedFile, placed);
                GameFiles.deleteRecursively(there);
                if (!new File(folder, FILES).renameTo(there)) {
                    throw new IOException("can't move a save to " + there);
                }
                count++;
            }
            GameFiles.deleteRecursively(folder);
        }
        return count;
    }

    private static void writeText(File file, String text) throws IOException {
        try (FileOutputStream out = new FileOutputStream(file)) {
            out.write(text.getBytes(StandardCharsets.UTF_8));
            out.getFD().sync();
        }
    }

    // For [remote]s: all of [in] into [file].
    static void copy(InputStream in, File file) throws IOException {
        byte[] buffer = new byte[65536];
        try (FileOutputStream out = new FileOutputStream(file)) {
            int read;
            while ((read = in.read(buffer)) > 0) {
                out.write(buffer, 0, read);
            }
        }
    }
}
