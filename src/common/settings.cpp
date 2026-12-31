#include "settings.hpp"

namespace ox {
Settings::Settings(Bus& bus) : client_(bus, "Settings") {
    client_.follow("settings", [this](const json& values) { take(values); });
}

void Settings::take(const json& values) {
    std::vector<std::string> changed;
    for (const auto& [name, value] : values.items()) {
        const auto it = all_.find(name);
        if (it != all_.end() && *it == value) continue;  // the whole list comes again when Settings restarts
        all_[name] = value;
        changed.push_back(name);
    }
    const size_t before = followers_.size();  // on() tells those that come while we are here
    if (!ready_) {
        ready_ = true;
        for (const auto& fn : std::exchange(waiting_, {})) fn();
    }
    for (const auto& name : changed)
        for (size_t i = 0; i < before; ++i)
            if (name.starts_with(followers_[i].first)) followers_[i].second(name, all_[name]);
}

void Settings::on(const std::string& begins_with, std::function<void(const std::string&, const json&)> fn) {
    if (ready_) {
        const json now = all_;  // fn may change them
        for (const auto& [name, value] : now.items())
            if (name.starts_with(begins_with)) fn(name, value);
    }
    followers_.emplace_back(begins_with, std::move(fn));
}

void Settings::when_ready(std::function<void()> fn) {
    if (ready_)
        fn();
    else
        waiting_.push_back(std::move(fn));
}
}  // namespace ox
