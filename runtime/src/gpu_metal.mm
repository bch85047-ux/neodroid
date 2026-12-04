// NeoDroid GPU Metal Backend
// Objective-C++ implementation for Metal backend
#import <Metal/Metal.h>
#import <MetalKit/MetalKit.h>
#import <QuartzCore/QuartzCore.h>
#import "neodroid_gpu.h"

namespace neodroid {
namespace gpu {

// ============================================================================
// Metal GPUContext Implementation
// ============================================================================

class MetalContext : public GPUContext {
public:
    explicit MetalContext(const Config& config);
    ~MetalContext() override;

    GPUBackend get_backend() const override { return GPUBackend::Metal; }
    std::string get_device_name() const override;
    std::string get_driver_version() const override;
    const Limits& get_limits() const override { return limits_; }

    void begin_frame() override;
    void end_frame() override;
    void wait_idle() override;
    uint32_t get_current_frame_index() const override { return current_frame_; }
    uint64_t get_frame_number() const override { return frame_number_; }

    std::unique_ptr<GPUBuffer> create_buffer(const GPUBuffer::Desc& desc) override;
    std::unique_ptr<GPUTexture> create_texture(const GPUTexture::Desc& desc) override;
    std::unique_ptr<GPUShaderModule> create_shader_module(const GPUShaderModule::Desc& desc) override;
    std::unique_ptr<GPUPipeline> create_graphics_pipeline(const GPUPipeline::GraphicsDesc& desc) override;
    std::unique_ptr<GPUPipeline> create_compute_pipeline(const GPUPipeline::ComputeDesc& desc) override;
    std::unique_ptr<GPUSampler> create_sampler(const GPUSampler::Desc& desc) override;
    std::unique_ptr<GPUCommandBuffer> create_command_buffer() override;

    void wait_idle() override;
    void set_resource_name(uint64_t handle, std::string_view name) override;
    MemoryStats get_memory_stats() override;

    void insert_debug_marker(std::string_view name, uint32_t color) override;
    void begin_debug_region(std::string_view name, uint32_t color) override;
    void end_debug_region() override;

    // Internal accessors
    id<MTLDevice> device() const { return device_; }
    id<MTLCommandQueue> command_queue() const { return command_queue_; }
    id<CAMetalLayer> metal_layer() const { return metal_layer_; }

    void set_metal_layer(id<CAMetalLayer> layer) { metal_layer_ = layer; }
    id<MTLCommandBuffer> current_command_buffer() const { return current_command_buffer_; }
    void set_current_command_buffer(id<MTLCommandBuffer> cb) { current_command_buffer_ = cb; }
    uint32_t current_frame() const { return current_frame_; }
    void next_frame() { current_frame_ = (current_frame_ + 1) % config_.max_frames_in_flight; }

    // Internal resource tracking
    void track_resource(void* handle, std::string_view name);
    void untrack_resource(void* handle);

private:
    Config config_;
    id<MTLDevice> device_ = nil;
    id<MTLCommandQueue> command_queue_ = nil;
    id<CAMetalLayer> metal_layer_ = nil;
    id<MTLCommandBuffer> current_command_buffer_ = nil;

    Limits limits_;
    uint32_t current_frame_ = 0;
    uint64_t frame_number_ = 0;
    uint64_t memory_allocated_ = 0;
    uint64_t memory_used_ = 0;

    // Pipeline cache
    std::mutex pipeline_cache_mutex_;
    std::unordered_map<std::string, id<MTLRenderPipelineState>> graphics_pipeline_cache_;
    std::unordered_map<std::string, id<MTLComputePipelineState>> compute_pipeline_cache_;

    // Shader library
    id<MTLLibrary> default_library_ = nil;

    // Debug
    bool debug_markers_enabled_ = false;
};

// ============================================================================
// Metal GPUBuffer Implementation
// ============================================================================

class MetalBuffer : public GPUBuffer {
public:
    MetalBuffer(GPUContext* ctx, const Desc& desc);
    ~MetalBuffer() override;

