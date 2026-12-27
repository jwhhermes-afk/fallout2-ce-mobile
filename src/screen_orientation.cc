#include "screen_orientation.h"

#include <stdlib.h>

#include <algorithm>

#include <SDL.h>

#ifdef __ANDROID__
#include <jni.h>
#endif

#include "action_log.h"
#include "debug.h"
#include "input.h"
#include "map.h"
#include "mouse.h"
#include "mui.h"
#include "settings.h"
#include "svga.h"
#include "touch.h"
#include "touch_controls.h"
#include "window_manager.h"
#include "world_view.h"

namespace fallout {

namespace {

    // How the device is held, `HeldOrientation`'s: -1 - not known.
    constexpr int kHeldUnknown = -1;

    bool gWatchingHold = false;

#ifdef __ANDROID__
    // A method of `MainActivity`: [value] for those taking a flag (nothing
    // returned), else what it returns.
    int callActivity(const char* name, const char* signature, const bool* value)
    {
        JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
        jobject activity = static_cast<jobject>(SDL_AndroidGetActivity());
        if (env == nullptr || activity == nullptr) {
            return kHeldUnknown;
        }

        int result = kHeldUnknown;
        jclass activityClass = env->GetObjectClass(activity);
        jmethodID method = env->GetMethodID(activityClass, name, signature);
        if (method != nullptr) {
            if (value != nullptr) {
                env->CallVoidMethod(activity, method, static_cast<jboolean>(*value));
            } else {
                result = env->CallIntMethod(activity, method);
            }
        }
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            result = kHeldUnknown;
        }
        env->DeleteLocalRef(activityClass);
        env->DeleteLocalRef(activity);
        return result;
    }
#endif

    // Android turns the display some frames later, the renderer follows its
    // new size then (`handleWindowSizeChanged`).
    void turnDisplay(bool portrait)
    {
#ifdef __ANDROID__
        callActivity("setPortrait", "(Z)V", &portrait);
#else
        (void)portrait;
#endif
    }

    void watchHold(bool watch)
    {
        if (gWatchingHold == watch) {
            return;
        }
        gWatchingHold = watch;
#ifdef __ANDROID__
        callActivity("watchHold", "(Z)V", &watch);
#endif
    }

    int heldOrientation()
    {
#ifdef __ANDROID__
        return callActivity("heldOrientation", "()I", nullptr);
#else
        return kHeldUnknown;
#endif
    }

    void screenSetPortrait(bool portrait)
    {
        int oldWidth;
        int oldHeight;
        int width;
        int height;
        SDL_DisplayMode display;
        if (SDL_GetDesktopDisplayMode(0, &display) != 0
            || !screenLogicalSize(!portrait, &oldWidth, &oldHeight)
            || !screenLogicalSize(portrait, &width, &height)) {
            return;
        }

        actionLog("screen %s", portrait ? "upright" : "sideways");

        // Fingers down now are where they were on the other screen.
        muiCancelTouches();
        touch_cancel_all();

        // The map as large as it was: a game pixel is another part of the display.
        float longSide = static_cast<float>(std::max(display.w, display.h));
        float shortSide = static_cast<float>(std::min(display.w, display.h));
        float oldScale = (portrait ? longSide : shortSide) / oldWidth;
        float scale = (portrait ? shortSide : longSide) / width;
        settings.world_view.zoom = std::clamp(settings.world_view.zoom * oldScale / scale, settings.world_view.zoom_min, settings.world_view.zoom_max);

        settings.touch.portrait = portrait;
        if (!screenResize(width, height) || !windowManagerHandleScreenResized() || !isoHandleScreenResized()) {
            // Out of memory: nothing to go back to.
            debugPrint("\nscreenSetPortrait: no %dx%d screen", width, height);
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, nullptr, "Not enough memory for the screen", nullptr);
            exit(1);
        }

        _mouse_set_position(width / 2, height / 2);
        muiInvalidateLayout();
        windowRefreshAll(&_scr_size);
        turnDisplay(portrait);
        settingsSave();
    }

} // namespace

bool screenOrientationCanChange()
{
#if FALLOUT_TOUCH_ONLY && !defined(__EMSCRIPTEN__)
    return true;
#else
    return false;
#endif
}

bool screenIsPortrait()
{
    return settings.touch.portrait;
}

ScreenOrientation screenOrientationChosen()
{
    if (settings.touch.orientation < 0) {
        return screenIsPortrait() ? SCREEN_ORIENTATION_UPRIGHT : SCREEN_ORIENTATION_SIDEWAYS;
    }
    return static_cast<ScreenOrientation>(settings.touch.orientation);
}

void screenOrientationUpdate()
{
    if (!screenOrientationCanChange()) {
        return;
    }

    ScreenOrientation chosen = screenOrientationChosen();
    watchHold(chosen == SCREEN_ORIENTATION_AUTO);

    bool portrait = screenIsPortrait();
    if (chosen == SCREEN_ORIENTATION_AUTO) {
        int held = heldOrientation();
        if (held != kHeldUnknown) {
            portrait = held == SCREEN_ORIENTATION_UPRIGHT;
        }
    } else {
        portrait = chosen == SCREEN_ORIENTATION_UPRIGHT;
    }

    if (portrait == screenIsPortrait()
        || windowGetWindow(gIsoWindow) == nullptr
        || mapIsLoading()
        || windowManagerHasScreenWindow()
        || touchControlsMenuIsOpen()) {
        return;
    }
    screenSetPortrait(portrait);
}

} // namespace fallout
