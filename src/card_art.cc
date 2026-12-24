#include "card_art.h"

#include <cstdio>

#include <atomic>

#include <lodepng.h>

#include "card_art_ink.h"
#include "color.h"

#ifdef __ANDROID__
#include <SDL.h>
#include <jni.h>

#include "platform/android/paths.h"
#endif

namespace fallout {

namespace {

    // About twice the size it's shown at on a phone, enough for a tablet.
    constexpr int kMaxWidth = 960;
    constexpr int kMaxHeight = 720;

    std::atomic<unsigned int> gVersion { 1 };

    std::string pathOf(int fid)
    {
        std::string name = "card-art/" + std::to_string(fid) + ".png";
#ifdef __ANDROID__
        return androidAppFile(name.c_str());
#else
        return name;
#endif
    }

    // The picture as the game shows it on its card, empty when it can't be
    // read.
    std::vector<unsigned char> originalPicture(const FrmId& frmId, int* width, int* height)
    {
        FrmImage image;
        if (!image.lock(frmId) || image.getData() == nullptr || image.getWidth() <= 0 || image.getHeight() <= 0) {
            return {};
        }
        *width = image.getWidth();
        *height = image.getHeight();
        std::vector<unsigned char> rgba(static_cast<size_t>(*width) * *height * 4, 255);
        for (size_t index = 0; index < static_cast<size_t>(*width) * *height; index++) {
            // Transparent: white paper.
            unsigned char color = image.getData()[index];
            for (int channel = 0; color != 0 && channel < 3; channel++) {
                rgba[index * 4 + channel] = static_cast<unsigned char>(_cmap[color * 3 + channel] << 2);
            }
        }
        return rgba;
    }

#ifdef __ANDROID__
    // Local references of a call from the game's thread, which never returns
    // to Java by itself.
    struct Bridge {
        JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
        jobject activity = nullptr;
        jclass type = nullptr;
        bool ready = false;

        Bridge()
        {
            if (env == nullptr || env->PushLocalFrame(16) != 0) {
                return;
            }
            ready = true;
            activity = static_cast<jobject>(SDL_AndroidGetActivity());
            type = activity != nullptr ? env->GetObjectClass(activity) : nullptr;
        }

        ~Bridge()
        {
            if (!ready) {
                return;
            }
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
            }
            env->PopLocalFrame(nullptr);
        }

        jmethodID method(const char* name, const char* signature)
        {
            return type != nullptr ? env->GetMethodID(type, name, signature) : nullptr;
        }
    };
#endif

} // namespace

bool cardArtCanChoose()
{
#ifdef __ANDROID__
    return true;
#else
    return false;
#endif
}

unsigned int cardArtVersion()
{
    return gVersion;
}

bool cardArtExists(const FrmId& frmId)
{
    FILE* stream = fopen(pathOf(frmId.fid()).c_str(), "rb");
    if (stream == nullptr) {
        return false;
    }
    fclose(stream);
    return true;
}

bool cardArtLoad(const FrmId& frmId, std::vector<unsigned char>& alpha, int* width, int* height)
{
    if (!cardArtExists(frmId)) {
        return false;
    }
    unsigned int pictureWidth = 0;
    unsigned int pictureHeight = 0;
    if (lodepng::decode(alpha, pictureWidth, pictureHeight, pathOf(frmId.fid()), LCT_GREY, 8) != 0
        || pictureWidth == 0 || pictureHeight == 0
        || pictureWidth > static_cast<unsigned int>(kMaxWidth) || pictureHeight > static_cast<unsigned int>(kMaxHeight)) {
        return false;
    }
    *width = static_cast<int>(pictureWidth);
    *height = static_cast<int>(pictureHeight);
    return true;
}

void cardArtChoose(const FrmId& frmId)
{
#ifdef __ANDROID__
    Bridge bridge;
    jmethodID method = bridge.method("chooseCardArt", "(Ljava/lang/String;)V");
    if (method == nullptr) {
        return;
    }
    jstring path = bridge.env->NewStringUTF(pathOf(frmId.fid()).c_str());
    if (path != nullptr) {
        bridge.env->CallVoidMethod(bridge.activity, method, path);
    }
#endif
}

