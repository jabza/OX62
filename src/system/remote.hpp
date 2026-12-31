#pragma once
// Asking the programs OX62 doesn't make itself: NetworkManager, BlueZ, RAUC and systemd. They speak D-Bus
// with types of their own, so this turns those into JSON and back.
#include <functional>
#include <list>
#include <map>
#include <string>

#include "common/bus.hpp"

namespace ox::system {
// Whether a variant is read as just its value, or as variant() makes it, so that it can be sent back.
enum class Variants { plain, typed };

// What a message holds: one value as it is, more than one as a list. Bytes become text.
json read_message(sd_bus_message* m, Variants variants = Variants::plain);
// Adds values to a message, one for each type in the signature. A variant needs its type said: see variant().
void add_to_message(sd_bus_message* m, const std::string& signature, const json& values);
inline json variant(const char* signature, json value) {
    return json::array({signature, std::move(value)});
}

struct Reply {
    bool ok = false;
    json value;
    std::string error;  // D-Bus's name for what went wrong, like "org.bluez.Error.Failed"
    std::string text;   // the other program's own words: for the journal, not for the screen
};

class Remote {
public:
    using OnReply = std::function<void(const Reply&)>;
    using OnSignal = std::function<void(const std::string& path, const json& values)>;

    Remote(Bus& bus, std::string name) : bus_(bus), name_(std::move(name)) {}
    Remote(const Remote&) = delete;
    Remote& operator=(const Remote&) = delete;

    // values holds one entry for each type in the signature. The answer comes later, on the loop.
    void call(const std::string& path, const std::string& interface, const std::string& member,
              const std::string& signature = "", const json& values = json::array(), OnReply fn = {},
              Millis limit = Millis(25'000), Variants variants = Variants::plain);
    void set(const std::string& path, const std::string& interface, const std::string& property,
             const char* signature, const json& value, OnReply fn = {});
    // Properties of one object, all at once.
    void get(const std::string& path, const std::string& interface, OnReply fn);
    void on_signal(const std::string& interface, const std::string& member, OnSignal fn);

    Bus& bus() { return bus_; }
    const std::string& name() const { return name_; }

private:
    struct Pending {
        Remote* remote;
        std::string what;
        OnReply fn;
        Variants variants = Variants::plain;
        sd_bus_slot* slot = nullptr;
        std::list<Pending>::iterator self{};
        ~Pending() { sd_bus_slot_unref(slot); }
    };
    struct Listener {
        OnSignal fn;
        sd_bus_slot* slot = nullptr;
        ~Listener() { sd_bus_slot_unref(slot); }
    };
    static int on_reply(sd_bus_message*, void*, sd_bus_error*) noexcept;

    Bus& bus_;
    std::string name_;
    std::list<Pending> pending_;
    std::list<Listener> listeners_;
};

// A copy of every object a program shows, kept up to date by it: how NetworkManager and BlueZ both work.
class Mirror {
public:
    // changed is called a moment after something is different, once for all that came together.
    Mirror(Bus& bus, const std::string& name, std::string manager_path, std::function<void()> changed);
    ~Mirror();

    bool there() const { return there_; }
    // An object's properties, or an empty object.
    const json& at(const std::string& path, const std::string& interface) const;
    std::vector<std::string> all(const std::string& interface) const;
    Remote& remote() { return remote_; }

private:
    void load();
    void tell();

    Remote remote_;
    std::string manager_path_;
    std::function<void()> changed_;
    std::map<std::string, json> objects_;
    bool there_ = false;
    Loop::Id soon_ = 0, again_ = 0;
    Bus::Watch presence_;
};
}  // namespace ox::system
