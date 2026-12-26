#include "card_art.h"

#include <cstdio>
#include <cstring>

#include <atomic>
#include <mutex>
#include <set>
#include <string>
#include <utility>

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

    // Large enough to be read well by whatever redraws it.
    constexpr int kOriginalScale = 6;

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

    // One of the game's pictures for the archive.
    struct Original {
        std::u16string name;
        int width = 0;
        int height = 0;
        std::vector<unsigned char> rgba;
    };

    // Of the archive being written.
    std::mutex gOriginalsMutex;
    std::vector<Original> gOriginals;

    // "007 Name", without what a file's name can't have.
    std::u16string originalName(int index, const std::u32string& name, const char* fileName)
    {
        char number[16];
        snprintf(number, sizeof(number), "%03d ", index);
        std::u16string result(number, number + strlen(number));
        size_t start = result.size();
        // Letters of the game's languages are all single UTF-16 units.
        for (char32_t letter : name) {
            if (letter < 0x20 || letter > 0xFFFF || (letter < 0x80 && strchr("\\/:*?\"<>|", static_cast<char>(letter)) != nullptr)) {
                continue;
            }
            result += static_cast<char16_t>(letter);
        }
        if (result.size() == start) {
            for (const char* letter = fileName; *letter > 0x20 && *letter != '.'; letter++) {
                result += static_cast<char16_t>(*letter);
            }
        }
        return result;
    }

    std::vector<Original> readOriginals(std::u32string (*nameOf)(SkillDexFrameId frameId))
    {
        std::vector<Original> originals;
        std::set<std::string> files;
        for (int index = 0; index <= FrmId::kMaxFrameId; index++) {
            SkillDexFrameId frameId = static_cast<SkillDexFrameId>(index);
            SkillDexFrmId frmId = frameId;
            char fileName[COMPAT_MAX_PATH];
            if (artCopyFileName(frmId, fileName) != 0) {
                break;
            }
            // The list has some files twice: again only for another thing.
            std::u32string name = nameOf(frameId);
            if (!files.insert(fileName).second && name.empty()) {
                continue;
            }
            Original original;
            original.rgba = originalPicture(frmId, &original.width, &original.height);
            if (!original.rgba.empty()) {
                original.name = originalName(index, name, fileName);
                originals.push_back(std::move(original));
            }
        }
        return originals;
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

void cardArtChooseAll()
{
#ifdef __ANDROID__
    Bridge bridge;
    jmethodID method = bridge.method("chooseCardArtArchive", "()V");
    if (method != nullptr) {
        bridge.env->CallVoidMethod(bridge.activity, method);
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
    int width = 0;
    int height = 0;
    std::vector<unsigned char> rgba = originalPicture(frmId, &width, &height);
    rgba = cardArtEnlarge(rgba, width, height, kOriginalScale);
    std::vector<unsigned char> encoded;
    if (rgba.empty() || lodepng::encode(encoded, rgba, static_cast<unsigned int>(width * kOriginalScale), static_cast<unsigned int>(height * kOriginalScale)) != 0) {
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

bool cardArtSaveAll(std::u32string (*nameOf)(SkillDexFrameId frameId))
{
#ifdef __ANDROID__
    Bridge bridge;
    jmethodID method = bridge.method("saveCardArtArchive", "(I)Z");
    if (method == nullptr) {
        return false;
    }

    // Taken by the archive being written now.
    std::unique_lock<std::mutex> lock(gOriginalsMutex);
    if (!gOriginals.empty()) {
        return true;
    }
    gOriginals = readOriginals(nameOf);
    jint count = static_cast<jint>(gOriginals.size());
    lock.unlock();

    bool started = count != 0 && bridge.env->CallBooleanMethod(bridge.activity, method, count) && !bridge.env->ExceptionCheck();
    if (!started) {
        lock.lock();
        gOriginals.clear();
    }
    return started;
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

// Where the picture of the number in the game's list goes.
extern "C" JNIEXPORT jstring JNICALL Java_com_alexbatalov_fallout2ce_MainActivity_nativeCardArtPath(JNIEnv* env, jclass clazz, jint index)
{
    if (index < 0 || index > fallout::FrmId::kMaxFrameId) {
        return nullptr;
    }
    fallout::SkillDexFrmId frmId = static_cast<fallout::SkillDexFrameId>(index);
    return env->NewStringUTF(fallout::pathOf(frmId.fid()).c_str());
}

// The archive of the game's pictures, off the game's thread: the name of the
// one at [index].
extern "C" JNIEXPORT jstring JNICALL Java_com_alexbatalov_fallout2ce_MainActivity_nativeCardArtOriginalName(JNIEnv* env, jclass clazz, jint index)
{
    std::lock_guard<std::mutex> lock(fallout::gOriginalsMutex);
    if (index < 0 || static_cast<size_t>(index) >= fallout::gOriginals.size()) {
        return nullptr;
    }
    const std::u16string& name = fallout::gOriginals[index].name;
    return env->NewString(reinterpret_cast<const jchar*>(name.data()), static_cast<jsize>(name.size()));
}

// Its pixels, enlarged (Android's ARGB), after the width and the height.
extern "C" JNIEXPORT jintArray JNICALL Java_com_alexbatalov_fallout2ce_MainActivity_nativeCardArtOriginal(JNIEnv* env, jclass clazz, jint index)
{
    std::vector<unsigned char> rgba;
    int width;
    int height;
    {
        std::lock_guard<std::mutex> lock(fallout::gOriginalsMutex);
        if (index < 0 || static_cast<size_t>(index) >= fallout::gOriginals.size()) {
            return nullptr;
        }
        rgba = fallout::gOriginals[index].rgba;
        width = fallout::gOriginals[index].width;
        height = fallout::gOriginals[index].height;
    }
    rgba = fallout::cardArtEnlarge(rgba, width, height, fallout::kOriginalScale);

    std::vector<jint> pixels(2 + rgba.size() / 4);
    pixels[0] = width * fallout::kOriginalScale;
    pixels[1] = height * fallout::kOriginalScale;
    for (size_t pixel = 0; pixel < rgba.size() / 4; pixel++) {
        const unsigned char* color = &rgba[pixel * 4];
        pixels[2 + pixel] = static_cast<jint>(0xFF000000u | (color[0] << 16) | (color[1] << 8) | color[2]);
    }
    jintArray result = env->NewIntArray(static_cast<jsize>(pixels.size()));
    if (result != nullptr) {
        env->SetIntArrayRegion(result, 0, static_cast<jsize>(pixels.size()), pixels.data());
    }
    return result;
}

// The archive is written or failed.
extern "C" JNIEXPORT void JNICALL Java_com_alexbatalov_fallout2ce_MainActivity_nativeCardArtOriginalsDone(JNIEnv* env, jclass clazz)
{
    std::lock_guard<std::mutex> lock(fallout::gOriginalsMutex);
    fallout::gOriginals.clear();
}
#endif
