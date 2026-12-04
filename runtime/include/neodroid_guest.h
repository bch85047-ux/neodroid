#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace neodroid {

struct GuestRunResult {
    bool ok{false};
    int exit_code{-1};
    int patched_sites{0};
    std::string output;
    std::string error;
};

// 由宿主注入：App 内的 rootfs 目录（含 bin/lib/...）与沙箱路径。
void set_rootfs_path(const char *rootfs_dir);
void set_sandbox_paths(const char *tmp_dir, const char *docs_dir);

// 运行 rootfs 内的程序（支持 PT_INTERP 动态链接）。
GuestRunResult run_guest_program(const std::string &guest_path,
                                 const std::vector<std::string> &argv);

// 运行内存中的静态 ELF 镜像（保留入口）。
GuestRunResult run_guest_elf(const std::vector<std::byte> &elf_image);

}  // namespace neodroid