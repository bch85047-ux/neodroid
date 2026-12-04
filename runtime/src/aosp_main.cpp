// AOSP 主入口：Zygote → SystemServer → SurfaceFlinger → WindowManager → ActivityManager → Launcher
#include "neodroid_zygote.h"
#include "neodroid_surfaceflinger.h"
#include "neodroid_windowmanager.h"
#include "neodroid_am.h"
#include "neodroid_launcher.h"
#include <cstdio>
#include <unistd.h>

namespace neodroid {
namespace aosp {

// 全局组件实例
static wm::WindowManager* g_window_manager = nullptr;
static am::ActivityManager* g_activity_manager = nullptr;
static launcher::Launcher* g_launcher = nullptr;
static sf::SurfaceFlinger* g_surfaceflinger = nullptr;

// 启动整个 AOSP 栈
int boot() {
    printf("[AOSP] booting...\n");

    // 1. Zygote 孵化（基于真实 ART dalvikvm）
    pid_t zygote = zygote::spawn_zygote();
    if (zygote < 0) {
        fprintf(stderr, "[AOSP] failed to spawn zygote\n");
        return -1;
    }
    printf("[AOSP] zygote ready pid=%d\n", zygote);

    // 2. SystemServer 启动（SurfaceFlinger + WindowManager + PackageManager）
    if (zygote::start_system_server(zygote) != 0) {
        fprintf(stderr, "[AOSP] failed to start system_server\n");
        return -1;
    }
    printf("[AOSP] system_server started\n");

    // 3. SurfaceFlinger 初始化（Metal 渲染后端）
    g_surfaceflinger = new sf::SurfaceFlinger();
    if (!g_surfaceflinger->initialize(nullptr /* metal_layer */)) {
        fprintf(stderr, "[AOSP] failed to initialize SurfaceFlinger\n");
        return -1;
    }
    printf("[AOSP] SurfaceFlinger ready\n");

    // 4. WindowManager 初始化
    g_window_manager = new wm::WindowManager();
    printf("[AOSP] WindowManager ready\n");

    // 5. ActivityManager + PackageManager 初始化
    g_activity_manager = new am::ActivityManager();
    g_activity_manager->scan_packages();
    printf("[AOSP] ActivityManager ready\n");

    // 6. Launcher 初始化（桌面）
    g_launcher = new launcher::Launcher();
    g_launcher->initialize();
    printf("[AOSP] Launcher ready\n");

    printf("[AOSP] boot complete\n");
    return 0;
}

// 主事件循环（VSync 驱动）
void main_loop() {
    printf("[AOSP] entering main loop\n");

    while (true) {
        // 处理输入事件
        // 1. 触摸/键盘事件分发到 WindowManager
        // 2. WindowManager 分发到目标 Activity
        // 3. Activity 处理输入并更新 UI

        // VSync 驱动 SurfaceFlinger 合成
        if (g_surfaceflinger) {
            g_surfaceflinger->on_vsync();
        }

        // 120Hz ProMotion: 8.33ms
        usleep(8333);
    }
}

// 启动指定 Activity
int start_activity(const char* package, const char* activity) {
    if (!g_activity_manager) return -1;
    return g_activity_manager->start_activity(package, activity);
}

} // namespace aosp
} // namespace neodroid

// C 接口（供 Swift 调用）
extern "C" {
    int neodroid_aosp_boot() {
        return neodroid::aosp::boot();
    }

    void neodroid_aosp_main_loop() {
        neodroid::aosp::main_loop();
    }

    int neodroid_aosp_start_activity(const char* pkg, const char* act) {
        return neodroid::aosp::start_activity(pkg, act);
    }
}