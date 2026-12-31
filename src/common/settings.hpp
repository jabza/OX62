#pragma once
// Following the settings. The Settings service owns them; this keeps a copy that is always up to date, so
// asking for one costs nothing. data/settings.json describes them all.
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "bus.hpp"

namespace ox {
class Settings {
public:
    explicit Settings(Bus& bus);

    // The setting's value. Before Settings has answered, and for a name it doesn't have, the value given
    // here.
    template <class T>
    T get(const std::string& name, T otherwise) const {
        const auto it = all_.find(name);
        if (it == all_.end()) return otherwise;
        try {
            return it->template get<T>();
        } catch (const json::exception&) {
            return otherwise;
        }
    }

    // fn is called with every setting whose name begins like this: once when they are first known, then on
    // each change. Several that change together are all in place before the first call.
    void on(const std::string& begins_with,
            std::function<void(const std::string& name, const json& value)> fn);

    // fn is called once, when they are first known. A service that needs them to begin its work begins here.
    void when_ready(std::function<void()> fn);

    // Asks Settings to change them: all of them, or none if one isn't allowed.
    void set(const json& values, Client::OnAnswer fn = {}) { client_.change("set", values, std::move(fn)); }

private:
    void take(const json& values);

    Client client_;
    json all_ = json::object();
    bool ready_ = false;
    // A deque, because one may be added while another of them runs, which mustn't move that.
    std::deque<std::pair<std::string, std::function<void(const std::string&, const json&)>>> followers_;
    std::vector<std::function<void()>> waiting_;
};
}  // namespace ox