    void* map() override;
    void unmap() override;
    void flush(uint64_t offset = 0, uint64_t size = UINT64_MAX) override;
    void invalidate(uint64_t offset = 0, uint64_t size = UINT64_MAX) override;
    void write(const void* data, uint64_t offset, uint64_t size) override;
    void read(void* data, uint64_t offset, uint64_t size) override;
    uint64_t get_size() const override { return size_; }
    uint64_t get_device_address() const override;
    uint64_t get_handle() const override { return reinterpret_cast<uint64_t>(buffer_); }
    void destroy() override;

    id<MTLBuffer> mtl_buffer() const { return buffer_; }

private:
    id<MTLBuffer> buffer_ = nil;
    uint64_t size_ = 0;
    MTLResourceOptions options_;
};

// ============================================================================
// Metal GPUTexture Implementation
// ============================================================================

class MetalTexture : public GPUTexture {
public:
    MetalTexture(GPUContext* ctx, const Desc& desc);
    ~MetalTexture() override;

    void* map() override;
    void unmap() override;
    void write(const void* data, uint32_t layer = 0, uint32_t mip_level = 0) override;
    void read(void* data, uint32_t layer = 0, uint32_t mip_level = 0) override;
    void generate_mipmaps() override;
    void transition_layout(TextureUsage old_usage, TextureUsage new_usage) override;
    uint64_t get_handle() const override { return reinterpret_cast<uint64_t>(texture_); }
    void destroy() override;

    id<MTLTexture> mtl_texture() const { return texture_; }
    MTLPixelFormat mtl_format() const { return mtl_format_; }

private:
    id<MTLTexture> texture_ = nil;
    MTLPixelFormat mtl_format_ = MTLPixelFormatInvalid;
    MTLTextureUsage mtl_usage_ = MTLTextureUsageUnknown;
    uint32_t width_, height_, depth_, mip_levels_, array_layers_;
};

// ============================================================================
// Metal GPUShaderModule Implementation
// ============================================================================

class MetalShaderModule : public GPUShaderModule {
public:
    MetalShaderModule(GPUContext* ctx, const Desc& desc);
    ~MetalShaderModule() override;

    id<MTLFunction> get_function(std::string_view entry_point) const;

private:
    id<MTLLibrary> library_ = nil;
};

// ============================================================================
// Metal GPUSampler
// ============================================================================

class MetalSampler : public GPUSampler {
public:
    MetalSampler(GPUContext* ctx, const Desc& desc);
    ~MetalSampler() override;

    id<MTLSamplerState> mtl_sampler() const { return sampler_; }

private:
    id<MTLSamplerState> sampler_ = nil;
};

// ============================================================================
// Metal GPUPipeline
// ============================================================================

class MetalPipeline : public GPUPipeline {
public:
    MetalPipeline(GPUContext* ctx, const GraphicsDesc& desc);
    MetalPipeline(GPUContext* ctx, const ComputeDesc& desc);
    ~MetalPipeline() override;

    id<MTLRenderPipelineState> graphics_state() const { return graphics_state_; }
    id<MTLComputePipelineState> compute_state() const { return compute_state_; }
    id<MTLDepthStencilState> depth_stencil_state() const { return depth_stencil_state_; }

private:
    id<MTLRenderPipelineState> graphics_state_ = nil;
    id<MTLComputePipelineState> compute_state_ = nil;
    id<MTLDepthStencilState> depth_stencil_state_ = nil;
};

// ============================================================================
// Metal GPUSampler
// ============================================================================

// ... (GPUSampler implementation)

// ============================================================================
// Metal GPUCommandBuffer
// ============================================================================

class MetalCommandBuffer : public GPUCommandBuffer {
public:
    explicit MetalCommandBuffer(GPUContext* ctx);
    ~MetalCommandBuffer() override;

    void begin(bool one_time_submit = true) override;
    void end() override;
    void reset() override;

    void begin_render_pass(const RenderPassBeginInfo& info) override;
    void end_render_pass() override;

    void bind_pipeline(GPUPipeline* pipeline) override;
    void bind_vertex_buffers(uint32_t first_binding, uint32_t binding_count, GPUBuffer** buffers, uint64_t* offsets) override;
    void bind_index_buffer(GPUBuffer* buffer, uint64_t offset, uint32_t index_type) override;
    void bind_descriptor_sets(uint32_t first_set, uint32_t set_count, void** sets, uint32_t dynamic_offset_count = 0, const uint32_t* dynamic_offsets = nullptr) override;

