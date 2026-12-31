#include "remote.hpp"

#include <memory>
#include <stdexcept>
#include <system_error>

#include "common/log.hpp"

namespace ox::system {
namespace {
int must(int r, const char* what) {
    if (r < 0) throw std::system_error(-r, std::generic_category(), what);
    return r;
}

// The length of the first whole type in a signature: "a{sv}s" begins with one of 5 letters.
size_t first_type(const char* s) {
    if (*s == 'a') return 1 + first_type(s + 1);
    if (*s != '(' && *s != '{') return 1;
    size_t n = 1;
    while (s[n] != ')' && s[n] != '}') {
        if (!s[n]) throw std::invalid_argument("a signature that doesn't end");
        n += first_type(s + n);
    }
    return n + 1;
}

json read_one(sd_bus_message* m, char type, const char* inside, Variants variants);

json read_all(sd_bus_message* m, Variants variants) {
    json out = json::array();
    char type;
    const char* inside;
    while (must(sd_bus_message_peek_type(m, &type, &inside), "read") > 0)
        out.push_back(read_one(m, type, inside, variants));
    return out;
}

template <class T>
T take(sd_bus_message* m, char type) {
    T value{};
    must(sd_bus_message_read_basic(m, type, &value), "read");
    return value;
}

json read_array(sd_bus_message* m, const char* inside, Variants variants) {
    if (*inside == 'y') {
        const void* data;
        size_t size;
        must(sd_bus_message_read_array(m, 'y', &data, &size), "read");
        return std::string(static_cast<const char*>(data), size);
    }
    must(sd_bus_message_enter_container(m, 'a', inside), "read");
    json out = read_all(m, variants);
    must(sd_bus_message_exit_container(m), "read");
    if (*inside != '{') return out;
    json object = json::object();
    for (auto& entry : out)
        object[entry[0].is_string() ? entry[0].get<std::string>() : entry[0].dump()] = std::move(entry[1]);
    return object;
}

json read_one(sd_bus_message* m, char type, const char* inside, Variants variants) {
    switch (type) {
        case 'y':
            return take<uint8_t>(m, type);
        case 'b':
            return take<int>(m, type) != 0;
        case 'n':
            return take<int16_t>(m, type);
        case 'q':
            return take<uint16_t>(m, type);
        case 'i':
            return take<int32_t>(m, type);
        case 'u':
            return take<uint32_t>(m, type);
        case 'x':
            return take<int64_t>(m, type);
        case 't':
            return take<uint64_t>(m, type);
        case 'd':
            return take<double>(m, type);
        case 's':
        case 'o':
        case 'g':
            return take<const char*>(m, type);
        case 'a':
            return read_array(m, inside, variants);
        case 'h':
            must(sd_bus_message_skip(m, "h"), "read");
            return nullptr;
        default:
            break;
    }
    // A structure, one entry of a dictionary, or a variant.
    const std::string signature = inside;
    must(sd_bus_message_enter_container(m, type, inside), "read");
    json out = read_all(m, variants);
    must(sd_bus_message_exit_container(m), "read");
    if (type != 'v') return out;
    return variants == Variants::typed ? variant(signature.c_str(), out.at(0)) : out.at(0);
}

template <class T>
void put(sd_bus_message* m, char type, const json& value) {
    const T number = value.get<T>();
    must(sd_bus_message_append_basic(m, type, &number), "append");
}

void add_one(sd_bus_message* m, const std::string& type, const json& value);

void add_array(sd_bus_message* m, const std::string& inside, const json& value) {
    if (inside == "y") {
        const auto& bytes = value.get_ref<const std::string&>();
        must(sd_bus_message_append_array(m, 'y', bytes.data(), bytes.size()), "append");
        return;
    }
    must(sd_bus_message_open_container(m, 'a', inside.c_str()), "append");
    if (inside[0] == '{') {
        const std::string types = inside.substr(1, inside.size() - 2);
        for (const auto& [key, item] : value.items()) {
            must(sd_bus_message_open_container(m, 'e', types.c_str()), "append");
            add_to_message(m, types, json::array({key, item}));
            must(sd_bus_message_close_container(m), "append");
        }
    } else {
        for (const auto& item : value) add_one(m, inside, item);
    }
    must(sd_bus_message_close_container(m), "append");
}

void add_one(sd_bus_message* m, const std::string& type, const json& value) {
    switch (type[0]) {
        case 'y':
            return put<uint8_t>(m, 'y', value);
        case 'n':
            return put<int16_t>(m, 'n', value);
        case 'q':
            return put<uint16_t>(m, 'q', value);
        case 'i':
            return put<int32_t>(m, 'i', value);
        case 'u':
            return put<uint32_t>(m, 'u', value);
        case 'x':
            return put<int64_t>(m, 'x', value);
        case 't':
            return put<uint64_t>(m, 't', value);
        case 'd':
            return put<double>(m, 'd', value);
        case 'a':
            return add_array(m, type.substr(1), value);
        case 'b': {
            const int on = value.get<bool>();
            must(sd_bus_message_append_basic(m, 'b', &on), "append");
            return;
        }
        case 's':
        case 'o':
        case 'g':
            must(sd_bus_message_append_basic(m, type[0], value.get_ref<const std::string&>().c_str()),
                 "append");
            return;
        case 'v': {
            const auto inside = value.at(0).get<std::string>();
            must(sd_bus_message_open_container(m, 'v', inside.c_str()), "append");
            add_one(m, inside, value.at(1));
            must(sd_bus_message_close_container(m), "append");
            return;
        }
        case '(': {
            const std::string inside = type.substr(1, type.size() - 2);
            must(sd_bus_message_open_container(m, 'r', inside.c_str()), "append");
            add_to_message(m, inside, value);
            must(sd_bus_message_close_container(m), "append");
            return;
        }
        default:
            throw std::invalid_argument("can't send " + type);
    }
}
}  // namespace

json read_message(sd_bus_message* m, Variants variants) {
    json all = read_all(m, variants);
    if (all.empty()) return nullptr;
    return all.size() == 1 ? json(std::move(all[0])) : all;
}

void add_to_message(sd_bus_message* m, const std::string& signature, const json& values) {
    size_t at = 0;
    for (const auto& value : values) {
        const size_t n = first_type(signature.c_str() + at);
        add_one(m, signature.substr(at, n), value);
        at += n;
    }
    if (at != signature.size()) throw std::invalid_argument("not enough values for " + signature);
}

// ---- Remote

void Remote::call(const std::string& path, const std::string& interface, const std::string& member,
                  const std::string& signature, const json& values, OnReply fn, Millis limit,
                  Variants variants) {
    sd_bus_message* raw = nullptr;
    must(sd_bus_message_new_method_call(bus_.raw(), &raw, name_.c_str(), path.c_str(), interface.c_str(),
                                        member.c_str()),
         "new_method_call");
    const std::unique_ptr<sd_bus_message, decltype(&sd_bus_message_unref)> m(raw, sd_bus_message_unref);
    add_to_message(raw, signature, values);
    auto& p = pending_.emplace_back();
    p.remote = this;
    p.what = name_ + " " + member;
    p.fn = std::move(fn);
    p.variants = variants;
    p.self = std::prev(pending_.end());
    must(sd_bus_call_async(bus_.raw(), &p.slot, raw, on_reply, &p,
                           static_cast<uint64_t>(limit.count()) * 1000),
         "call_async");
}

int Remote::on_reply(sd_bus_message* m, void* data, sd_bus_error*) noexcept {
    auto* p = static_cast<Pending*>(data);
    Reply reply;
    const std::string what = p->what;
    if (sd_bus_message_is_method_error(m, nullptr)) {
        const sd_bus_error* e = sd_bus_message_get_error(m);
        reply.error = e && e->name ? e->name : "";
        reply.text = e && e->message ? e->message : "";
        log_warning(what + ": " + reply.text);
    }
    const auto fn = std::move(p->fn);
    const Variants variants = p->variants;
    p->remote->pending_.erase(p->self);
    // Another program may answer something we don't understand. That mustn't end this one.
    try {
        reply.ok = reply.error.empty();
        if (reply.ok) reply.value = read_message(m, variants);
        if (fn) fn(reply);
    } catch (const std::exception& e) {
        log_error(what + ": " + e.what());
    }
    return 0;
}

void Remote::set(const std::string& path, const std::string& interface, const std::string& property,
                 const char* signature, const json& value, OnReply fn) {
    call(path, "org.freedesktop.DBus.Properties", "Set", "ssv",
         json::array({interface, property, variant(signature, value)}), std::move(fn));
}

void Remote::get(const std::string& path, const std::string& interface, OnReply fn) {
    call(path, "org.freedesktop.DBus.Properties", "GetAll", "s", json::array({interface}), std::move(fn));
}

void Remote::on_signal(const std::string& interface, const std::string& member, OnSignal fn) {
    auto& listener = listeners_.emplace_back();
    listener.fn = std::move(fn);
    const std::string match =
        "type='signal',sender='" + name_ + "',interface='" + interface + "',member='" + member + "'";
    must(sd_bus_add_match(
             bus_.raw(), &listener.slot, match.c_str(),
             [](sd_bus_message* m, void* data, sd_bus_error*) noexcept {
                 const char* path = sd_bus_message_get_path(m);
                 try {
                     static_cast<Listener*>(data)->fn(path ? path : "", read_message(m));
                 } catch (const std::exception& e) {
                     log_error(std::string("A signal we can't read: ") + e.what());
                 }
                 return 0;
             },
             &listener),
         "add_match");
}

// ---- Mirror

Mirror::Mirror(Bus& bus, const std::string& name, std::string manager_path, std::function<void()> changed)
    : remote_(bus, name), manager_path_(std::move(manager_path)), changed_(std::move(changed)) {
    constexpr const char* manager = "org.freedesktop.DBus.ObjectManager";
    remote_.on_signal(manager, "InterfacesAdded", [this](const std::string&, const json& v) {
        objects_[v.at(0).get<std::string>()].update(v.at(1));
        tell();
    });
    remote_.on_signal(manager, "InterfacesRemoved", [this](const std::string&, const json& v) {
        const auto it = objects_.find(v.at(0).get<std::string>());
        if (it == objects_.end()) return;
        for (const auto& interface : v.at(1)) it->second.erase(interface.get<std::string>());
        if (it->second.empty()) objects_.erase(it);
        tell();
    });
    remote_.on_signal("org.freedesktop.DBus.Properties", "PropertiesChanged",
                      [this](const std::string& path, const json& v) {
                          const auto it = objects_.find(path);
                          if (it == objects_.end()) return;
                          auto& properties = it->second[v.at(0).get<std::string>()];
                          if (!properties.is_object()) properties = json::object();
                          properties.update(v.at(1));
                          for (const auto& gone : v.at(2)) properties.erase(gone.get<std::string>());
                          tell();
                      });
    presence_ = bus.on_presence(name, [this](bool there) {
        there_ = there;
        objects_.clear();
        if (there)
            load();
        else
            tell();
    });
}

Mirror::~Mirror() {
    remote_.bus().loop().cancel(soon_);
    remote_.bus().loop().cancel(again_);
}

void Mirror::load() {
    remote_.call(manager_path_, "org.freedesktop.DBus.ObjectManager", "GetManagedObjects", "", json::array(),
                 [this](const Reply& r) {
                     if (!r.ok) {
                         // It was too busy. Without this there would be nothing until it starts again.
                         remote_.bus().loop().cancel(again_);
                         again_ = remote_.bus().loop().after(Millis(2000), [this] {
                             again_ = 0;
                             if (there_) load();
                         });
                         return;
                     }
                     objects_.clear();
                     for (const auto& [path, interfaces] : r.value.items()) objects_[path] = interfaces;
                     tell();
                 });
}

void Mirror::tell() {
    if (soon_) return;
    soon_ = remote_.bus().loop().after(Millis(30), [this] {
        soon_ = 0;
        changed_();
    });
}

const json& Mirror::at(const std::string& path, const std::string& interface) const {
    static const json nothing = json::object();
    const auto it = objects_.find(path);
    if (it == objects_.end()) return nothing;
    const auto found = it->second.find(interface);
    return found == it->second.end() ? nothing : *found;
}

std::vector<std::string> Mirror::all(const std::string& interface) const {
    std::vector<std::string> out;
    for (const auto& [path, interfaces] : objects_)
        if (interfaces.contains(interface)) out.push_back(path);
    return out;
}
}  // namespace ox::system
