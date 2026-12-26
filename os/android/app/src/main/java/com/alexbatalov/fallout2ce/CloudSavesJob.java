package com.alexbatalov.fallout2ce;

import android.app.job.JobParameters;
import android.app.job.JobService;
import android.util.Log;

import java.io.IOException;

// The sync of a game that was left (CloudSaves), in a process of its own.
public class CloudSavesJob extends JobService {
    static final int ID = 1;
    static final String GAME = "game";

    private static final String TAG = "CloudSavesJob";

    @Override
    public boolean onStartJob(JobParameters params) {
        String id = params.getExtras().getString(GAME);
        new Thread(() -> {
            boolean again = false;
            try {
                CloudSaves.sync(this, Games.get(this, id), CloudSaves.WHY_LEFT);
            } catch (SecurityException e) {
                // The file is gone or closed to the app: said on its screen.
                Log.w(TAG, "no access", e);
            } catch (IOException | RuntimeException e) {
                Log.w(TAG, "not synced", e);
                again = true;
            }
            jobFinished(params, again);
        }, TAG).start();
        return true;
    }

    @Override
    public boolean onStopJob(JobParameters params) {
        return true;
    }
}
