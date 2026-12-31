#include "bus.hpp"

#include <pwd.h>
#include <systemd/sd-daemon.h>

#include <array>
#include <cstdlib>
#include <system_error>

#include "log.hpp"

namespace ox {
namespace {
int must(int r, const char* what) {
    if (r < 0) throw std::system_error(-r, std::generic_category(), what);
    return r;
}

struct DoorName {
    Door door;
    const char* interface;
    const char* member;
};
constexpr std::array<DoorName, 4> doors{{
    {Door::look, "org.ox62.Look1", "Get"},
    {Door::listen, "org.ox62.Listen1", "Do"},
    {Door::change, "org.ox62.Change1", "Do"},
    {Door::send, "org.ox62.Send1", "Do"},
}};
const DoorName& door_name(Door d) {
    return doors[static_cast<size_t>(d)];
}

constexpr const char* refused = "org.ox62.Refused";
constexpr const char* failed = "org.ox62.Failed";
constexpr uint64_t answer_limit_us = 20'000'000;

struct Message {
    sd_bus_message* m = nullptr;
    ~Message() { sd_bus_message_unref(m); }
};
struct Error {
    sd_bus_error e = SD_BUS_ERROR_NULL;
    ~Error() { sd_bus_error_free(&e); }
};

std::string user_of(sd_bus_message* m) {
    sd_bus_creds* creds = nullptr;
    uid_t uid = 0;
    std::string name;
    if (sd_bus_query_sender_creds(m, SD_BUS_CREDS_EUID, &creds) >= 0 &&
        sd_bus_creds_get_euid(creds, &uid) >= 0) {
        const passwd* p = getpwuid(uid);
        name = p ? p->pw_name : std::to_string(uid);
    }
    sd_bus_creds_unref(creds);
    return name;
}

Answer read_answer(sd_bus_message* m) {
    Answer a;
    if (sd_bus_message_is_method_error(m, nullptr)) {
        const sd_bus_error* e = sd_bus_message_get_error(m);
        if (e && e->name && std::string(e->name) == refused)
            a.error = e->message ? e->message : "";
        else
            a.error = "That part of the radio isn't answering";
        return a;
    }
    const char* text = nullptr;
    if (sd_bus_message_read(m, "s", &text) < 0) {
        a.error = "That part of the radio isn't answering";
        return a;
    }
    a.value = json::parse(text, nullptr, false);
    a.ok = !a.value.is_discarded();
    return a;
}
}  // namespace

Bus::Bus(Loop& loop) : loop_(loop) {
    if (const char* address = std::getenv("OX62_BUS")) {
        must(sd_bus_new(&bus_), "sd_bus_new");
        must(sd_bus_set_address(bus_, address), "OX62_BUS");
        must(sd_bus_set_bus_client(bus_, 1), "sd_bus_set_bus_client");
        must(sd_bus_start(bus_), "sd_bus_start");
    } else {
        must(sd_bus_open_system(&bus_), "sd_bus_open_system");
    }
    // D-Bus going away means the whole system is in trouble: stop, and let systemd start us again.
    sd_bus_set_exit_on_disconnect(bus_, 1);
    must(sd_bus_attach_event(bus_, loop_.raw(), SD_EVENT_PRIORITY_NORMAL), "sd_bus_attach_event");
}

Bus::~Bus() {
    sd_bus_flush_close_unref(bus_);
}

namespace {
struct Presence {
    std::function<void(bool)> fn;
    sd_bus_slot *match = nullptr, *ask = nullptr;
    ~Presence() {
        sd_bus_slot_unref(match);
        sd_bus_slot_unref(ask);
    }
};
void tell(void* data, bool there) {
    const auto fn = static_cast<Presence*>(data)->fn;  // a copy, because fn may drop the watch it belongs to
    fn(there);
}
}  // namespace

Bus::Watch Bus::on_presence(const std::string& name, std::function<void(bool)> fn) {
    auto keep = std::make_shared<Presence>();
    keep->fn = std::move(fn);
    const std::string match =
        "type='signal',sender='org.freedesktop.DBus',member='NameOwnerChanged',arg0='" + name + "'";
    must(sd_bus_add_match(
             bus_, &keep->match, match.c_str(),
             [](sd_bus_message* m, void* data, sd_bus_error*) noexcept {
                 const char *who, *before, *now;
                 if (sd_bus_message_read(m, "sss", &who, &before, &now) >= 0) tell(data, *now != 0);
                 return 0;
             },
             keep.get()),
         "on_presence");
    must(sd_bus_call_method_async(
             bus_, &keep->ask, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
             "NameHasOwner",
             [](sd_bus_message* m, void* data, sd_bus_error*) noexcept {
                 int there = 0;
                 if (sd_bus_message_is_method_error(m, nullptr) || sd_bus_message_read(m, "b", &there) < 0)
                     return 0;
                 tell(data, there);
                 return 0;
             },
             keep.get(), "s", name.c_str()),
         "NameHasOwner");
    return keep;
}

// ---- Service

Service::Service(Bus& bus, std::string name)
    : bus_(bus), name_(std::move(name)), path_("/org/ox62/" + name_) {
    static const sd_bus_vtable look_table[] = {
        SD_BUS_VTABLE_START(0),
        SD_BUS_METHOD("Get", "ss", "s", on_call, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_SIGNAL("Changed", "ss", 0),
        SD_BUS_VTABLE_END,
    };
    static const sd_bus_vtable do_table[] = {
        SD_BUS_VTABLE_START(0),
        SD_BUS_METHOD("Do", "ss", "s", on_call, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_VTABLE_END,
    };
    for (const auto& d : doors)
        must(sd_bus_add_object_vtable(bus_.raw(), nullptr, path_.c_str(), d.interface,
                                      d.door == Door::look ? look_table : do_table, this),
             "sd_bus_add_object_vtable");
}

Service::~Service() = default;

void Service::add(Door door, const std::string& what, Handler fn) {
    if (!handlers_.emplace(std::pair{door, what}, std::move(fn)).second)
        throw std::logic_error(name_ + " already has " + what);
}

int Service::on_call(sd_bus_message* m, void* data, sd_bus_error* error) noexcept {
    auto* self = static_cast<Service*>(data);
    const char *what, *text;
    if (int r = sd_bus_message_read(m, "ss", &what, &text); r < 0) return r;
    // D-Bus lets a call leave out which door it wants. We don't, because the door is what decides who may.
    const char* interface = sd_bus_message_get_interface(m);
    auto it = self->handlers_.end();
    Door door = Door::look;
    for (const auto& d : doors)
        if (interface && std::string(interface) == d.interface)
            it = self->handlers_.find({door = d.door, what});
    if (it == self->handlers_.end())
        return sd_bus_error_setf(error, SD_BUS_ERROR_UNKNOWN_METHOD, "%s has no %s", self->name_.c_str(),
                                 what);
    try {
        Caller caller{sd_bus_message_get_sender(m), door == Door::send ? user_of(m) : ""};
        const json args = *text ? json::parse(text) : json::object();
        const json value = it->second(args, caller);
        return sd_bus_reply_method_return(m, "s",
                                          value.dump(-1, ' ', false, json::error_handler_t::replace).c_str());
    } catch (const Refused& e) {
        return sd_bus_error_set(error, refused, e.what());
    } catch (const json::exception& e) {
        return sd_bus_error_setf(error, SD_BUS_ERROR_INVALID_ARGS, "%s: %s", what, e.what());
    } catch (const std::exception& e) {
        log_error(self->name_ + " " + what + ": " + e.what());
        return sd_bus_error_set(error, failed, e.what());
    }
}

void Service::changed(const std::string& what, const json& value) {
    sd_bus_emit_signal(bus_.raw(), path_.c_str(), "org.ox62.Look1", "Changed", "ss", what.c_str(),
                       value.dump(-1, ' ', false, json::error_handler_t::replace).c_str());
}

void Service::start() {
    must(sd_bus_request_name(bus_.raw(), ("org.ox62." + name_).c_str(), 0), "sd_bus_request_name");
    sd_notify(0, "READY=1");
}

Bus::Watch Service::when_gone(const Caller& caller, std::function<void()> fn) {
    return bus_.on_presence(caller.name, [fn = std::move(fn)](bool there) {
        if (!there) fn();
    });
}

// ---- Client

struct Client::Pending {
    Client* client;
    std::string what;
    OnAnswer fn;
    sd_bus_slot* slot = nullptr;
    ~Pending() { sd_bus_slot_unref(slot); }
};

Client::Client(Bus& bus, std::string service) : bus_(bus), name_(std::move(service)) {}

Client::~Client() {
    sd_bus_slot_unref(changed_slot_);
}

void Client::call(Door door, const std::string& what, const json& args, OnAnswer fn) {
    auto p = std::make_unique<Pending>();
    p->client = this;
    p->what = what;
    p->fn = std::move(fn);
    const auto& d = door_name(door);
    Message m;
    must(sd_bus_message_new_method_call(bus_.raw(), &m.m, ("org.ox62." + name_).c_str(),
                                        ("/org/ox62/" + name_).c_str(), d.interface, d.member),
         "sd_bus_message_new_method_call");
    must(sd_bus_message_append(m.m, "ss", what.c_str(), args.dump().c_str()), "sd_bus_message_append");
    must(sd_bus_call_async(bus_.raw(), &p->slot, m.m, on_answer, p.get(), answer_limit_us),
         "sd_bus_call_async");
    auto* key = p.get();
    pending_[key] = std::move(p);
}

int Client::on_answer(sd_bus_message* m, void* data, sd_bus_error*) noexcept {
    auto* key = static_cast<Pending*>(data);
    Client* self = key->client;
    const auto p = std::move(self->pending_.at(key));
    self->pending_.erase(key);
    const Answer a = read_answer(m);
    if (!a.ok) log_warning(self->name_ + " " + p->what + ": " + a.error);
    if (p->fn) p->fn(a);
    return 0;
}

Answer Client::wait(Door door, const std::string& what, const json& args, Millis limit) {
    const auto& d = door_name(door);
    Message m, reply;
    Error error;
    must(sd_bus_message_new_method_call(bus_.raw(), &m.m, ("org.ox62." + name_).c_str(),
                                        ("/org/ox62/" + name_).c_str(), d.interface, d.member),
         "sd_bus_message_new_method_call");
    must(sd_bus_message_append(m.m, "ss", what.c_str(), args.dump().c_str()), "sd_bus_message_append");
    const int r =
        sd_bus_call(bus_.raw(), m.m, static_cast<uint64_t>(limit.count()) * 1000, &error.e, &reply.m);
    if (r < 0) {
        Answer a;
        a.error = error.e.message ? error.e.message : "No answer";
        return a;
    }
    return read_answer(reply.m);
}

void Client::follow(const std::string& what, std::function<void(const json&)> fn) {
    const bool first = !followers_.count(what);
    followers_.emplace(what, std::move(fn));
    if (!changed_slot_) {
        const std::string match = "type='signal',sender='org.ox62." + name_ + "',path='/org/ox62/" + name_ +
                                  "',interface='org.ox62.Look1',member='Changed'";
        must(sd_bus_add_match(bus_.raw(), &changed_slot_, match.c_str(), on_changed, this), "follow");
    }
    if (first)
        on_presence([this, what](bool there) {
            if (there) ask(what);
        });
    else
        ask(what);
}

void Client::ask(const std::string& what) {
    look(what, json::object(), [this, what](const Answer& a) {
        if (!a.ok) return;
        const auto [from, to] = followers_.equal_range(what);
        for (auto it = from; it != to; ++it) it->second(a.value);
    });
}

int Client::on_changed(sd_bus_message* m, void* data, sd_bus_error*) noexcept {
    auto* self = static_cast<Client*>(data);
    const char *what, *text;
    if (sd_bus_message_read(m, "ss", &what, &text) < 0) return 0;
    const auto [from, to] = self->followers_.equal_range(what);
    if (from == to) return 0;
    const json value = json::parse(text, nullptr, false);
    if (value.is_discarded()) return 0;
    if (value.is_null()) {
        self->ask(what);
        return 0;
    }
    for (auto it = from; it != to; ++it) it->second(value);
    return 0;
}
}  // namespace ox