    void draw(uint32_t vertex_count, uint32_t instance_count, uint32_t first_vertex = 0, uint32_t first_instance = 0) override;
    void draw_indexed(uint32_t index_count, uint32_t instance_count, uint32_t first_index = 0, int32_t vertex_offset = 0, uint32_t first_instance = 0) override;
    void draw_indirect(GPUBuffer* buffer, uint64_t offset, uint32_t draw_count, uint32_t stride) override;
    void draw_indexed_indirect(GPUBuffer* buffer, uint64_t offset, uint32_t draw_count, uint32_t stride) override;

    void dispatch(uint32_t group_count_x, uint32_t group_count_y, uint32_t group_count_z) override;
    void dispatch_indirect(GPUBuffer* buffer, uint64_t offset) override;

    void pipeline_barrier(uint32_t src_stage, uint32_t dst_stage, uint32_t dependency_flags,
                          uint32_t buffer_barrier_count, const BufferMemoryBarrier* buffer_barriers,
                          uint32_t texture_barrier_count, const TextureMemoryBarrier* texture_barriers) override;

    void copy_buffer_to_buffer(GPUBuffer* src, uint64_t src_offset, GPUBuffer* dst, uint64_t dst_offset, uint64_t size) override;
    void copy_buffer_to_texture(GPUBuffer* src, uint64_t offset, GPUTexture* dst, uint32_t mip_level, uint32_t array_layer, uint32_t width, uint32_t height, uint32_t depth) override;
    void copy_texture_to_buffer(GPUTexture* src, uint32_t mip_level, uint32_t array_layer, GPUBuffer* dst, uint64_t offset, uint32_t width, uint32_t height, uint32_t depth) override;
    void copy_texture_to_texture(GPUTexture* src, uint32_t src_mip, uint32_t src_layer, GPUTexture* dst, uint32_t dst_mip, uint32_t dst_layer, uint32_t width, uint32_t height, uint32_t depth) override;
    void blit_texture(GPUTexture* src, uint32_t src_mip, uint32_t src_layer, GPUTexture* dst, uint32_t dst_mip, uint32_t dst_layer, uint32_t width, uint32_t height, uint32_t depth, Filter filter) override;

    void write_timestamp(uint32_t query_pool, uint32_t query) override;
    void reset_query_pool(uint32_t query_pool, uint32_t first_query, uint32_t query_count) override;

    void end() override;
    void reset() override;

    id<MTLCommandBuffer> mtl_command_buffer() const { return cmd_buffer_; }
    id<MTLRenderCommandEncoder> render_encoder() const { return render_encoder_; }
    id<MTLComputeCommandEncoder> compute_encoder() const { return compute_encoder_; }
    id<MTLBlitCommandEncoder> blit_encoder() const { return blit_encoder_; }

    void begin_render_pass(const RenderPassBeginInfo& info) override;
    void end_render_pass() override;

    void bind_pipeline(GPUPipeline* pipeline) override;
    void bind_vertex_buffers(uint32_t first_binding, uint32_t binding_count, GPUBuffer** buffers, uint64_t* offsets) override;
    void bind_index_buffer(GPUBuffer* buffer, uint64_t offset, uint32_t index_type) override;
    void bind_descriptor_sets(uint32_t first_set, uint32_t set_count, void** sets, uint32_t dynamic_offset_count = 0, const uint32_t* dynamic_offsets = nullptr) override;

    void draw(uint32_t vertex_count, uint32_t instance_count, uint32_t first_vertex = 0, uint32_t first_instance = 0) override;
    void draw_indexed(uint32_t index_count, uint32_t instance_count, uint32_t first_index = 0, int32_t vertex_offset = 0, uint32_t first_instance = 0) override;
    void draw_indirect(GPUBuffer* buffer, uint64_t offset, uint32_t draw_count, uint32_t stride) override;
    void draw_indexed_indirect(GPUBuffer* buffer, uint64_t offset, uint32_t draw_count, uint32_t stride) override;

    void dispatch(uint32_t group_count_x, uint32_t group_count_y, uint32_t group_count_z) override;
    void dispatch_indirect(GPUBuffer* buffer, uint64_t offset) override;

