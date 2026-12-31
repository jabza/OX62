#include "kept.hpp"

#include <utility>

namespace ox::digital {
namespace {
constexpr Millis later(2000);
constexpr Millis again(1000);
}  // namespace

Kept::Kept(Bus& bus, std::function<void()> ready)
    : loop_(bus.loop()), settings_(bus, "Settings"), ready_(std::move(ready)) {
    settings_.on_presence([this](bool there) {
        if (there) read();
    });
}

Kept::~Kept() {
    loop_.cancel(writing_);
}

void Kept::read() {
    if (!ready_) return;
    settings_.look("kept", {{"name", "digital"}}, [this](const Answer& a) {
        if (!ready_ || !a.ok) return;
        // What was set meanwhile is newer.
        json all = a.value.is_object() ? a.value : json::object();
        all.update(all_);
        all_ = std::move(all);
        std::exchange(ready_, {})();
    });
}

void Kept::set(const std::string& name, json value) {
    if (all_.contains(name) && all_[name] == value) return;
    all_[name] = std::move(value);
    if (!writing_) writing_ = loop_.after(later, [this] { write(); });
}

void Kept::set(const std::string& name, const std::string& which, json value) {
    json all = get(name, json::object());
    if (!all.is_object()) all = json::object();
    all[which] = std::move(value);
    set(name, std::move(all));
}

void Kept::write() {
    if (!writing_) return;
    loop_.cancel(std::exchange(writing_, 0));
    const auto write_later = [this] {
        if (!writing_) writing_ = loop_.after(again, [this] { write(); });
    };
    // Before it's known what was there, writing would take that away.
    if (ready_) return write_later();
    settings_.change("keep", {{"name", "digital"}, {"value", all_}}, [write_later](const Answer& a) {
        if (!a.ok) write_later();  // Settings is away for a moment, and here it's all known
    });
}
}  // namespace ox::digital
