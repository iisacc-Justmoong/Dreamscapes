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
    ii::core::Observable<std::string> message{""},title{"Error"},actionLabel{""};
    ii::core::Observable<bool> hasAction{false};
    // Record an occurrence independently of the originating view's error state.
    void report(std::string error,std::string label={},std::function<void()> action={},std::string heading="Error",
                NotificationTopic topic=NotificationTopic::general) {
        queue_.push(std::move(error),std::move(label),std::move(action),std::move(heading),topic);present(false);
    }
    // Attach after the generated popup has been published into its content host.
    void attach(ii::gui::Widget popup) { popup_ = std::move(popup); present(false); }
    // Reposition the active popup when the containing window changes size.
    void resize(double widthValue) { viewport_width_ = widthValue; present(true); }
    // Remove the current presentation, then show the next occurrence if present.
    void dismiss() {
        if (popup_) (void)popup_->close_popup();
        queue_.dismiss();
        present(false);
    }
    // Dismiss before invoking the copied action so reentrant navigation cannot
    // consume a subsequent notification or retain the previous view.
    void activate() {auto action=queue_.action();if (!action) return;dismiss();action();}
    // Remove only notices for a condition that has recovered, then present
    // the next queued occurrence without consuming unrelated errors.
    void discard(NotificationTopic topic) {
        if (topic==NotificationTopic::general) return;
        const bool current=queue_.currentIs(topic);
        if (current && popup_) (void)popup_->close_popup();
        queue_.discard(topic);
        if (current) present(false);
    }
    // Allow tests and hosts to inspect pending presentation state.
    [[nodiscard]] bool empty() const noexcept { return queue_.empty(); }
    // Inspect the complete visible notice without requiring a mounted window.
    [[nodiscard]] std::string current() const {
        const auto heading=queue_.title();
        const auto body=std::string(queue_.current());
        return heading.empty() || heading=="Error"?body:std::string(heading)+". "+body;
    }
private:
    // The popup can be attached later than the first report; the queue remains intact.
    void present(bool reposition) {
        (void)message.set(std::string(queue_.current()));
        (void)title.set(std::string(queue_.title()));
        (void)actionLabel.set(std::string(queue_.actionLabel()));
        (void)hasAction.set(!queue_.actionLabel().empty());
        if (!popup_ || queue_.empty() || viewport_width_ <= 0) return;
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
        : model(std::move(value)), message(model->message),title(model->title),actionLabel(model->actionLabel),hasAction(model->hasAction),width(model->width) {}
    // Dismiss the currently visible occurrence.
    void dismiss() { model->dismiss(); }
    void activate() { model->activate(); }
    std::shared_ptr<dreamscapes::native::NativeErrorNotification> model;
    ii::core::Observable<std::string>& message,&title,&actionLabel;
    ii::core::Observable<bool>& hasAction;
    double width;
};
