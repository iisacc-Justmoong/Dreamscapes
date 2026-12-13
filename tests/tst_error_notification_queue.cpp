#include "Dreamscapes/Native/ErrorNotificationQueue.h"
#include <cstdlib>

static void require(bool value) { if (!value) std::abort(); }

int main() {
    dreamscapes::native::ErrorNotificationQueue queue;
    queue.push("");
    require(queue.empty());
    queue.push("first failure");
    queue.push("second failure");
    queue.push("second failure");
    require(queue.current() == "first failure");
    queue.dismiss();
    require(queue.current() == "second failure");
    queue.dismiss();
    require(queue.current() == "second failure");
    queue.dismiss();
    require(queue.empty());
    int actions=0;
    queue.push("view only","Open account",[&] {++actions;},"View-only mode");
    queue.push("another error");
    require(queue.title()=="View-only mode" && queue.actionLabel()=="Open account");
    auto action=queue.action();
    queue.dismiss();
    action();
    require(actions==1 && queue.current()=="another error" && queue.title()=="Error" && queue.actionLabel().empty());
    queue.dismiss();
    using dreamscapes::native::NotificationTopic;
    queue.push("old restriction",{}, {},"View-only",NotificationTopic::licenseRestriction);
    queue.push("unrelated");
    queue.push("new restriction",{}, {},"View-only",NotificationTopic::licenseRestriction);
    queue.discard(NotificationTopic::licenseRestriction);
    require(queue.current()=="unrelated");
    queue.discard(NotificationTopic::general);
    require(queue.current()=="unrelated");
    queue.dismiss();
    queue.dismiss();
    require(queue.empty());
}
