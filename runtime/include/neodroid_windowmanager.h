// WindowManager + Input 系统接口
#ifndef NEODROID_WINDOWMANAGER_H
#define NEODROID_WINDOWMANAGER_H

#include <vector>

namespace neodroid {
namespace wm {

struct Window {
    int id;
    int type;        // 1=app, 2=system_alert, 3=status_bar, 4=nav_bar
    int flags;
    int format;
    bool visible;
    bool focused;
    int z_order;
};

class WindowManager {
public:
    WindowManager();

    // 窗口管理
    int add_window(int type, int flags, int format);
    bool remove_window(int id);
    void set_focus(int id);
    int get_focused_window() const;
    void update_layout();

    // 输入分发
    void on_touch_event(int x, int y, int action, int pointer_id);
    void on_key_event(int keycode, int action, int meta_state);
    void on_text_input(const char* text);

private:
    std::vector<Window> windows_;
    int focused_window_id_;
    int window_id_counter_;
};

} // namespace wm
} // namespace neodroid

#endif // NEODROID_WINDOWMANAGER_H