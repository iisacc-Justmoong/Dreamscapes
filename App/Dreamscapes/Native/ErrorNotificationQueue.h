#pragma once
#include <deque>
#include <functional>
#include <string>
#include <string_view>
#include <utility>

namespace dreamscapes::native {
// Topic identifies a replaceable condition; ordinary errors remain independent.
enum class NotificationTopic { general, licenseRestriction };
// Stores error occurrences until their individual presentations are dismissed.
class ErrorNotificationQueue final {
public:
    // Preserve the order of nonempty messages, including repeated failures.
    void push(std::string message,std::string actionLabel={},std::function<void()> action={},std::string title="Error",
              NotificationTopic topic=NotificationTopic::general) {
        if (!message.empty()) messages_.push_back({std::move(message),std::move(actionLabel),std::move(action),std::move(title),topic});
    }
    // Report whether there is a pending occurrence.
    [[nodiscard]] bool empty() const noexcept { return messages_.empty(); }
    // Read the next occurrence without changing its source.
    [[nodiscard]] std::string_view current() const noexcept {
        return messages_.empty() ? std::string_view{} : std::string_view{messages_.front().message};
    }
    [[nodiscard]] std::string_view title() const noexcept {return messages_.empty()?std::string_view{}:messages_.front().title;}
    [[nodiscard]] std::string_view actionLabel() const noexcept {
        return messages_.empty() || !messages_.front().action?std::string_view{}:messages_.front().actionLabel;
    }
    // Copy before dismissing: the callback may navigate and retire the source.
    [[nodiscard]] std::function<void()> action() const {return messages_.empty()?std::function<void()>{}:messages_.front().action;}
    [[nodiscard]] bool currentIs(NotificationTopic topic) const noexcept {return !messages_.empty() && messages_.front().topic==topic;}
    // The caller owns condition transitions. Never clear unrelated errors.
    void discard(NotificationTopic topic) {
        if (topic==NotificationTopic::general) return;
        std::erase_if(messages_,[topic](const auto &item) {return item.topic==topic;});
    }
    // Advance one presentation without removing later occurrences.
    void dismiss() noexcept { if (!messages_.empty()) messages_.pop_front(); }
private:
    struct Occurrence {std::string message,actionLabel;std::function<void()> action;std::string title;NotificationTopic topic;};
    std::deque<Occurrence> messages_;
};
}
