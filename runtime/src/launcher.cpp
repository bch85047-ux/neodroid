// Launcher 桌面启动器实现
#include "neodroid_launcher.h"
#include <cstdio>

namespace neodroid {
namespace launcher {

Launcher::Launcher() : columns_(4), rows_(6) {
}

void Launcher::initialize() {
    // 从 PackageManager 获取已安装应用
    // extern "C" void am_scan_packages();
    // extern "C" const char** am_get_packages(int* count);

    // 硬编码几个系统应用作为起点（后续从 APK 解析）
    apps_.clear();

    // 系统应用
    AppIcon settings;
    settings.package = "com.android.settings";
    settings.activity = ".Settings";
    settings.label = "Settings";
    settings.icon_res_id = 0;
    settings.grid_x = 0;
    settings.grid_y = 0;
    apps_.push_back(settings);

    AppIcon files;
    files.package = "com.android.documentsui";
    files.activity = ".FilesActivity";
    files.label = "Files";
    files.icon_res_id = 0;
    files.grid_x = 1;
    files.grid_y = 0;
    apps_.push_back(files);

    AppIcon browser;
    browser.package = "com.android.browser";
    browser.activity = ".BrowserActivity";
    browser.label = "Browser";
    browser.icon_res_id = 0;
    browser.grid_x = 2;
    browser.grid_y = 0;
    apps_.push_back(browser);

    AppIcon dialer;
    dialer.package = "com.android.dialer";
    dialer.activity = ".DialtactsActivity";
    dialer.label = "Phone";
    dialer.icon_res_id = 0;
    dialer.grid_x = 3;
    dialer.grid_y = 0;
    apps_.push_back(dialer);

    AppIcon camera;
    camera.package = "com.android.camera";
    camera.activity = ".CameraActivity";
    camera.label = "Camera";
    camera.icon_res_id = 0;
    camera.grid_x = 0;
    camera.grid_y = 1;
    apps_.push_back(camera);

    AppIcon gallery;
    gallery.package = "com.android.gallery3d";
    gallery.activity = ".GalleryActivity";
    gallery.label = "Gallery";
    gallery.icon_res_id = 0;
    gallery.grid_x = 1;
    gallery.grid_y = 1;
    apps_.push_back(gallery);

    AppIcon music;
    music.package = "com.android.music";
    music.activity = ".MusicBrowserActivity";
    music.label = "Music";
    music.icon_res_id = 0;
    music.grid_x = 2;
    music.grid_y = 1;
    apps_.push_back(music);

    AppIcon calendar;
    calendar.package = "com.android.calendar";
    calendar.activity = ".CalendarActivity";
    calendar.label = "Calendar";
    calendar.icon_res_id = 0;
    calendar.grid_x = 3;
    calendar.grid_y = 1;
    apps_.push_back(calendar);

    printf("[Launcher] initialized with %zu apps\n", apps_.size());
}

void Launcher::on_icon_click(int index) {
    if (index < 0 || index >= static_cast<int>(apps_.size())) return;

    const AppIcon& app = apps_[index];
    printf("[Launcher] launching %s/%s\n", app.package.c_str(), app.activity.c_str());

    // extern "C" int am_start_activity(const char* pkg, const char* act);
    // am_start_activity(app.package.c_str(), app.activity.c_str());
}

void Launcher::on_icon_long_press(int index) {
    if (index < 0 || index >= static_cast<int>(apps_.size())) return;

    const AppIcon& app = apps_[index];
    printf("[Launcher] long press on %s -> show uninstall/details\n", app.package.c_str());
    // TODO: 显示卸载确认对话框和应用详情
}

} // namespace launcher
} // namespace neodroid