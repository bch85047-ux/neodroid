// NeoDroid GPU Abstraction Layer
// Unified Metal/Vulkan backend for Android graphics stack
#ifndef NEODROID_GPU_H
#define NEODROID_GPU_H

#include <cstdint>
#include <vector>
#include <string>
#include <functional>
#include <memory>
#include <string_view>

namespace neodroid {
namespace gpu {

// Forward declarations
struct GPUContext;
struct GPUCommandBuffer;
struct GPUBuffer;
struct GPUTexture;
struct GPUPipeline;
struct GPUSampler;
struct GPUShaderModule;

// GPU backend types
enum class GPUBackend {
    Unknown = 0,
    Metal = 1,
    Vulkan = 2,
};

// Pixel formats
enum class PixelFormat : uint32_t {
    Unknown = 0,
    R8_UNORM = 1,
    RG8_UNORM = 2,
    RGBA8_UNORM = 3,
    BGRA8_UNORM = 4,
    RGBA8_SRGB = 5,
    R16_FLOAT = 10,
    RG16_FLOAT = 11,
    RGBA16_FLOAT = 12,
    R32_FLOAT = 20,
    RG32_FLOAT = 21,
    RGBA32_FLOAT = 22,
    D24_UNORM_S8_UINT = 30,
    D32_FLOAT = 31,
};

// Buffer usage flags
enum class BufferUsage : uint32_t {
    None = 0,
    Vertex = 1 << 0,
    Index = 1 << 1,
    Uniform = 1 << 2,
    Storage = 1 << 3,
    Indirect = 1 << 4,
    TransferSrc = 1 << 5,
    TransferDst = 1 << 6,
};

// Texture usage flags
enum class TextureUsage : uint32_t {
    None = 0,
    Sampled = 1 << 0,
    Storage = 1 << 1,
    ColorAttachment = 1 << 2,
    DepthStencilAttachment = 1 << 3,
    TransferSrc = 1 << 4,
    TransferDst = 1 << 5,
};

// Shader stages
enum class ShaderStage : uint32_t {
    None = 0,
    Vertex = 1 << 0,
    Fragment = 1 << 1,
    Compute = 1 << 2,
};

// Primitive topology
enum class PrimitiveTopology : uint32_t {
    PointList = 0,
    LineList = 1,
    LineStrip = 2,
    TriangleList = 3,
    TriangleStrip = 4,
    TriangleFan = 5,
};

// Cull mode
enum class CullMode : uint32_t {
    None = 0,
    Front = 1,
    Back = 2,
    FrontAndBack = 3,
};

// Front face
enum class FrontFace : uint32_t {
    CounterClockwise = 0,
    Clockwise = 1,
};

// Compare operations
enum class CompareOp : uint32_t {
    Never = 0,
    Less = 1,
    Equal = 2,
    LessOrEqual = 3,
    Greater = 4,
    NotEqual = 5,
    GreaterOrEqual = 6,
    Always = 7,
};

// Blend factors
enum class BlendFactor : uint32_t {
    Zero = 0,
    One = 1,
    SrcColor = 2,
    OneMinusSrcColor = 3,
    DstColor = 4,
    OneMinusDstColor = 5,
    SrcAlpha = 5,
    OneMinusSrcAlpha = 6,
    DstAlpha = 6,
    OneMinusDstAlpha = 7,
    ConstantColor = 7,
    OneMinusConstantColor = 8,
    ConstantAlpha = 8,
    OneMinusConstantAlpha = 9,
    SrcAlphaSaturate = 9,
};

// Blend operations
enum class BlendOp : uint32_t {
    Add = 0,
    Subtract = 1,
    ReverseSubtract = 2,
    Min = 3,
    Max = 4,
};

// Color component flags
enum class ColorComponent : uint32_t {
    None = 0,
    R = 1 << 0,
    G = 1 << 1,
    B = 1 << 2,
    A = 1 << 3,
    RGBA = R | G | B | A,
};

// GPU resource base class
class GPUObject {
public:
    virtual ~GPUObject() = default;
    virtual uint64_t get_handle() const = 0;
    virtual void destroy() = 0;
};

// GPU Context - main entry point
class GPUContext {
public:
    struct Config {
        GPUBackend preferred_backend = GPUBackend::Metal;
        bool enable_validation = false;
        bool enable_debug_markers = false;
        uint32_t max_frames_in_flight = 3;
    };

    static std::unique_ptr<GPUContext> create(const Config& config = {});
    virtual ~GPUContext() = default;

    // Backend info
    virtual GPUBackend get_backend() const = 0;
    virtual std::string get_device_name() const = 0;
    virtual std::string get_driver_version() const = 0;

