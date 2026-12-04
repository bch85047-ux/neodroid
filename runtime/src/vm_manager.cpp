// VM Manager - 虚拟机生命周期管理
// 统一管理 ART 虚拟机实例、dex 加载、JNI 调用
#include "neodroid_vm.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <vector>
#include <string>
#include <mutex>
#include <unordered_map>

namespace neodroid {
namespace vm {

// 全局 ART 运行时句柄
struct VMInstance {
    void* libart_handle;
    void* jni_invocation;
    JavaVM* jvm;
    JNIEnv* env;
    bool initialized;
    
    VMInstance() : libart_handle(nullptr), jni_invocation(nullptr), 
                   jvm(nullptr), env(nullptr), initialized(false) {}
};

static VMInstance g_vm;
static std::mutex g_vm_mutex;

// JNI 函数指针类型
typedef jint (*JNI_CreateJavaVM_t)(JavaVM**, JNIEnv**, void*);
typedef jint (*JNI_GetDefaultJavaVMInitArgs_t)(void*);
typedef jint (*JNI_GetCreatedJavaVMs_t)(JavaVM**, jsize, jsize*);

// 初始化 ART 运行时
bool vm_initialize(const char* libart_path, const char* boot_classpath) {
    std::lock_guard<std::mutex> lock(g_vm_mutex);
    
    if (g_vm.initialized) return true;
    
    // 1. 加载 libart.so
    g_vm.libart_handle = dlopen(libart_path, RTLD_LAZY | RTLD_GLOBAL);
    if (!g_vm.libart_handle) {
        fprintf(stderr, "[VM] dlopen failed: %s\n", dlerror());
        return false;
    }
    
    // 2. 获取 JNI_CreateJavaVM
    JNI_CreateJavaVM_t create_vm = 
        (JNI_CreateJavaVM_t)dlsym(g_vm.libart_handle, "JNI_CreateJavaVM");
    if (!create_vm) {
        fprintf(stderr, "[VM] dlsym JNI_CreateJavaVM failed: %s\n", dlerror());
        return false;
    }
    
    // 3. 设置 boot classpath
    if (boot_classpath) {
        setenv("BOOTCLASSPATH", boot_classpath, 1);
    }
    
    // 4. 创建 JavaVM
    JavaVMInitArgs vm_args;
    memset(&vm_args, 0, sizeof(vm_args));
    vm_args.version = JNI_VERSION_1_6;
    vm_args.nOptions = 0;
    vm_args.ignoreUnrecognized = JNI_TRUE;
    
    jint rc = create_vm(&g_vm.jvm, (void**)&g_vm.env, &vm_args);
    if (rc != JNI_OK) {
        fprintf(stderr, "[VM] JNI_CreateJavaVM failed: %d\n", rc);
        return false;
    }
    
    g_vm.initialized = true;
    printf("[VM] ART initialized successfully\n");
    return true;
}

// 销毁 VM
void vm_destroy() {
    std::lock_guard<std::mutex> lock(g_vm_mutex);
    if (g_vm.jvm) {
        g_vm.jvm->DestroyJavaVM();
        g_vm.jvm = nullptr;
    }
    if (g_vm.libart_handle) {
        dlclose(g_vm.libart_handle);
        g_vm.libart_handle = nullptr;
    }
    g_vm.initialized = false;
}

// 加载 dex 文件并执行 main 方法
int vm_exec_dex(const char* dex_path, const char* main_class, int argc, char** argv) {
    if (!g_vm.initialized) return -1;
    
    // 通过 JNI 调用 dex 加载和执行
    // 这里简化：实际需要通过 ClassLoader 加载 dex
    jclass string_class = g_vm.env->FindClass("java/lang/String");
    jobjectArray args = g_vm.env->NewObjectArray(argc, string_class);
    for (int i = 0; i < argc; i++) {
        g_vm.env->SetObjectArrayElement(args, i, g_vm.env->NewStringUTF(argv[i]));
    }
    
    jclass main_class = g_vm.env->FindClass("java/lang/Class");
    jmethodID for_name = g_vm.env->GetStaticMethodID(main_class, "forName", "(Ljava/lang/String;)Ljava/lang/Class;");
    jstring class_name = g_vm.env->NewStringUTF("java/lang/Class");
    // 简化：实际需要完整的 dex 加载逻辑
    
    return 0;
}

// 获取 JNIEnv（当前线程）
JNIEnv* vm_get_env() {
    return g_vm.env;
}

// 检查 VM 是否初始化
bool vm_is_initialized() {
    return g_vm.initialized;
}

// VMInstance 类实现
namespace neodroid {
namespace vm {

VMInstance& get_default_vm() {
    return g_vm;
}

bool VMInstance::initialize(const VMConfig& config) {
    std::lock_guard<std::mutex> lock(g_vm_mutex);
    
    if (initialized_) return true;
    
    // 1. 加载 libart.so
    libart_handle_ = dlopen(config.libart_path.c_str(), RTLD_LAZY | RTLD_GLOBAL);
    if (!libart_handle_) {
        fprintf(stderr, "[VM] dlopen failed: %s\n", dlerror());
        return false;
    }
    
    // 2. 获取 JNI_CreateJavaVM
    using JNI_CreateJavaVM_t = jint (*)(JavaVM**, JNIEnv**, void*);
    JNI_CreateJavaVM_t create_vm = 
        (JNI_CreateJavaVM_t)dlsym(libart_handle_, "JNI_CreateJavaVM");
    if (!create_vm) {
        fprintf(stderr, "[VM] dlsym JNI_CreateJavaVM failed: %s\n", dlerror());
        return false;
    }
    
    // 3. 设置 boot classpath
    if (!config.boot_classpath.empty()) {
        setenv("BOOTCLASSPATH", config.boot_classpath.c_str(), 1);
    }
    
    // 4. 设置 classpath
    if (!config.classpath.empty()) {
        setenv("CLASSPATH", config.classpath.c_str(), 1);
    }
    
    // 5. 创建 JavaVM
    JavaVMInitArgs vm_args;
    memset(&vm_args, 0, sizeof(vm_args));
    vm_args.version = JNI_VERSION_1_6;
    vm_args.nOptions = config.jvm_options.size();
    
    std::vector<JavaVMOption> options(config.jvm_options.size());
    for (size_t i = 0; i < config.jvm_options.size(); ++i) {
        options[i].optionString = const_cast<char*>(config.jvm_options[i].c_str());
    }
    vm_args.options = options.data();
    vm_args.ignoreUnrecognized = JNI_TRUE;
    
    using JNI_CreateJavaVM_t = jint (*)(JavaVM**, JNIEnv**, void*);
    JNI_CreateJavaVM_t create_vm = 
        (JNI_CreateJavaVM_t)dlsym(libart_handle_, "JNI_CreateJavaVM");
    
    jint rc = create_vm(&jvm_, (void**)&env_, &vm_args);
    if (rc != JNI_OK) {
        fprintf(stderr, "[VM] JNI_CreateJavaVM failed: %d\n", rc);
        return false;
    }
    
    initialized_ = true;
    printf("[VM] ART initialized successfully\n");
    return true;
}

void VMInstance::destroy() {
    std::lock_guard<std::mutex> lock(g_vm_mutex);
    if (jvm_) {
        jvm_->DestroyJavaVM();
        jvm_ = nullptr;
    }
    if (libart_handle_) {
        dlclose(libart_handle_);
        libart_handle_ = nullptr;
    }
    initialized_ = false;
}

int VMInstance::execute_dex(const std::string& dex_path, const std::string& main_class, 
                            const std::vector<std::string>& args) {
    if (!initialized_) return -1;
    
    // 通过 JNI 调用 dex 加载和执行
    jclass string_class = env_->FindClass("java/lang/String");
    jobjectArray args = env_->NewObjectArray(args.size(), string_class, nullptr);
    for (size_t i = 0; i < args.size(); ++i) {
        env_->SetObjectArrayElement(args, i, env_->NewStringUTF(args[i].c_str()));
    }
    
    // 简化：实际需要完整的 dex 加载逻辑
    // 这里只是框架
    printf("[VM] execute_dex: %s %s\n", dex_path.c_str(), main_class.c_str());
    return 0;
}

int VMInstance::start_activity(const std::string& package, const std::string& activity) {
    if (!initialized_) return -1;
    printf("[VM] start_activity: %s/%s\n", package.c_str(), activity.c_str());
    // 实际需要通过 ActivityManager 启动
    return 0;
}

JNIEnv* VMInstance::get_env() const {
    return env_;
}

bool VMInstance::is_initialized() const {
    return initialized_;
}

JavaVM* VMInstance::get_jvm() const {
    return jvm_;
}

// 全局便捷函数
VMInstance& get_default_vm() {
    return g_vm;
}

bool vm_initialize(const std::string& libart_path, const std::string& boot_classpath) {
    VMConfig config;
    config.libart_path = libart_path;
    config.boot_classpath = boot_classpath;
    return g_vm.initialize(config);
}

void vm_destroy() {
    g_vm.destroy();
}

int vm_exec_dex(const std::string& dex_path, const std::string& main_class, 
                const std::vector<std::string>& args) {
    return g_vm.execute_dex(dex_path, main_class, args);
}

int vm_start_activity(const std::string& package, const std::string& activity) {
    return g_vm.start_activity(package, activity);
}

} // namespace vm
} // namespace neodroid