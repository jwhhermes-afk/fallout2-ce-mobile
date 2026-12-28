#include "vibration.h"

#include "input.h"
#include "settings.h"

#ifdef __ANDROID__
#include <SDL.h>
#include <jni.h>
#endif

namespace fallout {

namespace {

    struct VibrationEffect {
        int milliseconds;
        // 1-255.
        int strength;
    };

    // Indexed by `VibrationKind`.
    constexpr VibrationEffect kEffects[] = {
        { 12, 70 },
        { 35, 170 },
        { 140, 190 },
        { 45, 120 },
        { 130, 255 },
    };

    unsigned int gPlayingTime = 0;
    VibrationEffect gPlaying = { 0, 0 };

    // MainActivity's vibrate(): true if the device can. 0 ms only asks.
    bool vibrate(int milliseconds, int strength)
    {
        bool result = false;
#ifdef __ANDROID__
        JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
        jobject activity = static_cast<jobject>(SDL_AndroidGetActivity());
        if (env == nullptr || activity == nullptr) {
            return false;
        }
        jclass activityClass = env->GetObjectClass(activity);
        jmethodID methodId = env->GetMethodID(activityClass, "vibrate", "(II)Z");
        if (methodId != nullptr) {
            result = env->CallBooleanMethod(activity, methodId, milliseconds, strength) == JNI_TRUE;
        }
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            result = false;
        }
        env->DeleteLocalRef(activityClass);
        env->DeleteLocalRef(activity);
#endif
        return result;
    }

} // namespace

bool vibrationSupported()
{
    static const bool supported = vibrate(0, 0);
    return supported;
}

void vibrationPlay(VibrationKind kind)
{
    bool enabled = kind == VibrationKind::Button ? settings.touch.vibration_buttons : settings.touch.vibration_combat;
    if (!enabled || !vibrationSupported()) {
        return;
    }

    // A new one stops the one before it: a burst's many hits, a shot's end.
    const VibrationEffect& effect = kEffects[static_cast<int>(kind)];
    if (getTicksSince(gPlayingTime) < static_cast<unsigned int>(gPlaying.milliseconds) && effect.strength <= gPlaying.strength) {
        return;
    }

    gPlaying = effect;
    gPlayingTime = getTicks();
    vibrate(effect.milliseconds, effect.strength);
}

} // namespace fallout
