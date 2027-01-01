#include <android/log.h>
#include <dlfcn.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <jni.h>
#include <pthread.h>
#include <unistd.h>
#include <atomic>

#define LOG_TAG "VisualClient"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace vc {

struct Config {
    std::atomic<bool> menuOpen{false};
    std::atomic<bool> showFps{true};
    std::atomic<bool> showCrosshair{true};
    std::atomic<bool> showKeystrokes{false};
};

static Config g_cfg;
static std::atomic<bool> g_initialized{false};

using EglSwapBuffersFn = EGLBoolean (*)(EGLDisplay, EGLSurface);
static EglSwapBuffersFn g_origSwapBuffers = nullptr;

static void* initThread(void*) {
    LOGI("Background init thread started");

    void* eglHandle = nullptr;
    for (int i = 0; i < 60 && !eglHandle; ++i) {
        eglHandle = dlopen("libEGL.so", RTLD_NOLOAD);
        if (!eglHandle) usleep(250 * 1000);
    }

    if (!eglHandle) eglHandle = dlopen("libEGL.so", RTLD_LAZY);

    if (eglHandle) {
        g_origSwapBuffers = reinterpret_cast<EglSwapBuffersFn>(
            dlsym(eglHandle, "eglSwapBuffers")
        );
        LOGI("Resolved eglSwapBuffers: %p", reinterpret_cast<void*>(g_origSwapBuffers));
    } else {
        LOGE("Failed to open libEGL.so");
    }

    void* mcHandle = dlopen("libminecraftpe.so", RTLD_NOLOAD);
    if (mcHandle) {
        LOGI("libminecraftpe.so detected at handle %p", mcHandle);
    } else {
        LOGI("libminecraftpe.so not yet loaded via RTLD_NOLOAD");
    }

    LOGI("VisualClient v0.1 ready (fps=%d, crosshair=%d)",
         g_cfg.showFps.load(), g_cfg.showCrosshair.load());
    return nullptr;
}

static void startOnce() {
    bool expected = false;
    if (!g_initialized.compare_exchange_strong(expected, true)) return;
    pthread_t tid;
    if (pthread_create(&tid, nullptr, initThread, nullptr) == 0) {
        pthread_detach(tid);
    } else {
        LOGE("Failed to create init thread");
    }
}

} // namespace vc

__attribute__((constructor))
static void onLibraryLoaded() {
    LOGI("Constructor triggered");
    vc::startOnce();
}

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM*, void*) {
    LOGI("JNI_OnLoad triggered");
    vc::startOnce();
    return JNI_VERSION_1_6;
}
