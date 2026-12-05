// NeoDroid Clipboard Synchronization
#ifndef NEODROID_CLIPBOARD_H
#define NEODROID_CLIPBOARD_H

#include <string>
#include <string_view>
#include <functional>
#include <vector>
#include <mutex>
#include <chrono>
#include <cstdint>

namespace neodroid {
namespace clipboard {

enum class ClipboardFormat : uint32_t {
    TEXT = 1,
    UTF8_TEXT = 2,
    HTML = 3,
    RTF = 4,
    IMAGE_PNG = 5,
    IMAGE_JPEG = 6,
    FILE_LIST = 7,
    CUSTOM = 0x80000000
};

struct ClipboardData {
    uint64_t sequence_id{0};
    uint64_t timestamp_us{0};
    uint32_t format_count{0};
    std::vector<uint32_t> formats;
    std::vector<std::vector<uint8_t>> data;  // Per-format data
};

class ClipboardManager {
public:
    using Callback = std::function<void(const std::string&, const std::vector<uint8_t>&)>;
    
    struct Config {
        size_t max_clipboard_size{10 * 1024 * 1024};  // 10MB default
        std::chrono::milliseconds sync_interval{100};  // Poll interval
        bool enable_host_to_guest{true};
        bool enable_guest_to_host{true};
        std::string host_clipboard_path;  // e.g., /tmp/neodroid_clipboard
    };

    ClipboardManager();
    explicit ClipboardManager(const Config& config);
    ~ClipboardManager();

    // Start/stop clipboard monitoring
    bool start();
    void stop();

    // Set data to clipboard (host -> guest)
    bool set_clipboard(const std::string& mime_type, const std::vector<uint8_t>& data);
    bool set_clipboard_text(const std::string& text);
    
    // Get current clipboard content
    bool get_clipboard(std::string* mime_type, std::vector<uint8_t>* data);
    std::string get_clipboard_text();

    // Register callback for clipboard changes
    using ChangeCallback = std::function<void(const std::string&, const std::vector<uint8_t>&)>;
    void set_change_callback(ChangeCallback cb);

    // Guest-side clipboard operations (called from guest)
    bool guest_set_clipboard(const std::string& mime_type, const std::vector<uint8_t>& data);
    bool guest_get_clipboard(std::string* mime_type, std::vector<uint8_t>* data);

    // Statistics
    struct Stats {
        uint64_t host_to_guest_syncs{0};
        uint64_t guest_to_host_syncs{0};
        uint64_t bytes_synced{0};
        uint64_t conflicts_resolved{0};
    };
    Stats get_stats() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace clipboard
}  // namespace neodroid

#endif  // NEODROID_CLIPBOARD_H