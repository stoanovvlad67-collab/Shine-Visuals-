
#include <android/log.h>
#include <dlfcn.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <jni.h>
#include <pthread.h>
#include <unistd.h>
#include <atomic>
#include <chrono>
#include <cstdio>

#include "And64InlineHook.hpp"
#include "imgui.h"
#include "imgui_impl_opengl3.h"

#define LOG_TAG "ShineVisuals"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace sv {

struct Config {
    std::atomic<bool> showWatermark{true};
    std::atomic<bool> showCrosshair{true};
    std::atomic<bool> menuOpen{false};
};

static Config g_cfg;
static std::atomic<bool> g_initStarted{false};
static bool g_imguiReady = false;
static EGLContext g_lastContext = EGL_NO_CONTEXT;
static auto g_lastTime = std::chrono::steady_clock::now();
static float g_fps = 0.0f;

using EglSwapBuffersFn = EGLBoolean (*)(EGLDisplay, EGLSurface);
static EglSwapBuffersFn g_origSwapBuffers = nullptr;

static void applyTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 10.0f;
    s.FrameRounding = 6.0f;
    s.WindowBorderSize = 1.0f;
    s.Colors[ImGuiCol_WindowBg] = ImVec4(0.06f, 0.07f, 0.11f, 0.88f);
    s.Colors[ImGuiCol_Border]   = ImVec4(0.45f, 0.35f, 1.00f, 0.65f);
    s.Colors[ImGuiCol_TitleBg]  = ImVec4(0.11f, 0.12f, 0.20f, 0.95f);
    s.Colors[ImGuiCol_TitleBgActive] = ImVec4(0.24f, 0.19f, 0.55f, 0.98f);
}

