#pragma once
// What Display says for a moment in a small message. This service may not ask Display to do anything, so it's
// on Look, and Display follows it.
#include <string>

#include "common/bus.hpp"
#include "common/clock.hpp"

namespace ox::morse {
class News {
public:
    explicit News(Service& service) : service_(service) {
        service_.look("news", [this](const json&, const Caller&) { return last_; });
    }
    // kind is "ok", "info", "warn" or "err".
    void tell(const std::string& text, const std::string& kind) {
        last_ = {{"n", ++n_}, {"text", text}, {"kind", kind}, {"time", utc_us() / 1'000'000}};
        service_.changed("news", last_);
    }

private:
    Service& service_;
    json last_;
    int n_ = 0;
};
}  // namespace ox::morse
