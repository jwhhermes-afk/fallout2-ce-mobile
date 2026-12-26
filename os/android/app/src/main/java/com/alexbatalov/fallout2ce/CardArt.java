package com.alexbatalov.fallout2ce;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.ClipData;
import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.MediaStore;
import android.util.Log;
import android.widget.Toast;

import java.io.BufferedOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.Enumeration;
import java.util.Locale;
import java.util.zip.Deflater;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;
import java.util.zip.ZipOutputStream;

// The player's own pictures for the character screen (card_art.h): chosen
// with the system's picker, the game's originals saved to the gallery or
// all at once as an archive.
final class CardArt {
    static final int REQUEST = 0x4341;
    static final int REQUEST_ARCHIVE = 0x4342;

    private static final String TAG = "CardArt";
    private static final String STATE_PATH = "cardArtPath";
    private static final String ALBUM = "F2 Pip";
    // Longest side read, larger pictures are read reduced.
    private static final int MAX_SIDE = 3000;
    // Largest file read from an archive.
    private static final long MAX_FILE = 64L * 1024 * 1024;

    // Where the picture being chosen goes.
    private static String path;

    private CardArt() {
    }

    static void saveState(Bundle state) {
        state.putString(STATE_PATH, path);
    }

    static void restoreState(Bundle state) {
        if (state != null && path == null) {
            path = state.getString(STATE_PATH);
        }
    }

