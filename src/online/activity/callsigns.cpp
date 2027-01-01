#include "callsigns.hpp"

#include <iterator>

#include "../hostile.hpp"

namespace ox::online::activity {
namespace {
constexpr size_t most_at_once = 100;  // Stations answers no more
constexpr size_t most_known = 20'000, most_wanted = 5'000;
}  // namespace

Callsigns::Callsigns(Bus& bus, std::function<void()> changed)
    : stations_(bus, "Stations"), changed_(std::move(changed)) {
    stations_.on_presence([this](bool there) {
        there_ = there;
        asking_ = false;
        ask();
    });
}

const Owner* Callsigns::find(const std::string& call) {
    if (const auto it = known_.find(call); it != known_.end()) return &it->second;
    if (wanted_.size() < most_wanted && wanted_.insert(call).second && !asking_) ask();
    return nullptr;
}

void Callsigns::ask() {
    if (!there_ || asking_ || wanted_.empty()) return;
    asking_ = true;
    json calls = json::array();
    for (const std::string& call : wanted_) {
        if (calls.size() == most_at_once) break;
        calls.push_back(call);
    }
    stations_.look("country_of", {{"calls", calls}}, [this, calls](const Answer& a) {
        asking_ = false;
        if (!a.ok) return;  // asked again with the next one, or when Stations is back
        if (known_.size() > most_known) known_.clear();
        // Those it doesn't answer aren't known to it either.
        for (const std::string call : calls) {
            known_.emplace(call, Owner{});
            wanted_.erase(call);
        }
        for (const json& c : a.value) {
            Owner& o = known_[text_of(c, "call", 16)];
            o = {text_of(c, "name", 60), text_of(c, "iso", 2), text_of(c, "continent", 2), {}};
            const auto lat = number_of(c, "lat"), lon = number_of(c, "lon");
            if (lat && lon && !o.country.empty()) o.middle = Position{*lat, *lon};
        }
        changed_();
        ask();
    });
}
}  // namespace ox::online::activity