    // Device capabilities
    struct Limits {
        uint32_t max_texture_dimension_2d = 16384;
        uint32_t max_texture_dimension_3d = 2048;
        uint32_t max_texture_array_layers = 2048;
        uint32_t max_vertex_attributes = 16;
        uint32_t max_vertex_bindings = 16;
        uint64_t max_buffer_size = 1ULL << 30;
        uint32_t max_uniform_buffer_range = 65536;
        uint32_t max_storage_buffer_range = 1ULL << 27;
        uint32_t max_push_constants_size = 128;
        uint32_t max_color_attachments = 8;
        uint32_t max_sampler_anisotropy = 16;
        bool supports_geometry_shader = true;
        bool supports_tessellation_shader = true;
        bool supports_compute_shader = true;
        bool supports_mesh_shader = false;
        bool supports_ray_tracing = false;
        bool supports_variable_pointers = true;
    };
    virtual const Limits& get_limits() const = 0;

    // Frame management
    virtual void begin_frame() = 0;
    virtual void end_frame() = 0;
    virtual void wait_idle() = 0;
    virtual uint32_t get_current_frame_index() const = 0;
    virtual uint64_t get_frame_number() const = 0;

    // Resource creation
    virtual std::unique_ptr<GPUBuffer> create_buffer(const GPUBuffer::Desc& desc) = 0;
    virtual std::unique_ptr<GPUTexture> create_texture(const GPUTexture::Desc& desc) = 0;
    virtual std::unique_ptr<GPUShaderModule> create_shader_module(const GPUShaderModule::Desc& desc) = 0;
    virtual std::unique_ptr<GPUPipeline> create_graphics_pipeline(const GPUPipeline::GraphicsDesc& desc) = 0;
    virtual std::unique_ptr<GPUPipeline> create_compute_pipeline(const GPUPipeline::ComputeDesc& desc) = 0;
    virtual std::unique_ptr<GPUSampler> create_sampler(const GPUSampler::Desc& desc) = 0;
    virtual std::unique_ptr<GPUCommandBuffer> create_command_buffer() = 0;

    // Resource management
    virtual void wait_idle() = 0;
    virtual void set_resource_name(uint64_t handle, std::string_view name) = 0;

    // Memory stats
    struct MemoryStats {
        uint64_t allocated = 0;
        uint64_t used = 0;
        uint64_t budget = 0;
    };
    virtual MemoryStats get_memory_stats() = 0;

    // Debug
    virtual void insert_debug_marker(std::string_view name, uint32_t color = 0xFFFFFFFF) = 0;
    virtual void begin_debug_region(std::string_view name, uint32_t color = 0xFFFFFFFF) = 0;
    virtual void end_debug_region() = 0;
};

// GPU Buffer
class GPUBuffer : public GPUObject {
public:
    struct Desc {
        uint64_t size = 0;
        BufferUsage usage = BufferUsage::None;
        bool mapped = false;
        bool coherent = false;
    };

    static std::unique_ptr<GPUBuffer> create(GPUContext* ctx, const Desc& desc);

    virtual void* map() = 0;
    virtual void unmap() = 0;
    virtual void flush(uint64_t offset = 0, uint64_t size = UINT64_MAX) = 0;
    virtual void invalidate(uint64_t offset = 0, uint64_t size = UINT64_MAX) = 0;
    virtual void write(const void* data, uint64_t offset, uint64_t size) = 0;
    virtual void read(void* data, uint64_t offset, uint64_t size) = 0;
    virtual uint64_t get_size() const = 0;
    virtual uint64_t get_device_address() const = 0;
};

// GPU Texture
class GPUTexture : public GPUObject {
public:
    struct Desc {
        uint32_t width = 1;
        uint32_t height = 1;
        uint32_t depth = 1;
        uint32_t mip_levels = 1;
        uint32_t array_layers = 1;
        PixelFormat format = PixelFormat::RGBA8_UNORM;
        TextureUsage usage = TextureUsage::Sampled;
        uint32_t sample_count = 1;
        bool generate_mipmaps = false;
    };

    static std::unique_ptr<GPUTexture> create(GPUContext* ctx, const Desc& desc);

    virtual void* map() = 0;
    virtual void unmap() = 0;
    virtual void write(const void* data, uint32_t layer = 0, uint32_t mip_level = 0) = 0;
    virtual void read(void* data, uint32_t layer = 0, uint32_t mip_level = 0) = 0;
    virtual void generate_mipmaps() = 0;
    virtual void transition_layout(TextureUsage old_usage, TextureUsage new_usage) = 0;
};

// GPU Shader Module
class GPUShaderModule : public GPUObject {
public:
    struct Desc {
        std::vector<uint32_t> spirv;  // SPIR-V bytecode
        ShaderStage stage = ShaderStage::Vertex;
        std::string entry_point = "main";
    };