    void pipeline_barrier(uint32_t src_stage, uint32_t dst_stage, uint32_t dependency_flags,
                          uint32_t buffer_barrier_count, const BufferMemoryBarrier* buffer_barriers,
                          uint32_t texture_barrier_count, const TextureMemoryBarrier* texture_barriers) override;

    void copy_buffer_to_buffer(GPUBuffer* src, uint64_t src_offset, GPUBuffer* dst, uint64_t dst_offset, uint64_t size) override;
    void copy_buffer_to_texture(GPUBuffer* src, uint64_t offset, GPUTexture* dst, uint32_t mip_level, uint32_t array_layer, uint32_t width, uint32_t height, uint32_t depth) override;
    void copy_texture_to_buffer(GPUTexture* src, uint32_t mip_level, uint32_t array_layer, GPUBuffer* dst, uint64_t offset, uint32_t width, uint32_t height, uint32_t depth) override;
    void copy_texture_to_texture(GPUTexture* src, uint32_t src_mip, uint32_t src_layer, GPUTexture* dst, uint32_t dst_mip, uint32_t dst_layer, uint32_t width, uint32_t height, uint32_t depth) override;
    void blit_texture(GPUTexture* src, uint32_t src_mip, uint32_t src_layer, GPUTexture* dst, uint32_t dst_mip, uint32_t dst_layer, uint32_t width, uint32_t height, uint32_t depth, Filter filter) override;

    void write_timestamp(uint32_t query_pool, uint32_t query) override;
    void reset_query_pool(uint32_t query_pool, uint32_t first_query, uint32_t query_count) override;

    void end() override;
    void reset() override;

    // Internal
    void begin_render_pass(const RenderPassBeginInfo& info) override;
    void end_render_pass() override;

    void bind_pipeline(GPUPipeline* pipeline) override;
    void bind_vertex_buffers(uint32_t first_binding, uint32_t binding_count, GPUBuffer** buffers, uint64_t* offsets) override;
    void bind_index_buffer(GPUBuffer* buffer, uint64_t offset, uint32_t index_type) override;
    void bind_descriptor_sets(uint32_t first_set, uint32_t set_count, void** sets, uint32_t dynamic_offset_count = 0, const uint32_t* dynamic_offsets = nullptr) override;

    void draw(uint32_t vertex_count, uint32_t instance_count, uint32_t first_vertex = 0, uint32_t first_instance = 0) override;
    void draw_indexed(uint32_t index_count, uint32_t instance_count, uint32_t first_index = 0, int32_t vertex_offset = 0, uint32_t first_instance = 0) override;
    void draw_indirect(GPUBuffer* buffer, uint64_t offset, uint32_t draw_count, uint32_t stride) override;
    void draw_indexed_indirect(GPUBuffer* buffer, uint64_t offset, uint32_t draw_count, uint32_t stride) override;

    void dispatch(uint32_t group_count_x, uint32_t group_count_y, uint32_t group_count_z) override;
    void dispatch_indirect(GPUBuffer* buffer, uint64_t offset) override;

    void pipeline_barrier(uint32_t src_stage, uint32_t dst_stage, uint32_t dependency_flags,
                          uint32_t buffer_barrier_count, const BufferMemoryBarrier* buffer_barriers,
                          uint32_t texture_barrier_count, const TextureMemoryBarrier* texture_barriers) override;

    void copy_buffer_to_buffer(GPUBuffer* src, uint64_t src_offset, GPUBuffer* dst, uint64_t dst_offset, uint64_t size) override;
    void copy_buffer_to_texture(GPUBuffer* src, uint64_t offset, GPUTexture* dst, uint32_t mip_level, uint32_t array_layer, uint32_t width, uint32_t height, uint32_t depth) override;
    void copy_texture_to_buffer(GPUTexture* src, uint32_t mip_level, uint32_t array_layer, GPUBuffer* dst, uint64_t offset, uint32_t width, uint32_t height, uint32_t depth) override;
    void copy_texture_to_texture(GPUTexture* src, uint32_t src_mip, uint32_t src_layer, GPUTexture* dst, uint32_t dst_mip, uint32_t dst_layer, uint32_t width, uint32_t height, uint32_t depth) override;
    void blit_texture(GPUTexture* src, uint32_t src_mip, uint32_t src_layer, GPUTexture* dst, uint32_t dst_mip, uint32_t dst_layer, uint32_t width, uint32_t height, uint32_t depth, Filter filter) override;

