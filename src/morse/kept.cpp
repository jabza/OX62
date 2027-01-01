#include "kept.hpp"

#include <utility>

namespace ox::morse {
namespace {
constexpr Millis together(50), again(1000);
}

Kept::Kept(Bus& bus, std::function<void()> ready)
    : loop_(bus.loop()), settings_(bus, "Settings"), ready_(std::move(ready)) {
    settings_.on_presence([this](bool there) {
        if (there) read();
    });
}

void Kept::read() {
    if (!ready_) return;
    settings_.look("kept", {{"name", "morse"}}, [this](const Answer& a) {
        if (!ready_ || !a.ok) return;
        if (a.value.is_object()) all_ = a.value;
        std::exchange(ready_, {})();
    });
}

void Kept::set(const std::string& name, json value) {
    if (get(name) == value) return;
    all_[name] = std::move(value);
    write_in(together);
}

void Kept::write_in(Millis time) {
    if (!writing_) writing_ = loop_.after(time, [this] { write(); });
}

void Kept::write() {
    writing_ = 0;
    settings_.change("keep", {{"name", "morse"}, {"value", all_}}, [this](const Answer& a) {
        if (!a.ok) write_in(again);  // Settings is away for a moment
    });
}
}  // namespace ox::morse