    static std::unique_ptr<GPUShaderModule> create(GPUContext* ctx, const Desc& desc);
};

// GPU Sampler
class GPUSampler : public GPUObject {
public:
    struct Desc {
        enum class Filter { Nearest, Linear };
        enum class AddressMode { Repeat, MirroredRepeat, ClampToEdge, ClampToBorder, MirrorClampToEdge };
        enum class BorderColor { TransparentBlack, OpaqueBlack, OpaqueWhite };

        Filter min_filter = Filter::Linear;
        Filter mag_filter = Filter::Linear;
        AddressMode address_mode_u = AddressMode::Repeat;
        AddressMode address_mode_v = AddressMode::Repeat;
        AddressMode address_mode_w = AddressMode::Repeat;
        BorderColor border_color = BorderColor::TransparentBlack;
        float min_lod = 0.0f;
        float max_lod = 1000.0f;
        float lod_bias = 0.0f;
        bool anisotropy_enable = false;
        float max_anisotropy = 1.0f;
        bool compare_enable = false;
    };

    static std::unique_ptr<GPUSampler> create(GPUContext* ctx, const Desc& desc);
};

// GPU Pipeline
class GPUPipeline : public GPUObject {
public:
    struct VertexInput {
        struct Attribute {
            uint32_t location = 0;
            uint32_t binding = 0;
            PixelFormat format = PixelFormat::RGBA8_UNORM;
            uint32_t offset = 0;
        };
        struct Binding {
            uint32_t binding = 0;
            uint32_t stride = 0;
            enum class InputRate { Vertex, Instance } input_rate = InputRate::Vertex;
        };
        std::vector<Attribute> attributes;
        std::vector<Binding> bindings;
    };

    struct ColorBlendAttachment {
        bool blend_enable = false;
        BlendFactor src_color_blend_factor = BlendFactor::One;
        BlendFactor dst_color_blend_factor = BlendFactor::Zero;
        BlendOp color_blend_op = BlendOp::Add;
        BlendFactor src_alpha_blend_factor = BlendFactor::One;
        BlendFactor dst_alpha_blend_factor = BlendFactor::Zero;
        BlendOp alpha_blend_op = BlendOp::Add;
        ColorComponent color_write_mask = ColorComponent::RGBA;
    };

    struct RasterizationState {
        bool depth_clamp_enable = false;
        bool rasterizer_discard_enable = false;
        enum class PolygonMode { Fill, Line, Point } polygon_mode = PolygonMode::Fill;
        CullMode cull_mode = CullMode::Back;
        FrontFace front_face = FrontFace::CounterClockwise;
        bool depth_bias_enable = false;
        float depth_bias_constant_factor = 0.0f;
        float depth_bias_clamp = 0.0f;
        float depth_bias_slope_factor = 0.0f;
        float line_width = 1.0f;
    };

    struct MultisampleState {
        bool sample_shading_enable = false;
        float min_sample_shading = 1.0f;
        uint32_t sample_count = 1;
        bool alpha_to_coverage_enable = false;
        bool alpha_to_one_enable = false;
    };

    struct DepthStencilState {
        bool depth_test_enable = true;
        bool depth_write_enable = true;
        CompareOp depth_compare_op = CompareOp::LessOrEqual;
        bool depth_bounds_test_enable = false;
        float min_depth_bounds = 0.0f;
        float max_depth_bounds = 1.0f;
        bool stencil_test_enable = false;
    };

    struct ColorBlendState {
        bool logic_op_enable = false;
        enum class LogicOp { Clear, And, AndReverse, Copy, AndInvert, NoOp, Xor, Or, Nor, Equiv, Invert, AndReverse, CopyInverted, OrInvert, Nand, Set } logic_op = LogicOp::Copy;
        std::vector<ColorBlendAttachment> attachments;
        float blend_constants[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    };

    struct GraphicsDesc {
        std::vector<GPUShaderModule*> shader_modules;
        VertexInput vertex_input;
        PrimitiveTopology topology = PrimitiveTopology::TriangleList;
        RasterizationState rasterization;
        MultisampleState multisample;
        DepthStencilState depth_stencil;
        ColorBlendState color_blend;
        uint32_t subpass = 0;
    };

    struct ComputeDesc {
        GPUShaderModule* shader_module = nullptr;
        std::string entry_point = "main";
    };

    virtual ~GPUPipeline() = default;
};

// GPU Command Buffer
class GPUCommandBuffer {
public:
    enum class Level { Primary, Secondary };