void cardArtRemove(const FrmId& frmId)
{
    remove(pathOf(frmId.fid()).c_str());
    gVersion++;
}

bool cardArtSaveOriginal(const FrmId& frmId, const std::u32string& name)
{
#ifdef __ANDROID__
    // Large enough to be read well by whatever redraws it.
    constexpr int kScale = 6;

    int width = 0;
    int height = 0;
    std::vector<unsigned char> rgba = originalPicture(frmId, &width, &height);
    rgba = cardArtEnlarge(rgba, width, height, kScale);
    std::vector<unsigned char> encoded;
    if (rgba.empty() || lodepng::encode(encoded, rgba, static_cast<unsigned int>(width * kScale), static_cast<unsigned int>(height * kScale)) != 0) {
        return false;
    }

    Bridge bridge;
    jmethodID method = bridge.method("saveToGallery", "(Ljava/lang/String;[B)Z");
    if (method == nullptr) {
        return false;
    }
    // Letters of the game's languages are all single UTF-16 units.
    std::u16string units(name.begin(), name.end());
    jstring title = bridge.env->NewString(reinterpret_cast<const jchar*>(units.data()), static_cast<jsize>(units.size()));
    jbyteArray data = title != nullptr ? bridge.env->NewByteArray(static_cast<jsize>(encoded.size())) : nullptr;
    if (data == nullptr) {
        return false;
    }
    bridge.env->SetByteArrayRegion(data, 0, static_cast<jsize>(encoded.size()), reinterpret_cast<const jbyte*>(encoded.data()));
    bool saved = bridge.env->CallBooleanMethod(bridge.activity, method, title, data);
    return saved && !bridge.env->ExceptionCheck();
#else
    return false;
#endif
}

} // namespace fallout

#ifdef __ANDROID__
// The chosen picture ([pixels]: Android's ARGB) becomes the card's, off the
// game's thread. False: no lines on it, or it can't be written.
extern "C" JNIEXPORT jboolean JNICALL Java_com_alexbatalov_fallout2ce_MainActivity_nativeSetCardArt(JNIEnv* env, jclass clazz, jstring path, jintArray pixels, jint width, jint height)
{
    if (path == nullptr || pixels == nullptr || width <= 0 || height <= 0 || env->GetArrayLength(pixels) != width * height) {
        return JNI_FALSE;
    }
    std::vector<jint> argb(static_cast<size_t>(width) * height);
    env->GetIntArrayRegion(pixels, 0, static_cast<jsize>(argb.size()), argb.data());
    std::vector<unsigned char> rgba(argb.size() * 4);
    for (size_t index = 0; index < argb.size(); index++) {
        unsigned int color = static_cast<unsigned int>(argb[index]);
        rgba[index * 4] = (color >> 16) & 0xFF;
        rgba[index * 4 + 1] = (color >> 8) & 0xFF;
        rgba[index * 4 + 2] = color & 0xFF;
        rgba[index * 4 + 3] = color >> 24;
    }

    fallout::CardArtInk ink;
    if (!fallout::cardArtInkFromPicture(rgba.data(), width, height, fallout::kMaxWidth, fallout::kMaxHeight, &ink)) {
        return JNI_FALSE;
    }

    const char* chars = env->GetStringUTFChars(path, nullptr);
    if (chars == nullptr) {
        return JNI_FALSE;
    }
    std::string target = chars;
    env->ReleaseStringUTFChars(path, chars);

    // Complete before it takes the picture's place.
    std::string part = target + ".part";
    if (lodepng::encode(part, ink.alpha, static_cast<unsigned int>(ink.width), static_cast<unsigned int>(ink.height), LCT_GREY, 8) != 0
        || rename(part.c_str(), target.c_str()) != 0) {
        remove(part.c_str());
        return JNI_FALSE;
    }
    fallout::gVersion++;
    return JNI_TRUE;
}
#endif
