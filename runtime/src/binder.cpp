// NeoDroid Binder IPC 核心实现
#include "neodroid_binder.h"
#include <iostream>
#include <cstring>
#include <algorithm>

namespace neodroid {
namespace binder {

// BpBinder 实现
BpBinder::BpBinder(uint32_t handle) : handle_(handle) {}

BpBinder::~BpBinder() {}

uint32_t BpBinder::get_handle() const {
    return handle_;
}

void BpBinder::inc_strong() {
    ref_count_++;
}

void BpBinder::dec_strong() {
    if (--ref_count_ == 0) {
        delete this;
    }
}

bool BpBinder::ping_binder() {
    // 发送 PING_TRANSACTION (0) 来检查服务是否存活
    uint8_t reply[4];
    size_t reply_size = 0;
    int32_t result = transact(0, nullptr, 0, nullptr, 4, nullptr);
    return result == 0;
}

int32_t BpBinder::transact(uint32_t code, const uint8_t* data, size_t size, uint8_t* reply, size_t reply_cap, size_t* reply_size) {
    // 通过 Binder 驱动进行跨进程调用
    // 这里简化实现，实际需要通过 binder 驱动
    return -38; // ENOSYS - 待实现
}

// BBinder 实现
BBinder::BBinder() {}

BBinder::~BBinder() {}

uint32_t BBinder::get_handle() const {
    return 0; // 实体端 handle 为 0
}

void BBinder::inc_strong() {}

void BBinder::dec_strong() {}

bool BBinder::ping_binder() {
    return true;
}

int32_t BBinder::transact(uint32_t code, const uint8_t* data, size_t size, uint8_t* reply, size_t reply_cap, size_t* reply_size) {
    return on_transact(code, data, size, reply, reply_cap, reply_size);
}

// BinderDriver 实现
BinderDriver& BinderDriver::get_instance() {
    static BinderDriver instance;
    return instance;
}

BinderDriver::BinderDriver() : next_handle_(1) {}

bool BinderDriver::add_service(const std::string& name, std::shared_ptr<IBinder> service) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (services_.find(name) != services_.end()) {
        return false; // 服务已存在
    }
    services_[name] = service;
    
    uint32_t handle = next_handle_++;
    handles_[handle] = service;
    
    // 如果是 BpBinder，设置 handle
    if (auto bp = std::dynamic_pointer_cast<BpBinder>(service)) {
        // 实际实现中需要设置 handle
    }
    
    return true;
}

std::shared_ptr<IBinder> BinderDriver::get_service(const std::string& name) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = services_.find(name);
    if (it != services_.end()) {
        return it->second;
    }
    return nullptr;
}

std::vector<std::string> BinderDriver::list_services() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::string> names;
    for (const auto& pair : services_) {
        names.push_back(pair.first);
    }
    return names;
}

int32_t BinderDriver::transact(uint32_t target_handle, uint32_t code, const uint8_t* data, size_t size, uint8_t* reply, size_t reply_cap, size_t* reply_size) {
    auto it = handles_.find(target_handle);
    if (it == handles_.end()) {
        return -38; // ENOSYS
    }
    
    auto binder = it->second;
    if (auto bp = std::dynamic_pointer_cast<BpBinder>(binder)) {
        return bp->transact(0, nullptr, 0, nullptr, 0, nullptr); // 简化实现
    } else if (auto bb = std::dynamic_pointer_cast<BBinder>(binder)) {
        // 实体端直接调用 on_transact
        return 0;
    }
    return -38;
}

void BinderDriver::start_thread_pool() {
    // 启动 binder 线程池
}

void BinderDriver::join_thread_pool() {
    // 等待线程池结束
}

// Parcel 实现
Parcel::Parcel() : pos_(0) {}

Parcel::~Parcel() {}

void Parcel::write_int32(int32_t val) {
    ensure_capacity(4);
    *reinterpret_cast<int32_t*>(data_.data() + pos_) = val;
    pos_ += 4;
}

void Parcel::write_int64(int64_t val) {
    ensure_capacity(8);
    *reinterpret_cast<int64_t*>(data_.data() + pos_) = val;
    pos_ += 8;
}

void Parcel::write_float(float val) {
    ensure_capacity(4);
    *reinterpret_cast<float*>(data_.data() + pos_) = val;
    pos_ += 4;
}

void Parcel::write_double(double val) {
    ensure_capacity(8);
    *reinterpret_cast<double*>(data_.data() + pos_) = val;
    pos_ += 8;
}

void Parcel::write_string(const std::string& str) {
    uint32_t len = str.size();
    write_int32(len);
    ensure_capacity(len);
    memcpy(data_.data() + pos_, str.c_str(), len);
    pos_ += len;
}

void Parcel::write_strong_binder(const std::shared_ptr<IBinder>& binder) {
    // 简化实现：写入 handle
    uint32_t handle = 0;
    if (binder) {
        if (auto bp = std::dynamic_pointer_cast<BpBinder>(binder)) {
            handle = bp->get_handle();
        }
    }
    write_int32(static_cast<int32_t>(handle));
}

int32_t Parcel::read_int32() {
    if (pos_ + 4 > data_.size()) return 0;
    int32_t val = *reinterpret_cast<const int32_t*>(data_.data() + pos_);
    pos_ += 4;
    return val;
}

int64_t Parcel::read_int64() {
    if (pos_ + 8 > data_.size()) return 0;
    int64_t val = *reinterpret_cast<const int64_t*>(data_.data() + pos_);
    pos_ += 8;
    return val;
}

float Parcel::read_float() {
    if (pos_ + 4 > data_.size()) return 0;
    float val = *reinterpret_cast<const float*>(data_.data() + pos_);
    pos_ += 4;
    return val;
}

double Parcel::read_double() {
    if (pos_ + 8 > data_.size()) return 0;
    double val = *reinterpret_cast<const double*>(data_.data() + pos_);
    pos_ += 8;
    return val;
}

std::string Parcel::read_string() {
    int32_t len = read_int32();
    if (len < 0 || pos_ + len > data_.size()) return "";
    std::string str(reinterpret_cast<const char*>(data_.data() + pos_), len);
    pos_ += len;
    return str;
}

std::shared_ptr<IBinder> Parcel::read_strong_binder() {
    // 简化实现
    return nullptr;
}

void Parcel::ensure_capacity(size_t additional) {
    if (pos_ + additional > data_.size()) {
        data_.resize(pos_ + additional);
    }
}

const uint8_t* Parcel::data() const {
    return data_.data();
}

size_t Parcel::size() const {
    return pos_;
}

void Parcel::set_data(const uint8_t* data, size_t size) {
    data_.assign(data, data + size);
    pos_ = 0;
}

// ServiceManager 实现
ServiceManager& ServiceManager::get_instance() {
    static ServiceManager instance;
    return instance;
}

bool ServiceManager::add_service(const std::string& name, const std::shared_ptr<IBinder>& service) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (services_.find(name) != services_.end()) {
        return false;
    }
    services_[name] = service;
    return true;
}

std::shared_ptr<IBinder> ServiceManager::get_service(const std::string& name) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = services_.find(name);
    if (it != services_.end()) {
        return it->second;
    }
    return nullptr;
}

std::vector<std::string> ServiceManager::list_services() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::string> names;
    for (const auto& pair : services_) {
        names.push_back(pair.first);
    }
    return names;
}

bool ServiceManager::check_service(const std::string& name) {
    std::lock_guard<std::mutex> lock(mutex_);
    return services_.find(name) != services_.end();
}

} // namespace binder
} // namespace neodroid