    static void choose(Activity activity, String target) {
        path = target;
        Intent intent = new Intent(Intent.ACTION_GET_CONTENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("image/*");
        try {
            activity.startActivityForResult(intent, REQUEST);
        } catch (ActivityNotFoundException e) {
            Log.w(TAG, "no picker", e);
            toast(activity, activity.getString(R.string.card_art_no_picker));
        }
    }

    // [picture]: null when nothing was chosen.
    static void chosen(Activity activity, Uri picture) {
        final String target = path;
        path = null;
        if (picture == null || target == null) {
            return;
        }
        new Thread(() -> {
            boolean set = false;
            try {
                set = set(activity.getContentResolver(), picture, target);
            } catch (IOException | RuntimeException | OutOfMemoryError | UnsatisfiedLinkError e) {
                Log.w(TAG, "picture not read", e);
            }
            if (!set) {
                activity.runOnUiThread(() -> toast(activity, activity.getString(R.string.card_art_failed)));
            }
        }, TAG).start();
    }

    private interface Source {
        InputStream open() throws IOException;
    }

    private static boolean set(ContentResolver resolver, Uri picture, String target) throws IOException {
        Bitmap bitmap = decode(() -> resolver.openInputStream(picture));
        return bitmap != null && set(pixelsOf(bitmap), bitmap.getWidth(), bitmap.getHeight(), target);
    }

    private static boolean set(int[] pixels, int width, int height, String target) {
        File folder = new File(target).getParentFile();
        if (folder == null || (!folder.isDirectory() && !folder.mkdirs())) {
            return false;
        }
        return MainActivity.nativeSetCardArt(target, pixels, width, height);
    }

    private static int[] pixelsOf(Bitmap bitmap) {
        int width = bitmap.getWidth();
        int height = bitmap.getHeight();
        int[] pixels = new int[width * height];
        bitmap.getPixels(pixels, 0, width, 0, 0, width, height);
        return pixels;
    }

    // Null when it isn't a picture.
    private static Bitmap decode(Source source) throws IOException {
        BitmapFactory.Options options = new BitmapFactory.Options();
        options.inJustDecodeBounds = true;
        try (InputStream in = source.open()) {
            BitmapFactory.decodeStream(in, null, options);
        }
        if (options.outWidth <= 0 || options.outHeight <= 0) {
            return null;
        }

        options.inJustDecodeBounds = false;
        options.inPreferredConfig = Bitmap.Config.ARGB_8888;
        options.inSampleSize = 1;
        while (Math.max(options.outWidth, options.outHeight) / options.inSampleSize > MAX_SIDE) {
            options.inSampleSize *= 2;
        }
        try (InputStream in = source.open()) {
            return BitmapFactory.decodeStream(in, null, options);
        }
    }

    static void chooseArchive(Activity activity) {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        // Not every app knows an archive's type.
        intent.setType("*/*");
        try {
            activity.startActivityForResult(intent, REQUEST_ARCHIVE);
        } catch (ActivityNotFoundException e) {
            Log.w(TAG, "no picker", e);
            toast(activity, activity.getString(R.string.card_art_no_picker));
        }
    }

    static void archiveChosen(Activity activity, Uri archive) {
        toast(activity, activity.getString(R.string.card_art_loading));
        new Thread(() -> {
            String result;
            File copy = null;
            try {
                // An archive is read well only as a file.
                copy = File.createTempFile("card-art", ".zip", activity.getCacheDir());
                try (InputStream in = activity.getContentResolver().openInputStream(archive);
                     OutputStream out = new FileOutputStream(copy)) {
                    if (in == null) {
                        throw new IOException("no stream");
                    }
                    byte[] buffer = new byte[64 * 1024];
                    for (int read = in.read(buffer); read >= 0; read = in.read(buffer)) {
                        out.write(buffer, 0, read);
                    }
                }
                int[] counts = setFromArchive(copy);
                if (counts[1] != 0) {
                    result = activity.getString(R.string.card_art_loaded_partly, counts[0], counts[1]);
                } else if (counts[0] != 0) {
                    result = activity.getString(R.string.card_art_loaded, counts[0]);
                } else {
                    result = activity.getString(R.string.card_art_loaded_none);
                }
            } catch (IOException | RuntimeException e) {
                Log.w(TAG, "archive not read", e);
                result = activity.getString(R.string.card_art_load_failed);
            } finally {
                if (copy != null && !copy.delete()) {
                    Log.w(TAG, "copy not deleted");
                }
            }
            final String message = result;
            activity.runOnUiThread(() -> toast(activity, message));
        }, TAG).start();
    }

    // How many pictures are set and how many can't be.
    private static int[] setFromArchive(File file) throws IOException {
        int[] counts = { 0, 0 };
        // Only the numbers of the names matter, any other letters will do.
        try (ZipFile zip = new ZipFile(file, StandardCharsets.ISO_8859_1)) {
            for (Enumeration<? extends ZipEntry> entries = zip.entries(); entries.hasMoreElements();) {
                ZipEntry entry = entries.nextElement();
                int number = entry.isDirectory() ? -1 : numberOf(entry.getName());
                String target = number >= 0 ? MainActivity.nativeCardArtPath(number) : null;
                if (target == null) {
                    continue;
                }
                boolean set = false;
                try {
                    Bitmap bitmap = entry.getSize() <= MAX_FILE ? decode(() -> zip.getInputStream(entry)) : null;
                    if (bitmap != null) {
                        int width = bitmap.getWidth();
                        int height = bitmap.getHeight();
                        int[] pixels = pixelsOf(bitmap);
                        bitmap.recycle();
                        if (isOriginal(pixels)) {
                            continue;
                        }
                        set = set(pixels, width, height, target);
                    }
                } catch (IOException | RuntimeException | OutOfMemoryError e) {
                    Log.w(TAG, "picture " + number + " not read", e);
                }
                counts[set ? 0 : 1]++;
            }
        }
        return counts;
    }

    // The number a picture's name in the archive starts with ("007 Name.png"
    // is 7), -1 for other files.
    static int numberOf(String path) {
        String name = path.substring(Math.max(path.lastIndexOf('/'), path.lastIndexOf('\\')) + 1);
        String lower = name.toLowerCase(Locale.ROOT);
        if (!lower.endsWith(".png") && !lower.endsWith(".jpg") && !lower.endsWith(".jpeg") && !lower.endsWith(".webp")) {
            return -1;
        }
        int number = 0;
        for (int index = 0; index < 3; index++) {
            char digit = name.charAt(index);
            if (digit < '0' || digit > '9') {
                return -1;
            }
            number = number * 10 + digit - '0';
        }
        char next = name.charAt(3);
        return next >= '0' && next <= '9' ? -1 : number;
    }

    // The game's own picture, left in the archive as it was saved: on brown
    // paper. The redrawn ones are green or black and white.
    static boolean isOriginal(int[] pixels) {
        long red = 0;
        long blue = 0;
        for (int pixel : pixels) {
            red += (pixel >> 16) & 0xFF;
            blue += pixel & 0xFF;
        }
        return red - blue > 20L * pixels.length;
    }

    // On the game's thread. Before Android 10 it takes a permission the app
    // doesn't ask for.
    static boolean saveToGallery(Activity activity, String name, byte[] png) {
        if (Build.VERSION.SDK_INT < 29) {
            return false;
        }
        ContentValues values = new ContentValues();
        values.put(MediaStore.MediaColumns.DISPLAY_NAME, name + ".png");
        values.put(MediaStore.MediaColumns.MIME_TYPE, "image/png");
        values.put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_PICTURES + "/" + ALBUM);
        if (write(activity.getContentResolver(), MediaStore.Images.Media.EXTERNAL_CONTENT_URI, values, out -> out.write(png)) == null) {
            return false;
        }
        activity.runOnUiThread(() -> toast(activity, activity.getString(R.string.card_art_saved, ALBUM)));
        return true;
    }

