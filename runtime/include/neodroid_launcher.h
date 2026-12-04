// Launcher 桌面启动器接口
#ifndef NEODROID_LAUNCHER_H
#define NEODROID_LAUNCHER_H

#include <string>
#include <vector>

namespace neodroid {
namespace launcher {

struct AppIcon {
    std::string package;
    std::string activity;
    std::string label;
    int icon_res_id;
    int grid_x;
    int grid_y;
};

class Launcher {
public:
    Launcher();

    void initialize();
    const std::vector<AppIcon>& get_apps() const;
    void on_icon_click(int index);
    void on_icon_long_press(int index);
    void set_grid_size(int columns, int rows);

private:
    std::vector<AppIcon> apps_;
    int columns_;
    int rows_;
};

} // namespace launcher
} // namespace neodroid

#endif // NEODROID_LAUNCHER_H