    void write_timestamp(uint32_t query_pool, uint32_t query) override;
    void reset_query_pool(uint32_t query_pool, uint32_t first_query, uint32_t query_count) override;

private:
    MetalContext* context_ = nullptr;
    id<MTLCommandBuffer> cmd_buffer_ = nil;
    id<MTLRenderCommandEncoder> render_encoder_ = nil;
    id<MTLComputeCommandEncoder> compute_encoder_ = nil;
    id<MTLBlitCommandEncoder> blit_encoder_ = nil;
    bool in_render_pass_ = false;
    bool in_compute_pass_ = false;
};

// ============================================================================
// Metal GPUContext Factory
// ============================================================================

std::unique_ptr<GPUContext> GPUContext::create(const Config& config) {
    return std::make_unique<MetalContext>(config);
}

}  // namespace gpu
}  // namespace neodroid

// ============================================================================
// MetalContext Implementation
// ============================================================================

MetalContext::MetalContext(const Config& config) : config_(config) {
    device_ = MTLCreateSystemDefaultDevice();
    if (!device_) {
        throw std::runtime_error("Failed to create MTLDevice");
    }

    command_queue_ = [device_ newCommandQueue];
    if (!command_queue_) {
        throw std::runtime_error("Failed to create MTLCommandQueue");
    }

    default_library_ = [device_ newDefaultLibrary];

    // Setup limits
    limits_.max_texture_dimension_2d = device_.maxTextureWidth;
    limits_.max_texture_dimension_3d = device_.maxTextureDepth;
    limits_.max_texture_array_layers = device_.maxTextureArrayLength;
    limits_.max_vertex_attributes = 31;
    limits_.max_vertex_bindings = 31;
    limits_.max_buffer_size = device_.maxBufferLength;
    limits_.max_uniform_buffer_range = 256 * 1024;
    limits_.max_storage_buffer_range = device_.maxBufferLength;
    limits_.max_push_constants_size = 0; // Metal uses argument buffers
    limits_.max_color_attachments = 8;
    limits_.max_sampler_anisotropy = device_.maxSamplerAnisotropy;
    limits_.supports_geometry_shader = false;
    limits_.supports_tessellation_shader = false;
    limits_.supports_compute_shader = true;
    limits_.supports_mesh_shader = false;
    limits_.supports_ray_tracing = false;
    limits_.supports_variable_pointers = true;

    // Create default pipeline cache
    // ... (pipeline cache setup)
}

MetalContext::~MetalContext() {
    wait_idle();
}

std::string MetalContext::get_device_name() const {
    return std::string([device_.name UTF8String]);
}

std::string MetalContext::get_driver_version() const {
    return "Metal " + std::string([[UIDevice currentDevice].systemVersion UTF8String]);
}

void MetalContext::begin_frame() {
    current_command_buffer_ = [command_queue_ commandBuffer];
    if (!current_command_buffer_) {
        throw std::runtime_error("Failed to create command buffer");
    }
    current_command_buffer_.label = [NSString stringWithFormat:@"Frame %u", current_frame_];
}

void MetalContext::end_frame() {
    if (current_command_buffer_) {
        [current_command_buffer_ commit];
        current_command_buffer_ = nil;
    }
    next_frame();
}

void MetalContext::wait_idle() {
    if (current_command_buffer_) {
        [current_command_buffer_ waitUntilCompleted];
    }
    [command_queue_ waitUntilCompleted];
}

void MetalContext::wait_idle() {
    if (current_command_buffer_) {
        [current_command_buffer_ waitUntilCompleted];
    }
    [command_queue_ waitUntilCompleted];
}

std::unique_ptr<GPUBuffer> MetalContext::create_buffer(const GPUBuffer::Desc& desc) {
    return std::make_unique<MetalBuffer>(this, desc);
}

std::unique_ptr<GPUTexture> MetalContext::create_texture(const GPUTexture::Desc& desc) {
    return std::make_unique<MetalTexture>(this, desc);
}

std::unique_ptr<GPUShaderModule> MetalContext::create_shader_module(const GPUShaderModule::Desc& desc) {
    return std::make_unique<MetalShaderModule>(this, desc);
}

