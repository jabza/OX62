#include "fake.hpp"

#include <cstdio>
#include <cstdlib>

namespace ox::system {
namespace {
// So that every list of arguments is a list, also with none or one of them.
json arguments(sd_bus_message* m) {
    const char* signature = sd_bus_message_get_signature(m, true);
    json all = read_message(m, Variants::typed);
    int complete = 0;
    for (const char* s = signature; *s; ++complete) {
        size_t n = 1;
        for (int depth = 0;; ++n) {
            const char c = s[n - 1];
            depth += c == '(' || c == '{' ? 1 : c == ')' || c == '}' ? -1 : 0;
            if (c != 'a' && depth == 0) break;
        }
        s += n;
    }
    if (complete == 0) return json::array();
    return complete == 1 ? json::array({all}) : all;
}
}  // namespace

Fake::Fake(Bus& bus, const std::string& name, std::string manager_path)
    : bus_(bus), name_(name), manager_path_(std::move(manager_path)) {
    sd_bus_add_fallback(bus.raw(), &slot_, "/", on_call, this);
    if (sd_bus_request_name(bus.raw(), name.c_str(), 0) < 0) {
        std::fprintf(stderr, "%s can't be had\n", name.c_str());
        std::abort();
    }
}

Fake::~Fake() {
    sd_bus_release_name(bus_.raw(), name_.c_str());
    sd_bus_slot_unref(slot_);
}

void Fake::method(const std::string& interface, const std::string& member, const std::string& answer,
                  Method fn) {
    methods_[interface + "." + member] = {answer, std::move(fn)};
}

void Fake::on_set(const std::string& interface, const std::string& property,
                  std::function<void(const std::string&, const json&)> fn) {
    setters_[interface + "." + property] = std::move(fn);
}

int Fake::answer(sd_bus_message* m, const std::string& signature, const json& values) {
    sd_bus_message* reply = nullptr;
    sd_bus_message_new_method_return(m, &reply);
    add_to_message(reply, signature, values);
    const int r = sd_bus_send(bus_.raw(), reply, nullptr);
    sd_bus_message_unref(reply);
    return r < 0 ? r : 1;
}

int Fake::properties(sd_bus_message* m, const std::string& path, const std::string& member, const json& a) {
    const std::string interface = a.at(0);
    if (member == "GetAll") return answer(m, "a{sv}", json::array({objects_[path][interface]}));
    if (member == "Get") return answer(m, "v", json::array({objects_[path][interface].at(a.at(1))}));
    const std::string property = a.at(1);
    if (const auto it = setters_.find(interface + "." + property); it != setters_.end())
        it->second(path, a.at(2).at(1));
    else
        put(path, interface, {{property, a.at(2)}});
    return answer(m, "", json::array());
}

int Fake::on_call(sd_bus_message* m, void* data, sd_bus_error* error) {
    auto* self = static_cast<Fake*>(data);
    const char* interface = sd_bus_message_get_interface(m);
    if (!interface) return 0;
    const std::string path = sd_bus_message_get_path(m), member = sd_bus_message_get_member(m);
    self->caller = sd_bus_message_get_sender(m);
    try {
        const json a = arguments(m);
        if (std::string(interface) == "org.freedesktop.DBus.Properties")
            return self->properties(m, path, member, a);
        if (member == "GetManagedObjects" && self->too_busy > 0) {
            --self->too_busy;
            throw FakeError(SD_BUS_ERROR_LIMITS_EXCEEDED, "too busy");
        }
        if (member == "GetManagedObjects" && path == self->manager_path_)
            return self->answer(m, "a{oa{sa{sv}}}", json::array({json(self->objects_)}));
        const auto it = self->methods_.find(std::string(interface) + "." + member);
        if (it == self->methods_.end()) return 0;
        return self->answer(m, it->second.first, it->second.second(path, a));
    } catch (const NoAnswer&) {
        return 1;
    } catch (const FakeError& e) {
        return sd_bus_error_set(error, e.name.c_str(), e.what());
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s %s: %s\n", self->name_.c_str(), member.c_str(), e.what());
        return sd_bus_error_set(error, SD_BUS_ERROR_INVALID_ARGS, e.what());
    }
}

void Fake::put(const std::string& path, const std::string& interface, const json& properties) {
    const bool is_new = !objects_[path].contains(interface);
    auto& all = objects_[path][interface];
    if (!all.is_object()) all = json::object();
    all.update(properties);
    if (is_new)
        signal(manager_path_, "org.freedesktop.DBus.ObjectManager", "InterfacesAdded", "oa{sa{sv}}",
               {path, {{interface, all}}});
    else
        signal(path, "org.freedesktop.DBus.Properties", "PropertiesChanged", "sa{sv}as",
               {interface, properties, json::array()});
}

void Fake::remove(const std::string& path) {
    const auto it = objects_.find(path);
    if (it == objects_.end()) return;
    json interfaces = json::array();
    for (const auto& [name, properties] : it->second) interfaces.push_back(name);
    objects_.erase(it);
    signal(manager_path_, "org.freedesktop.DBus.ObjectManager", "InterfacesRemoved", "oas",
           {path, interfaces});
}

json Fake::value(const std::string& path, const std::string& interface, const std::string& property) const {
    const auto object = objects_.find(path);
    if (object == objects_.end()) return nullptr;
    const auto it = object->second.find(interface);
    if (it == object->second.end() || !it->second.contains(property)) return nullptr;
    return it->second[property].at(1);
}

void Fake::signal(const std::string& path, const std::string& interface, const std::string& member,
                  const std::string& signature, const json& values) {
    sd_bus_message* m = nullptr;
    sd_bus_message_new_signal(bus_.raw(), &m, path.c_str(), interface.c_str(), member.c_str());
    add_to_message(m, signature, values);
    sd_bus_send(bus_.raw(), m, nullptr);
    sd_bus_message_unref(m);
}
}  // namespace ox::system
