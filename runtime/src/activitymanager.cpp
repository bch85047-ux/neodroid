// ActivityManager + PackageManager
// APK 安装、启动 Activity、生命周期管理
#include "neodroid_am.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <sys/stat.h>
#include <dirent.h>
#include <vector>
#include <string>
#include <algorithm>

namespace neodroid {
namespace am {

ActivityManager::ActivityManager()
    : next_task_id_(1), current_task_id_(-1) {
}

// PackageManager: 扫描 /system/app 和 /data/app 下的 APK
void ActivityManager::scan_packages() {
    const char* dirs[] = {"/system/app", "/system/priv-app", "/data/app"};
    for (const char* dir : dirs) {
        DIR* d = opendir(dir);
        if (!d) continue;

        struct dirent* ent;
        while ((ent = readdir(d)) != nullptr) {
            if (ent->d_type == DT_REG && strstr(ent->d_name, ".apk")) {
                char path[512];
                snprintf(path, sizeof(path), "%s/%s", dir, ent->d_name);
                packages_.push_back(path);
                printf("[PackageManager] found APK: %s\n", path);
            }
        }
        closedir(d);
    }
    printf("[PackageManager] scanned %zu packages\n", packages_.size());
}

// 安装 APK (从文件路径)
bool ActivityManager::install_package(const char* apk_path) {
    struct stat st;
    if (stat(apk_path, &st) != 0) {
        printf("[PackageManager] APK not found: %s\n", apk_path);
        return false;
    }

    // 复制到 /data/app/
    char dest[512];
    snprintf(dest, sizeof(dest), "/data/app/%s", strrchr(apk_path, '/') + 1);

    // 简化：记录安装
    packages_.push_back(dest);
    printf("[PackageManager] installed: %s -> %s\n", apk_path, dest);
    return true;
}

// 启动 Activity (创建 Task + 启动 dalvikvm 进程)
int ActivityManager::start_activity(const char* package, const char* activity) {
    int task_id = next_task_id_++;

    Task task;
    task.id = task_id;
    task.package = package;
    task.activity = activity;
    task.state = ACTIVITY_RESUMED;
    tasks_.push_back(task);
    current_task_id_ = task_id;

    printf("[ActivityManager] start_activity %s/%s task_id=%d\n", package, activity, task_id);

    // 从 Zygote fork 应用进程
    // extern "C" int zygote_fork_app_process(int zygote_pid, const char* pkg, const char* act);
    // int pid = zygote_fork_app_process(zygote_pid_, package, activity);
    // task.pid = pid;

    return task_id;
}

// 停止 Activity
void ActivityManager::stop_activity(int task_id) {
    for (auto& t : tasks_) {
        if (t.id == task_id) {
            t.state = ACTIVITY_STOPPED;
            printf("[ActivityManager] stop_activity task_id=%d\n", task_id);
            // kill(t.pid, SIGTERM);
            return;
        }
    }
}

// 切换到后台
void ActivityManager::move_task_to_back(int task_id) {
    for (auto& t : tasks_) {
        if (t.id == task_id) {
            t.state = ACTIVITY_PAUSED;
            printf("[ActivityManager] move_task_to_back task_id=%d\n", task_id);
            if (current_task_id_ == task_id) {
                current_task_id_ = -1;
            }
            return;
        }
    }
}

// 切换到前台
void ActivityManager::move_task_to_front(int task_id) {
    for (auto& t : tasks_) {
        if (t.id == task_id) {
            t.state = ACTIVITY_RESUMED;
            current_task_id_ = task_id;
            printf("[ActivityManager] move_task_to_front task_id=%d\n", task_id);
            return;
        }
    }
}

// 获取当前前台 Task
int ActivityManager::get_foreground_task() const {
    return current_task_id_;
}

// 获取所有 Task
const std::vector<Task>& ActivityManager::get_tasks() const {
    return tasks_;
}

} // namespace am
} // namespace neodroid