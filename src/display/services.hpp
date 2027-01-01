#pragma once
// How Display asks the services and knows what they say. Nothing here waits: a screen shows what it knows
// until an answer comes, and a service that isn't there yet or has restarted is asked again by itself.
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "common/bus.hpp"
#include "common/settings.hpp"
#include "keys.hpp"

namespace ox {
// The value of a field, or the one given here when it isn't there or is something else than expected. What
// comes from another program is never trusted to be complete.
template <class T>
T field(const json& from, const char* key, T otherwise) {
    if (!from.is_object()) return otherwise;
    const auto it = from.find(key);
    if (it == from.end() || it->is_null()) return otherwise;
    try {
        if constexpr (std::is_integral_v<T> && !std::is_same_v<T, bool>) {
            const auto number = it->get<double>();
            using Limits = std::numeric_limits<T>;
            if (!(number > double(Limits::min()) && number < double(Limits::max()))) return otherwise;
        }
        return it->get<T>();
    } catch (const json::exception&) {
        return otherwise;
    }
}
inline std::string field(const json& from, const char* key, const char* otherwise) {
    return field(from, key, std::string(otherwise));
}
const json& field(const json& from, const char* key);  // an object or a list in it, or null

class Services {
public:
    explicit Services(Bus& bus);

    // Requests. A service that says no has a sentence for it, and that is shown as it is. done is called when
    // it said yes, and not_done when it said no or can't say anything.
    using Done = std::function<void(const json& answer)>;
    void listen(const std::string& service, const std::string& action, const json& args = json::object(),
                Done done = {}, std::function<void()> not_done = {});
    void change(const std::string& service, const std::string& action, json args = json::object(),
                Done done = {});
    // Anything that can end in sending needs the press that began it. One that may not send gets no further.
    void send(const Press& press, const std::string& service, const std::string& action,
              json args = json::object(), Done done = {}, std::function<void()> not_done = {});
    // One question, with one answer: null when there is none. What a screen shows is better a Look, below.
    void look(const std::string& service, const std::string& what, const json& args, Done done);
    // Ending it needs nothing. action is one of "stop", "hold", "morse_stop" and "message_stop".
    void end(const std::string& service, const std::string& action, const json& args = json::object(),
             std::function<void()> not_done = {});

    // Settings by name, as in data/settings.json. One that was just changed here has its new value at once,
    // so that a knob goes on from there without waiting for the answer.
    template <class T>
    T setting(const std::string& name, T otherwise) const {
        const auto it = wished_.find(name);
        if (it == wished_.end()) return settings.get(name, otherwise);
        try {
            return it->second.value.template get<T>();
        } catch (const json::exception&) {
            return otherwise;
        }
    }
    std::string setting(const std::string& name, const char* otherwise) const {
        return setting(name, std::string(otherwise));
    }
    void set(const std::string& name, const json& value);
    void set(const json& values);  // several by name: all of them are changed, or none

    // While one of these is there, whatever is asked at a Change door is for somebody on the web page, and so
    // is what follows from the answers. The service that is asked hears it as `user`, and says no to what may
    // only be changed at the radio.
    class ForPage {
    public:
        explicit ForPage(Services& s, bool page = true)
            : services_(s), before_(std::exchange(s.for_page_, page)) {}
        ~ForPage() { services_.for_page_ = before_; }
        ForPage(const ForPage&) = delete;
        ForPage& operator=(const ForPage&) = delete;

    private:
        Services& services_;
        const bool before_;
    };

    std::function<void(const std::string& sentence)> refused;
    std::function<void()> settings_changed;
    int waiting() const { return *waiting_; }  // for tests: answers that haven't come yet

    Bus& bus;
    Settings settings;

private:
    Client& client(const std::string& service);
    Client::OnAnswer answer(Done done, bool quiet = false, std::function<void()> not_done = {});
    struct Wished {
        json value;
        uint64_t number;
        bool answered;
    };
    std::map<std::string, Wished> wished_;
    uint64_t wishes_ = 0;
    std::map<std::string, std::unique_ptr<Client>> clients_;
    std::shared_ptr<int> waiting_ = std::make_shared<int>(0);
    bool for_page_ = false;
};

// What a service says about something, always the newest. Make it a member of the screen that needs it.
class Look {
public:
    // changed is called each time there is something new. args are for a question, like {"band": "20m"}.
    Look(Services& services, const std::string& service, std::string what, std::function<void()> changed,
         json args = nullptr);
    Look(const Look&) = delete;
    Look& operator=(const Look&) = delete;
    void ask(json args);  // another question; the old answer stays until the new one comes
    void again();         // the same one, for what the service doesn't tell by itself

    bool known() const { return known_; }  // it has answered since it last started
    const json& operator*() const { return value_; }
    const json& operator[](const char* key) const { return field(value_, key); }
    template <class T>
    auto get(const char* key, T otherwise) const {
        return field(value_, key, otherwise);
    }
    // For one that answers with a list. Anything else has no rows, and a row that isn't there is null.
    int rows() const { return value_.is_array() ? int(value_.size()) : 0; }
    const json& row(int i) const;

private:
    const std::string what_;
    json args_, value_;
    bool known_ = false;
    Client client_;
};
}  // namespace ox
