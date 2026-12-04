// WindowManager + Input 系统
// 窗口管理、焦点管理、触摸/键盘输入分发
#include "neodroid_windowmanager.h"
#include <cstdio>
#include <algorithm>

namespace neodroid {
namespace wm {

WindowManager::WindowManager()
    : focused_window_id_(-1), window_id_counter_(1) {
}

int WindowManager::add_window(int type, int flags, int format) {
    int id = window_id_counter_++;
    Window win;
    win.id = id;
    win.type = type;
    win.flags = flags;
    win.format = format;
    win.visible = true;
    win.focused = false;
    windows_.push_back(win);
    printf("[WindowManager] add_window id=%d type=%d flags=%d\n", id, type, flags);
    return id;
}

bool WindowManager::remove_window(int id) {
    auto it = std::find_if(windows_.begin(), windows_.end(),
                          [id](const Window& w) { return w.id == id; });
    if (it != windows_.end()) {
        windows_.erase(it);
        printf("[WindowManager] removed window id=%d\n", id);
        return true;
    }
    return false;
}

void WindowManager::set_focus(int id) {
    if (focused_window_id_ == id) return;

    // 清除旧焦点
    for (auto& w : windows_) {
        if (w.id == focused_window_id_) {
            w.focused = false;
        }
    }

    // 设置新焦点
    focused_window_id_ = id;
    for (auto& w : windows_) {
        if (w.id == id) {
            w.focused = true;
            printf("[WindowManager] focus -> window id=%d\n", id);
            return;
        }
    }
}

int WindowManager::get_focused_window() const {
    return focused_window_id_;
}

void WindowManager::on_touch_event(int x, int y, int action, int pointer_id) {
    // 找到命中的窗口 (z-order 从上到下)
    int hit_id = -1;
    int max_z = -1;
    for (const auto& w : windows_) {
        if (w.visible && w.z_order > max_z) {
            max_z = w.z_order;
            hit_id = w.id;
        }
    }

    if (hit_id >= 0) {
        // 先设置焦点
        set_focus(hit_id);

        // 分发触摸事件到目标窗口
        printf("[Input] touch x=%d y=%d action=%d -> window id=%d\n", x, y, action, hit_id);
        // extern "C" void dispatch_touch_to_window(int window_id, int x, int y, int action, int pointer_id);
        // dispatch_touch_to_window(hit_id, x, y, action, pointer_id);
    }
}

void WindowManager::on_key_event(int keycode, int action, int meta_state) {
    if (focused_window_id_ >= 0) {
        printf("[Input] key keycode=%d action=%d meta=%d -> window id=%d\n",
               keycode, action, meta_state, focused_window_id_);
        // extern "C" void dispatch_key_to_window(int window_id, int keycode, int action, int meta);
        // dispatch_key_to_window(focused_window_id_, keycode, action, meta_state);
    }
}

void WindowManager::on_text_input(const char* text) {
    if (focused_window_id_ >= 0) {
        printf("[Input] text=\"%s\" -> window id=%d\n", text, focused_window_id_);
        // extern "C" void dispatch_text_to_window(int window_id, const char* text);
        // dispatch_text_to_window(focused_window_id_, text);
    }
}

// WindowToken / WindowState 管理 (简化版)
void WindowManager::update_layout() {
    // 重新计算窗口 z-order 和可见性
    for (auto& w : windows_) {
        // 简化的布局逻辑
        if (w.type == 1) { // TYPE_APPLICATION
            w.z_order = 100;
        } else if (w.type == 2) { // TYPE_SYSTEM_ALERT
            w.z_order = 200;
        } else if (w.type == 3) { // TYPE_STATUS_BAR
            w.z_order = 300;
        } else if (w.type == 4) { // TYPE_NAVIGATION_BAR
            w.z_order = 400;
        }
    }
}

} // namespace wm
} // namespace neodroid