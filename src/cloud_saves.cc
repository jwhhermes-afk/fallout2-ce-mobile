#include "cloud_saves.h"

#include "input.h"
#include "loadsave.h"

#ifdef __ANDROID__
#include <SDL.h>
#include <jni.h>
#endif

namespace fallout {

namespace {

    // CloudSaves.java's state.
    constexpr int kChecking = 2;
    constexpr int kFailed = 4;
    constexpr int kWaiting = 8;

    constexpr unsigned int kUpdateMs = 500;

    int gState = 0;
    unsigned int gStateTime = 0;
    bool gStateKnown = false;

    // MainActivity's [method], 0 without it.
    int callActivity(const char* method)
    {
        int result = 0;
#ifdef __ANDROID__
        JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
        jobject activity = static_cast<jobject>(SDL_AndroidGetActivity());
        if (env == nullptr || activity == nullptr) {
            return 0;
        }
        jclass activityClass = env->GetObjectClass(activity);
        jmethodID methodId = env->GetMethodID(activityClass, method, "()I");
        if (methodId != nullptr) {
            result = env->CallIntMethod(activity, methodId);
        }
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            result = 0;
        }
        env->DeleteLocalRef(activityClass);
        env->DeleteLocalRef(activity);
#endif
        return result;
    }

    void readState()
    {
        if (gStateKnown && getTicksSince(gStateTime) < kUpdateMs) {
            return;
        }
        gState = callActivity("cloudSavesState");
        gStateTime = getTicks();
        gStateKnown = true;
    }

} // namespace

bool cloudSavesSupported()
{
#ifdef __ANDROID__
    return true;
#else
    return false;
#endif
}

bool cloudSavesAreChecked()
{
    readState();
    return (gState & kChecking) != 0;
}

bool cloudSavesFailed()
{
    readState();
    return (gState & kFailed) != 0;
}

int cloudSavesUpdate()
{
    readState();
    if ((gState & kWaiting) == 0) {
        return 0;
    }

    // Moved in on this thread, which writes the saves and their records too.
    int count = callActivity("cloudSavesCommit");
    gStateKnown = false;
    if (count > 0) {
        lsgMobileSavesMayHaveChanged();
    }
    return count;
}

} // namespace fallout
