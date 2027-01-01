#include "kept.hpp"

#include <utility>

namespace ox::antenna {
namespace {
constexpr Millis later(2000), again(1000);
}

Kept::Kept(Bus& bus, std::function<void(const json&)> known)
    : loop_(bus.loop()), settings_(bus, "Settings"), known_(std::move(known)) {
    settings_.on_presence([this](bool there) {
        if (!there || !known_) return;
        settings_.look("kept", {{"name", "antenna"}}, [this](const Answer& a) {
            if (known_ && a.ok) std::exchange(known_, {})(a.value);
        });
    });
}

Kept::~Kept() {
    loop_.cancel(writing_);
}

void Kept::set(json all) {
    all_ = std::move(all);
    if (!writing_) writing_ = loop_.after(later, [this] { write(); });
}

void Kept::write() {
    writing_ = 0;
    settings_.change("keep", {{"name", "antenna"}, {"value", all_}}, [this](const Answer& a) {
        // Settings is away for a moment, and here it's all known.
        if (!a.ok && !writing_) writing_ = loop_.after(again, [this] { write(); });
    });
}
}  // namespace ox::antenna
