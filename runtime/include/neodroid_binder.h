// NeoDroid Binder IPC 核心接口
#ifndef NEODROID_BINDER_H
#define NEODROID_BINDER_H

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include <functional>

namespace neodroid {
namespace binder {

// Binder 对象基类
class IBinder {
public:
    virtual ~IBinder() = default;
    virtual uint32_t get_handle() const = 0;
    virtual void inc_strong() = 0;
    virtual void dec_strong() = 0;
    virtual bool ping_binder() = 0;
    virtual int32_t transact(uint32_t code, const uint8_t* data, size_t size, uint8_t* reply, size_t reply_cap, size_t* reply_size) = 0;
};

// Binder 代理端
class BpBinder : public IBinder {
public:
    explicit BpBinder(uint32_t handle);
    ~BpBinder() override;
    
    uint32_t get_handle() const override;
    void inc_strong() override;
    void dec_strong() override;
    bool ping_binder() override;
    int32_t transact(uint32_t code, const uint8_t* data, size_t size, uint8_t* reply, size_t reply_cap, size_t* reply_size) override;

private:
    uint32_t handle_;
    int ref_count_{1};
};

// Binder 实体端 (服务实现)
class BBinder : public IBinder {
public:
    BBinder();
    virtual ~BBinder();
    
    uint32_t get_handle() const override;  // 实体端 handle 为 0
    void inc_strong() override;
    void dec_strong() override;
    bool ping_binder() override;
    virtual int32_t on_transact(uint32_t code, const uint8_t* data, size_t size, uint8_t* reply, size_t reply_cap, size_t* reply_size) = 0;
    int32_t transact(uint32_t code, const uint8_t* data, size_t size, uint8_t* reply, size_t reply_cap, size_t* reply_size) override;
};

// Binder 设备模拟 (/dev/binder)
class BinderDriver {
public:
    static BinderDriver& get_instance();
    
    // 注册服务
    bool add_service(const std::string& name, std::shared_ptr<IBinder> service);
    // 查找服务
    std::shared_ptr<IBinder> get_service(const std::string& name);
    // 列出所有服务
    std::vector<std::string> list_services();
    
    // 进程间通信
    int32_t transact(uint32_t target_handle, uint32_t code, const uint8_t* data, size_t size, uint8_t* reply, size_t reply_cap, size_t* reply_size);
    
    // 线程池管理
    void start_thread_pool();
    void join_thread_pool();

private:
    BinderDriver();
    std::map<std::string, std::shared_ptr<IBinder>> services_;
    std::map<uint32_t, std::shared_ptr<IBinder>> handles_;
    uint32_t next_handle_{1};
    std::mutex mutex_;
};

// Parcel 数据序列化
class Parcel {
public:
    Parcel();
    ~Parcel();
    
    // 写入基本类型
    void write_int32(int32_t val);
    void write_int64(int64_t val);
    void write_float(float val);
    void write_double(double val);
    void write_string(const std::string& str);
    void write_strong_binder(const std::shared_ptr<IBinder>& binder);
    
    // 读取基本类型
    int32_t read_int32();
    int64_t read_int64();
    float read_float();
    double read_double();
    std::string read_string();
    std::shared_ptr<IBinder> read_strong_binder();
    
    // 数据访问
    const uint8_t* data() const;
    size_t size() const;
    void set_data(const uint8_t* data, size_t size);
    void ensure_capacity(size_t additional);
    
private:
    std::vector<uint8_t> data_;
    size_t pos_{0};
};

// ServiceManager 服务注册/查找
class ServiceManager {
public:
    static ServiceManager& get_instance();
    
    // 注册服务
    bool add_service(const std::string& name, const std::shared_ptr<IBinder>& service);
    // 获取服务
    std::shared_ptr<IBinder> get_service(const std::string& name);
    // 列出服务
    std::vector<std::string> list_services();
    // 检查服务是否存在
    bool check_service(const std::string& name);

private:
    ServiceManager() = default;
    std::map<std::string, std::shared_ptr<IBinder>> services_;
    std::mutex mutex_;
};

} // namespace binder
} // namespace neodroid

#endif // NEODROID_BINDER_H