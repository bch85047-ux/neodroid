// SurfaceFlinger → Metal 渲染桥接实现
// 将 Android Layer 缓冲区合成到 iOS CAMetalLayer
#include "neodroid_surfaceflinger.h"
#include <cstdio>
#include <cstring>
#include <algorithm>

// Metal 后端 C 接口（由 gpu_metal.mm 导出）
extern "C" {
    void* gpu_create_device();
    void* gpu_create_command_queue(void* device);
    void* gpu_create_texture_rgba(void* device, const void* pixels, int width, int height, int stride);
    void* gpu_create_layer_texture(void* device, uint64_t handle);
    void gpu_composite_texture(void* cmd_queue, void* target_tex, void* src_tex, const float* transform);
    void gpu_present_layer(void* cmd_queue, void* layer, void* texture);
    void gpu_set_clear_color(void* cmd_queue, float r, float g, float b, float a);
}

namespace neodroid {
namespace sf {

MetalRenderer::MetalRenderer()
    : mtl_device_(nullptr), mtl_cmd_queue_(nullptr), mtl_layer_(nullptr),
      mtl_texture_(nullptr), vsync_interval_(8333), frame_count_(0) {
}

MetalRenderer::~MetalRenderer() = default;

bool MetalRenderer::initialize(void* metal_layer) {
    mtl_layer_ = metal_layer;
    if (!metal_layer) {
        printf("[MetalRenderer] ERROR: null metal_layer\n");
        return false;
    }

    // 创建 Metal 设备和命令队列（复用 gpu_metal.mm 的导出接口）
    mtl_device_ = gpu_create_device();
    if (!mtl_device_) {
        printf("[MetalRenderer] ERROR: failed to create MTLDevice\n");
        return false;
    }
    mtl_cmd_queue_ = gpu_create_command_queue(mtl_device_);
    if (!mtl_cmd_queue_) {
        printf("[MetalRenderer] ERROR: failed to create MTLCommandQueue\n");
        return false;
    }

    // 设置清屏色（深灰，模拟 Android 启动背景）
    gpu_set_clear_color(mtl_cmd_queue_, 0.06f, 0.06f, 0.08f, 1.0f);

    printf("[MetalRenderer] initialized device=%p queue=%p layer=%p\n",
           mtl_device_, mtl_cmd_queue_, mtl_layer_);
    return true;
}

bool MetalRenderer::upload_layer_texture(const Layer& layer) {
    const BufferDesc& buf = layer.buffer;

    // GPU 零拷贝路径：已有 GPU texture handle
    if (buf.handle != 0) {
        mtl_texture_ = gpu_create_layer_texture(mtl_device_, buf.handle);
        return mtl_texture_ != nullptr;
    }

    // CPU 缓冲区路径：上传 RGBA 像素到 Metal 纹理
    if (buf.data != nullptr) {
        mtl_texture_ = gpu_create_texture_rgba(mtl_device_, buf.data,
                                               buf.width, buf.height, buf.stride);
        return mtl_texture_ != nullptr;
    }

    return false;
}

void MetalRenderer::composite(const std::vector<Layer>& layers) {
    if (layers.empty() || !mtl_cmd_queue_) return;

    // 按 z_order 排序，只取可见层
    std::vector<const Layer*> visible;
    for (const auto& l : layers) {
        if (l.visible) visible.push_back(&l);
    }
    std::sort(visible.begin(), visible.end(),
              [](const Layer* a, const Layer* b) { return a->z_order < b->z_order; });

    // 逐层合成
    for (const Layer* layer : visible) {
        if (upload_layer_texture(*layer)) {
            gpu_composite_texture(mtl_cmd_queue_, mtl_texture_, mtl_texture_, layer->transform);
        }
    }
    frame_count_++;
}

void MetalRenderer::present() {
    if (!mtl_cmd_queue_ || !mtl_layer_) return;
    gpu_present_layer(mtl_cmd_queue_, mtl_layer_, mtl_texture_);
    printf("[MetalRenderer] present frame=%d\n", frame_count_);
}

void MetalRenderer::on_vsync() {
    // ProMotion 120Hz vsync 驱动
}

// SurfaceFlinger 主控制器
SurfaceFlinger::SurfaceFlinger() : frame_count_(0), vsync_count_(0) {}
SurfaceFlinger::~SurfaceFlinger() = default;

bool SurfaceFlinger::initialize(void* metal_layer) {
    if (!renderer_.initialize(metal_layer)) return false;
    printf("[SurfaceFlinger] initialized with Metal backend\n");
    return true;
}

void SurfaceFlinger::on_layer_update(const Layer& layer) {
    for (auto& l : layers_) {
        if (l.id == layer.id) { l = layer; return; }
    }
    layers_.push_back(layer);
}

void SurfaceFlinger::on_vsync() {
    vsync_count_++;
    composite_and_present();
}

void SurfaceFlinger::composite_and_present() {
    renderer_.composite(layers_);
    renderer_.present();
}

} // namespace sf
} // namespace neodroid