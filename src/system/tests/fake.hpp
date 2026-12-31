#pragma once
// Stands in for a program that isn't ours, like NetworkManager: objects with properties, and methods that a
// test writes itself. Everything is JSON with types, as in ../remote.hpp.
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "../remote.hpp"
#include "common/bus.hpp"

namespace ox::system {
struct FakeError : std::runtime_error {
    FakeError(std::string name, const std::string& text) : std::runtime_error(text), name(std::move(name)) {}
    std::string name;
};
// The answer comes later, or never.
struct NoAnswer {};

class Fake {
public:
    // fn gets the arguments as a list, and returns one value for each type in `answer`.
    using Method = std::function<json(const std::string& path, const json& arguments)>;

    Fake(Bus& bus, const std::string& name, std::string manager_path);
    ~Fake();

    void method(const std::string& interface, const std::string& member, const std::string& answer,
                Method fn);
    // Called instead of just taking the new value.
    void on_set(const std::string& interface, const std::string& property,
                std::function<void(const std::string& path, const json& value)> fn);

    // Adds the object, or changes it, and tells whoever listens. Values are made with variant().
    void put(const std::string& path, const std::string& interface, const json& properties);
    void remove(const std::string& path);
    json value(const std::string& path, const std::string& interface, const std::string& property) const;
    void signal(const std::string& path, const std::string& interface, const std::string& member,
                const std::string& signature, const json& values);

    int too_busy = 0;  // to say what it has, this many times
    // Who called last, to call them back.
    std::string caller;
    Bus& bus() { return bus_; }

private:
    static int on_call(sd_bus_message*, void*, sd_bus_error*);
    int answer(sd_bus_message* m, const std::string& signature, const json& values);
    int properties(sd_bus_message* m, const std::string& path, const std::string& member, const json& a);

    Bus& bus_;
    std::string name_, manager_path_;
    std::map<std::string, std::map<std::string, json>> objects_;
    std::map<std::string, std::pair<std::string, Method>> methods_;
    std::map<std::string, std::function<void(const std::string&, const json&)>> setters_;
    sd_bus_slot* slot_ = nullptr;
};
}  // namespace ox::system
