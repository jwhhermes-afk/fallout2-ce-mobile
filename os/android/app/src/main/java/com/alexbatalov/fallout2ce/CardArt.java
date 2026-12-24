package com.alexbatalov.fallout2ce;

import android.app.Activity;
import android.content.ActivityNotFoundException;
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

import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

// The player's own pictures for the character screen (card_art.h): chosen
// with the system's picker, the game's originals saved to the gallery.
final class CardArt {
    static final int REQUEST = 0x4341;

    private static final String TAG = "CardArt";
    private static final String STATE_PATH = "cardArtPath";
    private static final String ALBUM = "F2 Pip";
    // Longest side read, larger pictures are read reduced.
    private static final int MAX_SIDE = 3000;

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

    private static boolean set(ContentResolver resolver, Uri picture, String target) throws IOException {
        BitmapFactory.Options options = new BitmapFactory.Options();
        options.inJustDecodeBounds = true;
        decode(resolver, picture, options);
        if (options.outWidth <= 0 || options.outHeight <= 0) {
            return false;
        }

        options.inJustDecodeBounds = false;
        options.inPreferredConfig = Bitmap.Config.ARGB_8888;
        options.inSampleSize = 1;
        while (Math.max(options.outWidth, options.outHeight) / options.inSampleSize > MAX_SIDE) {
            options.inSampleSize *= 2;
        }
        Bitmap bitmap = decode(resolver, picture, options);
        if (bitmap == null) {
            return false;
        }

        int width = bitmap.getWidth();
        int height = bitmap.getHeight();
        int[] pixels = new int[width * height];
        bitmap.getPixels(pixels, 0, width, 0, 0, width, height);
        bitmap.recycle();

        File folder = new File(target).getParentFile();
        if (folder == null || (!folder.isDirectory() && !folder.mkdirs())) {
            return false;
        }
        return MainActivity.nativeSetCardArt(target, pixels, width, height);
    }

    private static Bitmap decode(ContentResolver resolver, Uri picture, BitmapFactory.Options options) throws IOException {
        try (InputStream in = resolver.openInputStream(picture)) {
            return BitmapFactory.decodeStream(in, null, options);
        }
    }

    // On the game's thread. Before Android 10 it takes a permission the app
    // doesn't ask for.
    static boolean saveToGallery(Activity activity, String name, byte[] png) {
        if (Build.VERSION.SDK_INT < 29) {
            return false;
        }
        ContentResolver resolver = activity.getContentResolver();
        Uri picture = null;
        try {
            ContentValues values = new ContentValues();
            values.put(MediaStore.MediaColumns.DISPLAY_NAME, name + ".png");
            values.put(MediaStore.MediaColumns.MIME_TYPE, "image/png");
            values.put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_PICTURES + "/" + ALBUM);
            values.put(MediaStore.MediaColumns.IS_PENDING, 1);
            picture = resolver.insert(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, values);
            if (picture == null) {
                return false;
            }
            try (OutputStream out = resolver.openOutputStream(picture)) {
                if (out == null) {
                    throw new IOException("no stream");
                }
                out.write(png);
            }
            values.clear();
            values.put(MediaStore.MediaColumns.IS_PENDING, 0);
            resolver.update(picture, values, null, null);
        } catch (IOException | RuntimeException e) {
            Log.w(TAG, "picture not saved", e);
            if (picture != null) {
                resolver.delete(picture, null, null);
            }
            return false;
        }
        activity.runOnUiThread(() -> toast(activity, activity.getString(R.string.card_art_saved, ALBUM)));
        return true;
    }

    private static void toast(Activity activity, String text) {
        Toast.makeText(activity, text, Toast.LENGTH_LONG).show();
    }
}
