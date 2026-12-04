// VM Manager - 虚拟机生命周期管理接口
#ifndef NEODROID_VM_H
#define NEODROID_VM_H

#include <string>
#include <vector>

namespace neodroid {
namespace vm {

// VM 实例配置
struct VMConfig {
    std::string libart_path;        // libart.so 路径
    std::string boot_classpath;     // boot classpath
    std::string classpath;          // 应用 classpath
    std::vector<std::string> jvm_options;  // JVM 选项
    bool enable_jit = false;        // 伪 JIT 开关
    size_t heap_size = 256 * 1024 * 1024;  // 256MB 默认堆
};

// VM 实例句柄
class VMInstance {
public:
    VMInstance() = default;
    ~VMInstance() { destroy(); }
    
    // 初始化 ART 运行时
    bool initialize(const VMConfig& config);
    
    // 销毁实例
    void destroy();
    
    // 执行 dex 文件
    int execute_dex(const std::string& dex_path, const std::string& main_class, 
                    const std::vector<std::string>& args = {});
    
    // 通过包名启动 Activity
    int start_activity(const std::string& package, const std::string& activity);
    
    // 获取 JNIEnv（不透明指针，避免依赖 NDK jni.h）
    void* get_env() const { return env_; }
    
    // 检查是否初始化
    bool is_initialized() const { return initialized_; }
    
    // 获取 JavaVM
    JavaVM* get_jvm() const { return jvm_; }

private:
    void* libart_handle_ = nullptr;
    JavaVM* jvm_ = nullptr;
    void* env_ = nullptr;
    bool initialized_ = false;
};

// 全局默认实例
VMInstance& get_default_vm();

// 便捷函数
bool vm_initialize(const std::string& libart_path, const std::string& boot_classpath = "");
void vm_destroy();
int vm_exec_dex(const std::string& dex_path, const std::string& main_class, 
                const std::vector<std::string>& args = {});
int vm_start_activity(const std::string& package, const std::string& activity);

} // namespace vm
} // namespace neodroid

#endif // NEODROID_VM_H