// Zygote + SystemServer 集成接口
#ifndef NEODROID_ZYGOTE_H
#define NEODROID_ZYGOTE_H

#include <sys/types.h>

namespace neodroid {
namespace zygote {

// 孵化 Zygote 进程（fork+exec dalvikvm）
int spawn_zygote();

// 启动 SystemServer
int start_system_server(pid_t zygote_pid);

// 从 Zygote fork 应用进程
pid_t fork_app_process(pid_t zygote_pid, const char* package_name, const char* activity);

// 启动整个 AOSP 栈
int boot_aosp();

} // namespace zygote
} // namespace neodroid

#endif // NEODROID_ZYGOTE_H