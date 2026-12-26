package com.alexbatalov.fallout2ce;

import android.app.job.JobInfo;
import android.app.job.JobScheduler;
import android.content.ComponentName;
import android.content.ContentResolver;
import android.content.Context;
import android.content.Intent;
import android.database.ContentObserver;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.PersistableBundle;
import android.os.SystemClock;
import android.provider.DocumentsContract;
import android.util.Log;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.RandomAccessFile;
import java.nio.channels.FileLock;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Properties;
import java.util.Set;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;

// The game's saves on several devices (SharedSaves) through a file the player
// chose with the system's file picker: on Google Drive, whose app offers its
// files there and uploads what is written to them. So no sign-in, no key and
// no access to anything else on their Drive.
//
// Syncs when the game starts or is back in front (on a thread of the game's
// process), when it is left (CloudSavesJob, which goes on after the game is
// closed) and on the player's word (ImportActivity). Each game of the list
// has its own file.
final class CloudSaves {
    private static final String TAG = "CloudSaves";

    // In the game's private folder: the file, the saves seen, the last sync.
    private static final String SETTINGS = "cloud.txt";
    private static final String LOCK = "cloud.lock";

    // State for the game (src/cloud_saves.h).
    private static final int LINKED = 1;
    private static final int CHECKING = 2;
    private static final int FAILED = 4;
    private static final int WAITING = 8;

    // Back in front so soon (the import screen, a glance at another app): no
    // waiting for the file.
    private static final long AGAIN_MS = 30000;
    // Drive's app answers with what it knows and asks the server meanwhile.
    private static final long FRESH_MS = 8000;
    private static final long FRESH_STEP_MS = 2000;
    // The game writes its last save as it is left.
    private static final long LEFT_DELAY_MS = 3000;
    private static final long GAME_WRITE_MS = 20000;

    private static final Object STATE = new Object();
    private static volatile int state;
    private static volatile long lastShown;
    // Later looks of an earlier showing stop.
    private static volatile int showing;

    // Last syncs, for the player to see (and to send when one goes wrong):
    // time, what for (WHY_), received, sent, or the error.
    private static final String JOURNAL = "cloud-log.txt";
    private static final int JOURNAL_KEPT = 12;
    static final int WHY_OPENED = 0;
    static final int WHY_AGAIN = 1;
    static final int WHY_LEFT = 2;
    static final int WHY_ASKED = 3;

    private CloudSaves() {
    }

    static final class Link {
        String name;
        long synced;
        boolean failed;
        // Kept on the device itself: no other one sees it.
        boolean onDevice;
    }

    // The shared file of [game], null: none.
    static Link link(Games.Game game) {
        Properties settings = settings(game);
        String uri = settings.getProperty("uri");
        if (uri == null) {
            return null;
        }
        Link link = new Link();
        link.name = settings.getProperty("name", "");
        link.synced = Long.parseLong(settings.getProperty("synced", "0"));
        link.failed = settings.getProperty("failed") != null;
        String authority = String.valueOf(Uri.parse(uri).getAuthority());
        link.onDevice = authority.startsWith("com.android.");
        return link;
    }

    // Makes [uri] the shared file and syncs with it; one that isn't a file of
    // saves is left as it is. [created]: just made, empty.
    static SharedSaves.Result link(Context context, Games.Game game, Uri uri, String name, boolean created) throws IOException {
        int access = Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION;
        context.getContentResolver().takePersistableUriPermission(uri, access);
        try {
            return locked(game, () -> {
                Properties settings = new Properties();
                settings.setProperty("uri", uri.toString());
                settings.setProperty("name", name != null ? name : "");
                return sync(context, game, settings, !created, WHY_ASKED);
            });
        } catch (IOException | RuntimeException e) {
            if (!uri.toString().equals(settings(game).getProperty("uri"))) {
                release(context, uri);
            }
            throw e;
        }
    }