static void drawOverlay(int w, int h) {
    ImDrawList* bg = ImGui::GetBackgroundDrawList();

    // 1. Watermark + live FPS badge (top-left)
    if (g_cfg.showWatermark.load()) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "SHINE VISUALS  |  %.0f FPS", g_fps);
        const ImVec2 pos(24.0f, 24.0f);
        const ImVec2 txtSize = ImGui::CalcTextSize(buf);
        const float padX = 14.0f, padY = 8.0f;
        const ImVec2 pMin = pos;
        const ImVec2 pMax(pos.x + txtSize.x + padX * 2.0f, pos.y + txtSize.y + padY * 2.0f);

        bg->AddRectFilled(pMin, pMax, IM_COL32(14, 16, 26, 215), 8.0f);
        bg->AddRectFilled(
            pMin,
            ImVec2(pMax.x, pMin.y + 3.0f),
            IM_COL32(120, 95, 255, 255),
            4.0f
        );
        bg->AddText(ImVec2(pMin.x + padX, pMin.y + padY), IM_COL32(238, 242, 255, 255), buf);
    }

    // 2. Clean custom crosshair (center)
    if (g_cfg.showCrosshair.load()) {
        const float cx = w * 0.5f;
        const float cy = h * 0.5f;
        const float gap = 4.0f;
        const float len = 10.0f;
        const ImU32 outline = IM_COL32(0, 0, 0, 190);
        const ImU32 fill    = IM_COL32(160, 140, 255, 255);

        // Outline
        bg->AddLine(ImVec2(cx - gap - len, cy), ImVec2(cx - gap, cy), outline, 4.0f);
        bg->AddLine(ImVec2(cx + gap, cy), ImVec2(cx + gap + len, cy), outline, 4.0f);
        bg->AddLine(ImVec2(cx, cy - gap - len), ImVec2(cx, cy - gap), outline, 4.0f);
        bg->AddLine(ImVec2(cx, cy + gap), ImVec2(cx, cy + gap + len), outline, 4.0f);
        // Core
        bg->AddLine(ImVec2(cx - gap - len, cy), ImVec2(cx - gap, cy), fill, 2.0f);
        bg->AddLine(ImVec2(cx + gap, cy), ImVec2(cx + gap + len, cy), fill, 2.0f);
        bg->AddLine(ImVec2(cx, cy - gap - len), ImVec2(cx, cy - gap), fill, 2.0f);
        bg->AddLine(ImVec2(cx, cy + gap), ImVec2(cx, cy + gap + len), fill, 2.0f);
        bg->AddCircleFilled(ImVec2(cx, cy), 1.8f, fill);
    }

    // 3. Optional floating menu
    if (g_cfg.menuOpen.load()) {
        ImGui::SetNextWindowSize(ImVec2(280.0f, 180.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowPos(ImVec2(40.0f, 90.0f), ImGuiCond_FirstUseEver);
        bool open = true;
        if (ImGui::Begin("Shine Visuals", &open)) {
            bool wm = g_cfg.showWatermark.load();
            if (ImGui::Checkbox("Watermark & FPS", &wm)) g_cfg.showWatermark.store(wm);
            bool ch = g_cfg.showCrosshair.load();
            if (ImGui::Checkbox("Custom Crosshair", &ch)) g_cfg.showCrosshair.store(ch);
            ImGui::TextDisabled("v0.2  |  ARM64 OpenGL ES 3");
        }
        ImGui::End();
        if (!open) g_cfg.menuOpen.store(false);
    }
}

static EGLBoolean hookedSwapBuffers(EGLDisplay dpy, EGLSurface surface) {
    if (!g_origSwapBuffers) return EGL_FALSE;

    EGLint w = 0, h = 0;
    eglQuerySurface(dpy, surface, EGL_WIDTH, &w);
    eglQuerySurface(dpy, surface, EGL_HEIGHT, &h);
    EGLContext ctx = eglGetCurrentContext();

    if (w > 100 && h > 100 && ctx != EGL_NO_CONTEXT) {
        if (g_imguiReady && ctx != g_lastContext) {
            ImGui_ImplOpenGL3_Shutdown();
            ImGui::DestroyContext();
            g_imguiReady = false;
        }

        if (!g_imguiReady) {
            IMGUI_CHECKVERSION();
            ImGui::CreateContext();
            ImGuiIO& io = ImGui::GetIO();
            io.IniFilename = nullptr;
            io.FontGlobalScale = (h >= 1000) ? 2.0f : 1.5f;
            applyTheme();
            ImGui_ImplOpenGL3_Init("#version 300 es");
            g_lastContext = ctx;
            g_lastTime = std::chrono::steady_clock::now();
            g_imguiReady = true;
            LOGI("ImGui initialized (%dx%d)", w, h);
        }

        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - g_lastTime).count();
        g_lastTime = now;
        if (dt <= 0.0f || dt > 0.5f) dt = 1.0f / 60.0f;
        const float instFps = 1.0f / dt;
        g_fps = (g_fps <= 0.0f) ? instFps : (g_fps * 0.9f + instFps * 0.1f);

        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2(static_cast<float>(w), static_cast<float>(h));
        io.DeltaTime = dt;

        ImGui_ImplOpenGL3_NewFrame();
        ImGui::NewFrame();
        drawOverlay(w, h);
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    }

    return g_origSwapBuffers(dpy, surface);
}

static void* initThread(void*) {
    void* egl = nullptr;
    for (int i = 0; i < 60 && !egl; ++i) {
        egl = dlopen("libEGL.so", RTLD_NOLOAD);
        if (!egl) usleep(250 * 1000);
    }
    if (!egl) egl = dlopen("libEGL.so", RTLD_LAZY);
    if (!egl) {
        LOGE("Cannot open libEGL.so");
        return nullptr;
    }

    void* sym = dlsym(egl, "eglSwapBuffers");
    if (!sym) {
        LOGE("Cannot resolve eglSwapBuffers");
        return nullptr;
    }

    A64HookFunction(
        sym,
        reinterpret_cast<void*>(hookedSwapBuffers),
        reinterpret_cast<void**>(&g_origSwapBuffers)
    );
    LOGI("Hooked eglSwapBuffers (%p -> orig %p)", sym, reinterpret_cast<void*>(g_origSwapBuffers));
    return nullptr;
}

static void startOnce() {
    bool expected = false;
    if (!g_initStarted.compare_exchange_strong(expected, true)) return;
    pthread_t tid;
    if (pthread_create(&tid, nullptr, initThread, nullptr) == 0) {
        pthread_detach(tid);
    }
}

} // namespace sv

__attribute__((constructor))
static void onLoaded() {
    sv::startOnce();
}

extern "C" {

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM*, void*) {
    sv::startOnce();
    return JNI_VERSION_1_6;
}

JNIEXPORT void JNICALL Java_com_shine_visuals_Bridge_toggleMenu(JNIEnv*, jclass) {
    sv::g_cfg.menuOpen.store(!sv::g_cfg.menuOpen.load());
}

}

