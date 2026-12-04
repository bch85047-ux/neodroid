// Metal stub（Linux 编译用，真实渲染在 Apple 平台由 gpu_metal.mm 提供）
#include <cstdio>
#include <cstdint>

extern "C" {

void* gpu_create_device() {
    printf("[MetalStub] gpu_create_device (no-op on Linux)\n");
    return (void*)0x1;
}

void* gpu_create_command_queue(void* device) {
    (void)device;
    return (void*)0x2;
}

void* gpu_create_texture_rgba(void* device, const void* pixels, int width, int height, int stride) {
    (void)device; (void)pixels; (void)stride;
    printf("[MetalStub] texture %dx%d (no-op)\n", width, height);
    return (void*)0x3;
}

void* gpu_create_layer_texture(void* device, uint64_t handle) {
    (void)device;
    return (void*)(uintptr_t)handle;
}

void gpu_composite_texture(void* cmd_queue, void* target_tex, void* src_tex, const float* transform) {
    (void)cmd_queue; (void)target_tex; (void)src_tex; (void)transform;
}

void gpu_present_layer(void* cmd_queue, void* layer, void* texture) {
    (void)cmd_queue; (void)layer; (void)texture;
    printf("[MetalStub] present (no-op on Linux)\n");
}

void gpu_set_clear_color(void* cmd_queue, float r, float g, float b, float a) {
    (void)cmd_queue; (void)r; (void)g; (void)b; (void)a;
}

} // extern "C"