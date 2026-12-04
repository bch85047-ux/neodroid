// NeoDroid Clipboard Synchronization - pimpl implementation
#include "neodroid_clipboard.h"
#include <fstream>
#include <thread>
#include <atomic>
#include <condition_variable>
#include <filesystem>
#include <cstring>

namespace neodroid {
namespace clipboard {

struct ClipboardManager::Impl {
    Config config;
    std::atomic<bool> running{false};
    std::thread monitor_thread;
    std::mutex mutex;
    std::condition_variable cv;

    std::string mime_type;
    std::vector<uint8_t> data;
    uint64_t sequence = 0;
    uint64_t last_seen_seq = 0;

    ChangeCallback callback;
    std::mutex callback_mutex;

    Stats stats;

    std::string path;

    void ensure_file() {
        std::filesystem::path p(path);
        if (p.has_parent_path()) {
            std::error_code ec;
            std::filesystem::create_directories(p.parent_path(), ec);
        }
        if (!std::filesystem::exists(path)) {
            std::ofstream f(path, std::ios::binary);
            uint64_t zero = 0;
            f.write(reinterpret_cast<const char*>(&zero), sizeof(zero));
        }
    }

    void write_file(const std::string& mime, const std::vector<uint8_t>& d) {
        std::ofstream f(path, std::ios::binary | std::ios::trunc);
        if (!f) return;
        uint64_t seq = ++sequence;
        uint32_t mime_len = static_cast<uint32_t>(mime.size());
        uint64_t data_len = d.size();
        f.write(reinterpret_cast<const char*>(&seq), sizeof(seq));
        f.write(reinterpret_cast<const char*>(&mime_len), sizeof(mime_len));
        f.write(mime.data(), mime_len);
        f.write(reinterpret_cast<const char*>(&data_len), sizeof(data_len));
        f.write(reinterpret_cast<const char*>(d.data()), data_len);
    }

    void read_file() {
        std::ifstream f(path, std::ios::binary);
        if (!f) return;
        uint64_t seq = 0;
        uint32_t mime_len = 0;
        uint64_t data_len = 0;
        if (!f.read(reinterpret_cast<char*>(&seq), sizeof(seq))) return;
        if (seq == last_seen_seq) return;
        if (!f.read(reinterpret_cast<char*>(&mime_len), sizeof(mime_len))) return;
        if (mime_len > 4096) return;
        std::string mime(mime_len, '\0');
        f.read(mime.data(), mime_len);
        if (!f.read(reinterpret_cast<char*>(&data_len), sizeof(data_len))) return;
        if (data_len > 16 * 1024 * 1024) return;
        std::vector<uint8_t> d(data_len);
        f.read(reinterpret_cast<char*>(d.data()), data_len);
        last_seen_seq = seq;
        {
            std::lock_guard<std::mutex> lk(mutex);
            mime_type = std::move(mime);
            data = std::move(d);
            ++stats.host_to_guest_syncs;
            stats.bytes_synced += data.size();
        }
        std::lock_guard<std::mutex> cb(callback_mutex);
        if (callback) callback(mime_type, data);
    }

    void monitor_loop() {
        while (running.load()) {
            read_file();
            std::unique_lock<std::mutex> lk(mutex);
            cv.wait_for(lk, config.sync_interval, [this] { return !running.load(); });
        }
    }
};

ClipboardManager::ClipboardManager() : ClipboardManager(Config{}) {}

ClipboardManager::ClipboardManager(const Config& config)
    : impl_(std::make_unique<Impl>()) {
    impl_->config = config;
    impl_->path = config.host_clipboard_path.empty()
        ? "/tmp/neodroid_clipboard.bin"
        : config.host_clipboard_path;
    impl_->ensure_file();
}

ClipboardManager::~ClipboardManager() {
    stop();
}

bool ClipboardManager::start() {
    bool expected = false;
    if (!impl_->running.compare_exchange_strong(expected, true)) return false;
    impl_->monitor_thread = std::thread(&Impl::monitor_loop, impl_.get());
    return true;
}

void ClipboardManager::stop() {
    if (!impl_->running.exchange(false)) return;
    impl_->cv.notify_all();
    if (impl_->monitor_thread.joinable()) impl_->monitor_thread.join();
}

bool ClipboardManager::set_clipboard(const std::string& mime_type,
                                     const std::vector<uint8_t>& data) {
    if (data.size() > impl_->config.max_clipboard_size) return false;
    std::lock_guard<std::mutex> lk(impl_->mutex);
    impl_->mime_type = mime_type;
    impl_->data = data;
    impl_->write_file(mime_type, data);
    ++impl_->stats.guest_to_host_syncs;
    impl_->stats.bytes_synced += data.size();
    return true;
}

bool ClipboardManager::set_clipboard_text(const std::string& text) {
    std::vector<uint8_t> bytes(text.begin(), text.end());
    return set_clipboard("text/plain;charset=utf-8", bytes);
}

bool ClipboardManager::get_clipboard(std::string* mime_type,
                                     std::vector<uint8_t>* data) {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    if (impl_->data.empty()) return false;
    if (mime_type) *mime_type = impl_->mime_type;
    if (data) *data = impl_->data;
    return true;
}

std::string ClipboardManager::get_clipboard_text() {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    if (impl_->mime_type.rfind("text/", 0) == 0) {
        return std::string(impl_->data.begin(), impl_->data.end());
    }
    return {};
}

void ClipboardManager::set_change_callback(ChangeCallback cb) {
    std::lock_guard<std::mutex> lk(impl_->callback_mutex);
    impl_->callback = std::move(cb);
}

bool ClipboardManager::guest_set_clipboard(const std::string& mime_type,
                                           const std::vector<uint8_t>& data) {
    return set_clipboard(mime_type, data);
}

bool ClipboardManager::guest_get_clipboard(std::string* mime_type,
                                           std::vector<uint8_t>* data) {
    return get_clipboard(mime_type, data);
}

ClipboardManager::Stats ClipboardManager::get_stats() const {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    return impl_->stats;
}

}  // namespace clipboard
}  // namespace neodroid