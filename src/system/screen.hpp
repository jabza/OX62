#pragma once
// What System says to the person at the radio.
#include "common/bus.hpp"

namespace ox::system {
class Screen {
public:
    explicit Screen(Bus& bus) : display_(bus, "Display") {}
    // kind: "ok", "info", "warn" or "err".
    void tell(const std::string& text, const char* kind) {
        display_.change("tell", {{"text", text}, {"kind", kind}});
    }
    // A card with something to type in elsewhere. 0 seconds takes it away. root: for SSH, that it may log in.
    void code(const char* kind, const std::string& code, const std::string& name, int seconds,
              bool root = false) {
        display_.change(
            "code", {{"kind", kind}, {"code", code}, {"name", name}, {"seconds", seconds}, {"root", root}});
    }

private:
    Client display_;
};

// Something that takes a while, for whoever draws it: `job` while it lasts, then `result`.
struct Progress {
    json job;     // null, or {what, …}
    json result;  // null, or {what, ok, words}
};
}  // namespace ox::system