    virtual ~GPUCommandBuffer() = default;
    virtual void begin(bool one_time_submit = true) = 0;
    virtual void end() = 0;
    virtual void reset() = 0;

    // Render pass
    struct RenderPassBeginInfo {
        GPUTexture* color_attachments[8] = {nullptr};
        GPUTexture* depth_stencil = nullptr;
        uint32_t width = 0;
        uint32_t height = 0;
        uint32_t layers = 1;
        struct ClearValue {
            float color[4] = {0.0f, 0.0f, 0.0f, 1.0f};
            float depth = 1.0f;
            uint32_t stencil = 0;
        } clear_values[8];
        uint32_t color_attachment_count = 1;
    };
    virtual void begin_render_pass(const RenderPassBeginInfo& info) = 0;
    virtual void end_render_pass() = 0;

    // Pipeline
    virtual void bind_pipeline(GPUPipeline* pipeline) = 0;
    virtual void bind_vertex_buffers(uint32_t first_binding, uint32_t binding_count, GPUBuffer** buffers, uint64_t* offsets) = 0;
    virtual void bind_index_buffer(GPUBuffer* buffer, uint64_t offset, uint32_t index_type) = 0;
    virtual void bind_descriptor_sets(uint32_t first_set, uint32_t set_count, /*descriptor sets*/ void** sets, uint32_t dynamic_offset_count = 0, const uint32_t* dynamic_offsets = nullptr) = 0;

    // Draw
    virtual void draw(uint32_t vertex_count, uint32_t instance_count, uint32_t first_vertex = 0, uint32_t first_instance = 0) = 0;
    virtual void draw_indexed(uint32_t index_count, uint32_t instance_count, uint32_t first_index = 0, int32_t vertex_offset = 0, uint32_t first_instance = 0) = 0;
    virtual void draw_indirect(GPUBuffer* buffer, uint64_t offset, uint32_t draw_count, uint32_t stride) = 0;
    virtual void draw_indexed_indirect(GPUBuffer* buffer, uint64_t offset, uint32_t draw_count, uint32_t stride) = 0;

    // Dispatch
    virtual void dispatch(uint32_t group_count_x, uint32_t group_count_y, uint32_t group_count_z) = 0;
    virtual void dispatch_indirect(GPUBuffer* buffer, uint64_t offset) = 0;

    // Barriers
    struct BufferMemoryBarrier {
        GPUBuffer* buffer = nullptr;
        uint64_t offset = 0;
        uint64_t size = UINT64_MAX;
        uint32_t src_access = 0;
        uint32_t dst_access = 0;
    };
    struct TextureMemoryBarrier {
        GPUTexture* texture = nullptr;
        TextureUsage old_usage = TextureUsage::None;
        TextureUsage new_usage = TextureUsage::None;
        uint32_t base_mip_level = 0;
        uint32_t level_count = 1;
        uint32_t base_array_layer = 0;
        uint32_t layer_count = 1;
    };
    virtual void pipeline_barrier(uint32_t src_stage, uint32_t dst_stage, uint32_t dependency_flags, uint32_t buffer_barrier_count, const BufferMemoryBarrier* buffer_barriers, uint32_t texture_barrier_count, const TextureMemoryBarrier* texture_barriers) = 0;

    // Copy commands
    virtual void copy_buffer_to_buffer(GPUBuffer* src, uint64_t src_offset, GPUBuffer* dst, uint64_t dst_offset, uint64_t size) = 0;
    virtual void copy_buffer_to_texture(GPUBuffer* src, uint64_t offset, GPUTexture* dst, uint32_t mip_level, uint32_t array_layer, uint32_t width, uint32_t height, uint32_t depth) = 0;
    virtual void copy_texture_to_buffer(GPUTexture* src, uint32_t mip_level, uint32_t array_layer, GPUBuffer* dst, uint64_t offset, uint32_t width, uint32_t height, uint32_t depth) = 0;
    virtual void copy_texture_to_texture(GPUTexture* src, uint32_t src_mip, uint32_t src_layer, GPUTexture* dst, uint32_t dst_mip, uint32_t dst_layer, uint32_t width, uint32_t height, uint32_t depth) = 0;
    virtual void blit_texture(GPUTexture* src, uint32_t src_mip, uint32_t src_layer, GPUTexture* dst, uint32_t dst_mip, uint32_t dst_layer, uint32_t width, uint32_t height, uint32_t depth, Filter filter) = 0;

    // Queries
    virtual void write_timestamp(uint32_t query_pool, uint32_t query) = 0;
    virtual void reset_query_pool(uint32_t query_pool, uint32_t first_query, uint32_t query_count) = 0;
};

}  // namespace gpu
}  // namespace neodroid

#endif  // NEODROID_GPU_H
