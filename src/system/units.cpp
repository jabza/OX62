#include "units.hpp"

#include "common/log.hpp"

namespace ox::system {
namespace {
constexpr const char* path = "/org/freedesktop/systemd1";
constexpr const char* interface = "org.freedesktop.systemd1.Manager";
}  // namespace

void Units::job(const std::string& what, const std::string& unit, Done done) {
    if (!listening_) {
        listening_ = true;
        // systemd only says when a job is done to those who asked for that.
        systemd_.call(path, interface, "Subscribe");
        systemd_.on_signal(interface, "JobRemoved", [this](const std::string&, const json& v) {
            const auto it = waiting_.find(v.at(1));
            if (it == waiting_.end()) return;
            const Done fn = std::move(it->second);
            waiting_.erase(it);
            if (fn) fn(v.at(3) == "done");
        });
    }
    systemd_.call(path, interface, what, "ss", {unit, "replace"}, [this, done](const Reply& r) {
        if (r.ok)
            waiting_[r.value] = done;
        else if (done)
            done(false);
    });
}

void Units::go_down(const std::string& target, const std::string& at_once) {
    const auto now = [this, at_once] {
        log_error("systemd doesn't stop everything, so it all ends at once");
        systemd_.call(path, interface, at_once);
    };
    Loop& loop = systemd_.bus().loop();
    loop.cancel(still_there_);
    still_there_ = loop.after(patience_, now);
    // Nobody can take it back: something that starts meanwhile would keep the radio on.
    systemd_.call(path, interface, "StartUnit", "ss", {target, "replace-irreversibly"},
                  [now](const Reply& r) {
                      if (!r.ok) now();
                  });
}
}  // namespace ox::system