    // On the game's thread, false before Android 10 as above. The archive is
    // made on its own thread, then offered to other apps.
    static boolean saveArchive(Activity activity, int count) {
        if (Build.VERSION.SDK_INT < 29) {
            return false;
        }
        final String name = activity.getString(R.string.card_art_archive) + ".zip";
        activity.runOnUiThread(() -> toast(activity, activity.getString(R.string.card_art_archive_making)));
        new Thread(() -> {
            Uri archive = null;
            try {
                ContentValues values = new ContentValues();
                values.put(MediaStore.MediaColumns.DISPLAY_NAME, name);
                values.put(MediaStore.MediaColumns.MIME_TYPE, "application/zip");
                values.put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS);
                archive = write(activity.getContentResolver(), MediaStore.Downloads.EXTERNAL_CONTENT_URI, values, out -> writeArchive(out, count));
            } finally {
                MainActivity.nativeCardArtOriginalsDone();
            }
            final Uri saved = archive;
            activity.runOnUiThread(() -> {
                if (saved == null) {
                    toast(activity, activity.getString(R.string.card_art_archive_failed));
                    return;
                }
                toast(activity, activity.getString(R.string.card_art_archive_saved, name));
                share(activity, saved, name);
            });
        }, TAG).start();
        return true;
    }

    private static void writeArchive(OutputStream out, int count) throws IOException {
        ZipOutputStream zip = new ZipOutputStream(new BufferedOutputStream(out));
        // PNG doesn't get any smaller.
        zip.setLevel(Deflater.NO_COMPRESSION);
        for (int index = 0; index < count; index++) {
            String name = MainActivity.nativeCardArtOriginalName(index);
            int[] picture = MainActivity.nativeCardArtOriginal(index);
            if (name == null || picture == null) {
                throw new IOException("no picture " + index);
            }
            int width = picture[0];
            int height = picture[1];
            Bitmap bitmap = Bitmap.createBitmap(picture, 2, width, width, height, Bitmap.Config.ARGB_8888);
            zip.putNextEntry(new ZipEntry(name + ".png"));
            boolean written = bitmap.compress(Bitmap.CompressFormat.PNG, 100, zip);
            bitmap.recycle();
            if (!written) {
                throw new IOException("picture " + index + " not written");
            }
            zip.closeEntry();
        }
        zip.finish();
        zip.flush();
    }

    private static void share(Activity activity, Uri archive, String name) {
        Intent intent = new Intent(Intent.ACTION_SEND);
        intent.setType("application/zip");
        intent.putExtra(Intent.EXTRA_STREAM, archive);
        intent.setClipData(ClipData.newRawUri(name, archive));
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        try {
            activity.startActivity(Intent.createChooser(intent, name));
        } catch (RuntimeException e) {
            // It's in the downloads anyway.
            Log.w(TAG, "archive not offered", e);
        }
    }

    private interface Content {
        void write(OutputStream out) throws IOException;
    }

    // A new file of the device's shared storage, null when it can't be
    // written. Android 10 and later.
    private static Uri write(ContentResolver resolver, Uri collection, ContentValues values, Content content) {
        Uri file = null;
        try {
            values.put(MediaStore.MediaColumns.IS_PENDING, 1);
            file = resolver.insert(collection, values);
            if (file == null) {
                return null;
            }
            try (OutputStream out = resolver.openOutputStream(file)) {
                if (out == null) {
                    throw new IOException("no stream");
                }
                content.write(out);
            }
            values.clear();
            values.put(MediaStore.MediaColumns.IS_PENDING, 0);
            resolver.update(file, values, null, null);
            return file;
        } catch (IOException | RuntimeException | OutOfMemoryError e) {
            Log.w(TAG, "file not saved", e);
            if (file != null) {
                resolver.delete(file, null, null);
            }
            return null;
        }
    }

    private static void toast(Activity activity, String text) {
        Toast.makeText(activity, text, Toast.LENGTH_LONG).show();
    }
}
