// NeoDroid GPU Metal Backend
// Objective-C++ implementation — SurfaceFlinger 通过 C 接口调用
#import <Metal/Metal.h>
#import <MetalKit/MetalKit.h>
#import <QuartzCore/QuartzCore.h>
#import <QuartzCore/CAMetalLayer.h>

#include <cstdint>

namespace {
    // 全局 Metal 上下文（SurfaceFlinger 单例）
    id<MTLDevice> g_device = nil;
    id<MTLCommandQueue> g_queue = nil;
    id<MTLCommandBuffer> g_cmdbuf = nil;
    MTLClearColor g_clear = {0.06, 0.06, 0.08, 1.0};

    void ensure_cmdbuf() {
        if (!g_cmdbuf) {
            g_cmdbuf = [g_queue commandBuffer];
        }
    }
}

extern "C" {

void* gpu_create_device() {
    if (!g_device) {
        g_device = MTLCreateSystemDefaultDevice();
    }
    return (__bridge void*)g_device;
}

void* gpu_create_command_queue(void* device) {
    if (!g_queue) {
        id<MTLDevice> dev = device ? (__bridge id<MTLDevice>)device : MTLCreateSystemDefaultDevice();
        g_queue = [dev newCommandQueue];
    }
    return (__bridge void*)g_queue;
}

void* gpu_create_texture_rgba(void* device, const void* pixels, int width, int height, int stride) {
    id<MTLDevice> dev = device ? (__bridge id<MTLDevice>)device : g_device;
    if (!dev || !pixels || width <= 0 || height <= 0) return nullptr;

    MTLTextureDescriptor* desc = [MTLTextureDescriptor
        texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
        width:(NSUInteger)width height:(NSUInteger)height mipmapped:NO];
    desc.usage = MTLTextureUsageShaderRead;
    desc.storageMode = MTLStorageModeShared;

    id<MTLTexture> tex = [dev newTextureWithDescriptor:desc];
    if (!tex) return nullptr;

    MTLRegion region = {{0, 0, 0}, {(NSUInteger)width, (NSUInteger)height, 1}};
    NSUInteger bytesPerRow = (stride > 0) ? (NSUInteger)stride : ((NSUInteger)width * 4);
    [tex replaceRegion:region mipmapLevel:0 withBytes:pixels bytesPerRow:bytesPerRow];

    return (__bridge_retained void*)tex;
}

void* gpu_create_layer_texture(void* device, uint64_t handle) {
    // GPU 零拷贝：handle 已是 MTLTexture 的指针
    (void)device;
    return (void*)(uintptr_t)handle;
}

void gpu_composite_texture(void* cmd_queue, void* target_tex, void* src_tex, const float* transform) {
    (void)cmd_queue; (void)transform;
    ensure_cmdbuf();
    if (!g_cmdbuf || !target_tex || !src_tex) return;

    id<MTLTexture> target = (__bridge id<MTLTexture>)target_tex;
    id<MTLTexture> src = (__bridge id<MTLTexture>)src_tex;

    id<MTLBlitCommandEncoder> blit = [g_cmdbuf blitCommandEncoder];
    [blit copyFromTexture:src
        sourceSlice:0 sourceLevel:0
        sourceOrigin:MTLOriginMake(0, 0, 0)
        sourceSize:MTLSizeMake(src.width, src.height, 1)
        toTexture:target
        destinationSlice:0 destinationLevel:0
        destinationOrigin:MTLOriginMake(0, 0, 0)];
    [blit endEncoding];
}

void gpu_present_layer(void* cmd_queue, void* layer, void* texture) {
    (void)cmd_queue;
    if (!layer || !texture) return;

    CAMetalLayer* metalLayer = (__bridge CAMetalLayer*)layer;
    id<MTLTexture> tex = (__bridge id<MTLTexture>)texture;

    @autoreleasepool {
        id<CAMetalDrawable> drawable = [metalLayer nextDrawable];
        if (!drawable) return;

        ensure_cmdbuf();
        id<MTLBlitCommandEncoder> blit = [g_cmdbuf blitCommandEncoder];
        [blit copyFromTexture:tex
            sourceSlice:0 sourceLevel:0
            sourceOrigin:MTLOriginMake(0, 0, 0)
            sourceSize:MTLSizeMake(tex.width, tex.height, 1)
            toTexture:drawable.texture
            destinationSlice:0 destinationLevel:0
            destinationOrigin:MTLOriginMake(0, 0, 0)];
        [blit endEncoding];

        [g_cmdbuf presentDrawable:drawable];
        [g_cmdbuf commit];
        g_cmdbuf = nil;
    }
}

void gpu_set_clear_color(void* cmd_queue, float r, float g, float b, float a) {
    (void)cmd_queue;
    g_clear = MTLClearColorMake(r, g, b, a);
}

} // extern "C"
