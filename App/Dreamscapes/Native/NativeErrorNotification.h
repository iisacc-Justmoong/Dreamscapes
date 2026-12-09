#pragma once
#include "ErrorNotificationQueue.h"
#include <iiGUI>
#include <iiSDKCore>
#include <LVUI/Popover.h>
#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace dreamscapes::native {
// Bridges a window-scoped error queue to one retained LVUI popup.
class NativeErrorNotification final {
public:
    // The width comes from the notification design and is shared with the LVUI view.
    const double width = 360;
    ii::core::Observable<std::string> message{""};
    // Record an occurrence independently of the originating view's error state.
    void report(std::string error) { queue_.push(std::move(error)); present(false); }
    // Attach after the generated popup has been published into its content host.
    void attach(ii::gui::Widget popup) { popup_ = std::move(popup); present(false); }
    // Reposition the active popup when the containing window changes size.
    void resize(double widthValue) { viewport_width_ = widthValue; present(true); }
    // Remove the current presentation, then show the next occurrence if present.
    void dismiss() {
        if (popup_) (void)popup_->close_popup();
        queue_.dismiss();
        if (queue_.empty()) (void)message.set("");
        else present(false);
    }
    // Allow tests and hosts to inspect pending presentation state.
    [[nodiscard]] bool empty() const noexcept { return queue_.empty(); }
    // Inspect the pending message without requiring a mounted window.
    [[nodiscard]] std::string current() const { return std::string(queue_.current()); }
private:
    // The popup can be attached later than the first report; the queue remains intact.
    void present(bool reposition) {
        if (!popup_ || queue_.empty() || viewport_width_ <= 0) return;
        (void)message.set(std::string(queue_.current()));
        const auto state = popup_->snapshot();
        if (!state || (state->opened && !reposition)) return;
        const double margin = lvui::PopoverConfiguration{}.margins;
        (void)popup_->open_at(std::max(0.0, viewport_width_ - width - margin), margin);
    }
    ErrorNotificationQueue queue_;
    std::optional<ii::gui::Widget> popup_;
    double viewport_width_ = 0;
};
}

// Provides the generated LVUI view only its notification-specific state and action.
class NativeErrorNotificationBackend final {
public:
    explicit NativeErrorNotificationBackend(std::shared_ptr<dreamscapes::native::NativeErrorNotification> value)
        : model(std::move(value)), message(model->message), width(model->width) {}
    // Dismiss the currently visible occurrence.
    void dismiss() { model->dismiss(); }
    std::shared_ptr<dreamscapes::native::NativeErrorNotification> model;
    ii::core::Observable<std::string>& message;
    double width;
};