    static void unlink(Context context, Games.Game game) {
        try {
            locked(game, () -> {
                String uri = settings(game).getProperty("uri");
                //noinspection ResultOfMethodCallIgnored
                new File(game.data, SETTINGS).delete();
                if (uri != null) {
                    release(context, Uri.parse(uri));
                }
                return null;
            });
        } catch (IOException e) {
            Log.w(TAG, "not unlinked", e);
        }
    }

    private static void release(Context context, Uri uri) {
        try {
            context.getContentResolver().releasePersistableUriPermission(uri,
                Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
        } catch (SecurityException e) {
            Log.w(TAG, "no access to release", e);
        }
    }

    static boolean isLinked(Games.Game game) {
        return new File(game.data, SETTINGS).isFile();
    }

    // Syncs [game] with its file, null: it has none.
    static SharedSaves.Result sync(Context context, Games.Game game, int why) throws IOException {
        return locked(game, () -> {
            Properties settings = settings(game);
            return settings.getProperty("uri") != null ? sync(context, game, settings, false, why) : null;
        });
    }

    private static SharedSaves.Result sync(Context context, Games.Game game, Properties settings, boolean strict, int why) throws IOException {
        for (long waited = 0; SharedSaves.isGameWriting(game.folder) && waited < GAME_WRITE_MS; waited += 500) {
            SystemClock.sleep(500);
        }
        File file = new File(game.data, SETTINGS);
        Uri uri = Uri.parse(settings.getProperty("uri"));
        Set<String> seen = new LinkedHashSet<>(Arrays.asList(settings.getProperty("seen", "").split(" ")));
        seen.remove("");
        String composition = "";
        File compositionFile = new File(game.data, GameSaves.COMPOSITION);
        if (compositionFile.isFile()) {
            composition = new String(GameSaves.readAll(compositionFile), StandardCharsets.UTF_8).trim();
        }
        try {
            SharedSaves.Result result = SharedSaves.sync(game.folder, game.data, new File(context.getCacheDir(), "cloud"),
                composition, new DocumentRemote(context.getContentResolver(), uri), seen, strict);
            settings.setProperty("seen", String.join(" ", seen));
            settings.setProperty("synced", Long.toString(System.currentTimeMillis()));
            settings.remove("failed");
            write(settings, file);
            note(game, why, result.received + "\t" + result.sent);
            Log.i(TAG, "synced: " + result.received + " received, " + result.sent + " sent");
            return result;
        } catch (IOException | RuntimeException e) {
            // Only of the file there is already (not of one just chosen).
            if (settings.getProperty("uri").equals(settings(game).getProperty("uri"))) {
                settings.setProperty("failed", "1");
                write(settings, file);
                note(game, why, "-1\t" + String.valueOf(e.getMessage()).replaceAll("\\s+", " "));
            }
            throw e;
        }
    }

    // The last syncs, the newest first: {time, why, received (-1: failed),
    // sent or the error}.
    static List<String[]> journal(Games.Game game) {
        List<String[]> lines = new ArrayList<>();
        File file = new File(game.data, JOURNAL);
        if (file.isFile()) {
            try {
                for (String line : new String(GameSaves.readAll(file), StandardCharsets.UTF_8).split("\n")) {
                    String[] fields = line.split("\t", 4);
                    if (fields.length == 4) {
                        lines.add(0, fields);
                    }
                }
            } catch (IOException e) {
                Log.w(TAG, "journal not read", e);
            }
        }
        return lines;
    }

    // In a sync's lock.
    private static void note(Games.Game game, int why, String result) {
        List<String[]> lines = journal(game);
        StringBuilder text = new StringBuilder();
        for (int index = Math.min(lines.size(), JOURNAL_KEPT - 1) - 1; index >= 0; index--) {
            text.append(String.join("\t", lines.get(index))).append('\n');
        }
        text.append(System.currentTimeMillis()).append('\t').append(why).append('\t').append(result).append('\n');
        try (OutputStream out = new FileOutputStream(new File(game.data, JOURNAL))) {
            out.write(text.toString().getBytes(StandardCharsets.UTF_8));
        } catch (IOException e) {
            Log.w(TAG, "journal not written", e);
        }
    }

    // The game is in front: a sync, and looks for a newer file while it is
    // (CloudLooks).
    static void gameShown(Context activity, Games.Game game) {
        int mine = ++showing;
        if (!isLinked(game)) {
            setState(0, waiting(game));
            return;
        }
        long now = SystemClock.elapsedRealtime();
        boolean soon = lastShown != 0 && now - lastShown < AGAIN_MS;
        lastShown = now;
        // Waiting: what the import screen's sync took in.
        setState(FAILED, LINKED | (soon ? 0 : CHECKING) | waiting(game));
        Context context = activity.getApplicationContext();
        new Thread(() -> CloudLooks.run(new CloudLooks.File() {
            @Override
            public String stamp() {
                return CloudSaves.stamp(context, game);
            }

            @Override
            public int sync(boolean first) throws IOException {
                try {
                    SharedSaves.Result result = CloudSaves.sync(context, game, first ? WHY_OPENED : WHY_AGAIN);
                    return result != null ? result.received : 0;
                } catch (RuntimeException e) {
                    throw new IOException(e);
                }
            }

            @Override
            public boolean sleep(long ms) {
                SystemClock.sleep(ms);
                return mine == showing;
            }

            @Override
            public void looked(boolean synced, boolean done) {
                if (mine == showing) {
                    setState(done ? 0 : CHECKING, LINKED | (synced ? 0 : FAILED) | waiting(game));
                }
            }
        }), TAG).start();
    }

    // The game is left (or something is over it): its saves to the file.
    static void gameLeft(Context context, Games.Game game) {
        // Back after a while: a sync again.
        lastShown = SystemClock.elapsedRealtime();
        showing++;
        if (!isLinked(game)) {
            return;
        }
        PersistableBundle extras = new PersistableBundle();
        extras.putString(CloudSavesJob.GAME, game.id);
        JobInfo job = new JobInfo.Builder(CloudSavesJob.ID, new ComponentName(context, CloudSavesJob.class))
            .setExtras(extras)
            .setMinimumLatency(LEFT_DELAY_MS)
            .setOverrideDeadline(LEFT_DELAY_MS * 2)
            .setBackoffCriteria(30000, JobInfo.BACKOFF_POLICY_EXPONENTIAL)
            .build();
        JobScheduler scheduler = (JobScheduler) context.getSystemService(Context.JOB_SCHEDULER_SERVICE);
        if (scheduler == null || scheduler.schedule(job) != JobScheduler.RESULT_SUCCESS) {
            Log.w(TAG, "sync on leaving not scheduled");
        }
    }

    // Two threads change it: the game's and a sync's.
    private static void setState(int kept, int added) {
        synchronized (STATE) {
            state = (state & kept) | added;
        }
    }

    private static int waiting(Games.Game game) {
        return SharedSaves.hasIncoming(game.folder) ? WAITING : 0;
    }

    static int state() {
        return state;
    }

    // On the game's thread: the saves taken in become the game's.
    static int commit(Games.Game game) {
        // Also after a failure: tried again at the next showing.
        setState(~WAITING, 0);
        try {
            return SharedSaves.commit(game.folder, game.data);
        } catch (IOException | RuntimeException e) {
            Log.w(TAG, "saves not moved in", e);
            return 0;
        }
    }

    // What tells one version of the file from another, "" - not known.
    private static String stamp(Context context, Games.Game game) {
        String uri = settings(game).getProperty("uri");
        if (uri == null) {
            return "";
        }
        Uri document = Uri.parse(uri);
        refresh(context.getContentResolver(), document);
        String[] columns = { DocumentsContract.Document.COLUMN_LAST_MODIFIED, DocumentsContract.Document.COLUMN_SIZE };
        try (Cursor cursor = context.getContentResolver().query(document, columns, null, null, null)) {
            return cursor != null && cursor.moveToFirst() ? cursor.getString(0) + " " + cursor.getString(1) : "";
        } catch (RuntimeException e) {
            return "";
        }
    }

    // Asks the file's app for its newest version (not all do anything).
    private static void refresh(ContentResolver resolver, Uri uri) {
        if (Build.VERSION.SDK_INT < 26) {
            return;
        }
        try {
            resolver.refresh(uri, null, null);
        } catch (RuntimeException e) {
            Log.w(TAG, "no refresh", e);
        }
    }

    // Drive's app answers at once with what it had, marked as loading, and
    // tells when the server's answer is there: read before that, the file is
    // the one before the other device's last save.
    private static void waitForNewest(ContentResolver resolver, Uri uri) {
        refresh(resolver, uri);
        long end = SystemClock.elapsedRealtime() + FRESH_MS;
        String[] columns = { DocumentsContract.Document.COLUMN_LAST_MODIFIED };
        while (SystemClock.elapsedRealtime() < end) {
            CountDownLatch changed = new CountDownLatch(1);
            ContentObserver observer = new ContentObserver(null) {
                @Override
                public void onChange(boolean self) {
                    changed.countDown();
                }
            };
            try (Cursor cursor = resolver.query(uri, columns, null, null, null)) {
                Bundle extras = cursor != null ? cursor.getExtras() : null;
                if (extras == null || !extras.getBoolean(DocumentsContract.EXTRA_LOADING)) {
                    return;
                }
                cursor.registerContentObserver(observer);
                try {
                    changed.await(FRESH_STEP_MS, TimeUnit.MILLISECONDS);
                } finally {
                    cursor.unregisterContentObserver(observer);
                }
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
                return;
            } catch (RuntimeException e) {
                // The reading says what is wrong.
                Log.w(TAG, "file not asked for", e);
                return;
            }
        }
    }

    private static final class DocumentRemote implements SharedSaves.Remote {
        private final ContentResolver resolver;
        private final Uri uri;

        DocumentRemote(ContentResolver resolver, Uri uri) {
            this.resolver = resolver;
            this.uri = uri;
        }

        @Override
        public void read(File file) throws IOException {
            waitForNewest(resolver, uri);
            try (InputStream in = resolver.openInputStream(uri)) {
                if (in == null) {
                    throw new IOException("can't read " + uri);
                }
                SharedSaves.copy(in, file);
            }
        }

        @Override
        public void write(File file) throws IOException {
            // "wt": shorter than before, nothing of the old file stays.
            try (InputStream in = new FileInputStream(file); OutputStream out = resolver.openOutputStream(uri, "wt")) {
                if (out == null) {
                    throw new IOException("can't write " + uri);
                }
                byte[] buffer = new byte[65536];
                int read;
                while ((read = in.read(buffer)) > 0) {
                    out.write(buffer, 0, read);
                }
            }
        }
    }

    private interface Action<T> {
        T run() throws IOException;
    }

    // One sync at a time, in all the app's processes.
    private static synchronized <T> T locked(Games.Game game, Action<T> action) throws IOException {
        try (RandomAccessFile lockFile = new RandomAccessFile(new File(game.data, LOCK), "rw");
             FileLock ignored = lockFile.getChannel().lock()) {
            return action.run();
        }
    }

    private static Properties settings(Games.Game game) {
        Properties settings = new Properties();
        File file = new File(game.data, SETTINGS);
        if (file.isFile()) {
            try (InputStream in = new FileInputStream(file)) {
                settings.load(in);
            } catch (IOException | IllegalArgumentException e) {
                Log.w(TAG, "settings not read", e);
            }
        }
        return settings;
    }

    private static void write(Properties settings, File file) throws IOException {
        File temporary = new File(file.getPath() + ".tmp");
        try (FileOutputStream out = new FileOutputStream(temporary)) {
            settings.store(out, null);
            out.getFD().sync();
        }
        if (!temporary.renameTo(file)) {
            throw new IOException("can't write " + file);
        }
    }
}
