// ActivityManager + PackageManager 接口
#ifndef NEODROID_AM_H
#define NEODROID_AM_H

#include <string>
#include <vector>

namespace neodroid {
namespace am {

enum ActivityState {
    ACTIVITY_RESUMED = 1,
    ACTIVITY_PAUSED = 2,
    ACTIVITY_STOPPED = 3,
    ACTIVITY_DESTROYED = 4,
};

struct Task {
    int id;
    std::string package;
    std::string activity;
    ActivityState state;
    int pid; // 进程 ID (from zygote fork)
};

class ActivityManager {
public:
    ActivityManager();

    // PackageManager
    void scan_packages();
    bool install_package(const char* apk_path);
    const std::vector<std::string>& get_packages() const { return packages_; }

    // ActivityManager
    int start_activity(const char* package, const char* activity);
    void stop_activity(int task_id);
    void move_task_to_back(int task_id);
    void move_task_to_front(int task_id);
    int get_foreground_task() const;
    const std::vector<Task>& get_tasks() const;

private:
    std::vector<std::string> packages_;
    std::vector<Task> tasks_;
    int next_task_id_;
    int current_task_id_;
};

} // namespace am
} // namespace neodroid

#endif // NEODROID_AM_H