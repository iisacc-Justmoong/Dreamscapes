#pragma once
#include <deque>
#include <string>
#include <string_view>
#include <utility>

namespace dreamscapes::native {
// Stores error occurrences until their individual presentations are dismissed.
class ErrorNotificationQueue final {
public:
    // Preserve the order of nonempty messages, including repeated failures.
    void push(std::string message) { if (!message.empty()) messages_.push_back(std::move(message)); }
    // Report whether there is a pending occurrence.
    [[nodiscard]] bool empty() const noexcept { return messages_.empty(); }
    // Read the next occurrence without changing its source.
    [[nodiscard]] std::string_view current() const noexcept {
        return messages_.empty() ? std::string_view{} : std::string_view{messages_.front()};
    }
    // Advance one presentation without removing later occurrences.
    void dismiss() noexcept { if (!messages_.empty()) messages_.pop_front(); }
private:
    std::deque<std::string> messages_;
};
}
