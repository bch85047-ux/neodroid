// SurfaceFlinger → Metal 桥接层
// 将 Android SurfaceFlinger 的 BufferQueue 输出渲染到 iOS Metal 层
#ifndef NEODROID_SURFACEFLINGER_H
#define NEODROID_SURFACEFLINGER_H

#include <cstdint>
#include <cstring>
#include <vector>

namespace neodroid {
namespace sf {

// BufferQueue 缓冲区描述（与 Android SurfaceFlinger 对齐）
struct BufferDesc {
    int width;
    int height;
    int stride;
    int format;      // PIXEL_FORMAT_RGBA_8888 = 1
    int usage;       // GRALLOC_USAGE_SW_READ_OFTEN etc.
    void* data;      // CPU-accessible pixels (if SW)
    uint64_t handle; // GPU texture handle (if HW)
};

// SurfaceFlinger 的 Layer 抽象
struct Layer {
    int id;
    int z_order;
    int visible;
    BufferDesc buffer;
    // 变换矩阵 (position, scale, rotate)
    float transform[16];
};

// Metal 后端渲染器
class MetalRenderer {
public:
    MetalRenderer();
    ~MetalRenderer();

    // 初始化 Metal 设备/命令队列
    bool initialize(void* metal_layer);

    // 上传 Layer 缓冲区到 Metal 纹理
    bool upload_layer_texture(const Layer& layer);

    // 合成所有 Layer 到目标 Metal 层
    void composite(const std::vector<Layer>& layers);

    // 显示到屏幕 (present drawable)
    void present();

    // 处理 vsync (ProMotion 120Hz)
    void on_vsync();

private:
    void* mtl_device_;      // MTLDevice
    void* mtl_cmd_queue_;   // MTLCommandQueue
    void* mtl_layer_;       // CAMetalLayer
    void* mtl_texture_;     // 当前合成纹理
    int vsync_interval_;    // 120Hz -> 8.33ms
    int frame_count_;
};

// SurfaceFlinger 主控制器
class SurfaceFlinger {
public:
    SurfaceFlinger();
    ~SurfaceFlinger();

    bool initialize(void* metal_layer);
    void on_layer_update(const Layer& layer);
    void on_vsync();
    void composite_and_present();

private:
    std::vector<Layer> layers_;
    MetalRenderer renderer_;
    int frame_count_;
    int vsync_count_;
};

} // namespace sf
} // namespace neodroid

#endif // NEODROID_SURFACEFLINGER_H