std::unique_ptr<GPUPipeline> MetalContext::create_graphics_pipeline(const GPUPipeline::GraphicsDesc& desc) {
    return std::make_unique<MetalPipeline>(this, desc);
}

std::unique_ptr<GPUPipeline> MetalContext::create_compute_pipeline(const GPUPipeline::ComputeDesc& desc) {
    return std::make_unique<MetalPipeline>(this, desc);
}

std::unique_ptr<GPUSampler> MetalContext::create_sampler(const GPUSampler::Desc& desc) {
    return std::make_unique<MetalSampler>(this, desc);
}

std::unique_ptr<GPUCommandBuffer> MetalContext::create_command_buffer() {
    return std::make_unique<MetalCommandBuffer>(this);
}

void MetalContext::wait_idle() {
    [command_queue_ waitUntilCompleted];
}

void MetalContext::set_resource_name(uint64_t handle, std::string_view name) {
    // Metal doesn't have direct resource naming, use debug markers
}

GPUContext::MemoryStats MetalContext::get_memory_stats() {
    MemoryStats stats;
    stats.allocated = memory_allocated_;
    stats.used = memory_used_;
    stats.budget = [device_ recommendedMaxWorkingSetSize];
    return stats;
}

void MetalContext::insert_debug_marker(std::string_view name, uint32_t color) {
    if (!debug_markers_enabled_) return;
    if (current_command_buffer_) {
        NSString* name_str = [NSString stringWithUTF8String:name.data()];
        [current_command_buffer_ pushDebugGroup:name_str];
    }
}

void MetalContext::begin_debug_region(std::string_view name, uint32_t color) {
    if (!debug_markers_enabled_) return;
    if (current_command_buffer_) {
        NSString* name_str = [NSString stringWithUTF8String:name.data()];
        [current_command_buffer_ pushDebugGroup:[NSString stringWithUTF8String:name.data()]];
    }
}

void MetalContext::end_debug_region() {
    if (!debug_markers_enabled_) return;
    if (current_command_buffer_) {
        [current_command_buffer_ popDebugGroup];
    }
}

void MetalContext::track_resource(void* handle, std::string_view name) {
    // Track for debugging
}

void MetalContext::untrack_resource(void* handle) {
    // Untrack
}

}  // namespace gpu
}  // namespace neodroid

// ============================================================================
// C 接口导出（供 SurfaceFlinger 调用）
// ============================================================================

#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import <QuartzCore/QuartzCore.h>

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
        width:width height:height mipmapped:NO];
    desc.usage = MTLTextureUsageShaderRead;
    desc.storageMode = MTLStorageModeShared;

    id<MTLTexture> tex = [dev newTextureWithDescriptor:desc];
    if (!tex) return nullptr;

    // 上传像素数据
    MTLRegion region = {{0, 0, 0}, {(NSUInteger)width, (NSUInteger)height, 1}};
    NSUInteger bytesPerRow = (stride > 0) ? stride : (width * 4);
    [tex replaceRegion:region mipmapLevel:0 withBytes:pixels bytesPerRow:bytesPerRow];

    return (__bridge_retained void*)tex;
}

void* gpu_create_layer_texture(void* device, uint64_t handle) {
    // GPU 零拷贝：handle 已是 MTLTexture 的指针
    return (void*)(uintptr_t)handle;
}

void gpu_composite_texture(void* cmd_queue, void* target_tex, void* src_tex, const float* transform) {
    ensure_cmdbuf();
    if (!g_cmdbuf || !target_tex || !src_tex) return;

    id<MTLTexture> target = (__bridge id<MTLTexture>)target_tex;
    id<MTLTexture> src = (__bridge id<MTLTexture>)src_tex;

    // 使用 blit 命令复制（简化合成，实际应用 shader 混合）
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
    if (!layer || !texture) return;

    CAMetalLayer* metalLayer = (__bridge CAMetalLayer*)layer;
    id<MTLTexture> tex = (__bridge id<MTLTexture>)texture;

    @autoreleasepool {
        id<CAMetalDrawable> drawable = [metalLayer nextDrawable];
        if (!drawable) return;

        // 把合成纹理 blit 到 drawable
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
    g_clear = MTLClearColorMake(r, g, b, a);
}

} // extern "C"