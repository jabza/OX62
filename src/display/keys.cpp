#include "keys.hpp"

#include <vector>

#include "moment.hpp"

namespace ox {
constexpr uint32_t hold_ms = 1000, repeat_after_ms = 500, repeat_every_ms = 300;

std::optional<Key> key_named(const std::string& name) {
    static const std::map<std::string, Key> names = {
        {"gen", Key::gen},         {"app", Key::app},       {"key", Key::key},
        {"msg", Key::msg},         {"dfn", Key::dfn},       {"dfl", Key::dfl},
        {"f1", Key::f1},           {"f2", Key::f2},         {"f3", Key::f3},
        {"f4", Key::f4},           {"f5", Key::f5},         {"band_down", Key::band_down},
        {"band_up", Key::band_up}, {"am", Key::am},         {"cw", Key::cw},
        {"ssb", Key::ssb},         {"ab", Key::ab},         {"atu", Key::atu},
        {"fst", Key::fst},         {"volume", Key::volume}, {"knob", Key::knob},
        {"talk", Key::talk},       {"enter", Key::enter},   {"escape", Key::escape},
        {"erase", Key::erase},     {"up", Key::up},         {"down", Key::down},
        {"left", Key::left},       {"right", Key::right},   {"screenshot", Key::screenshot}};
    const auto it = names.find(name);
    return it == names.end() ? std::nullopt : std::optional(it->second);
}

std::optional<Knob> knob_named(const std::string& name) {
    if (name == "big") return Knob::big;
    if (name == "volume") return Knob::volume;
    if (name == "outer") return Knob::outer;
    if (name == "inner") return Knob::inner;
    return std::nullopt;
}

void Holding::down(Key key) {
    if (held_.count(key)) return;
    const bool waits = rules_.has_hold(key);
    const uint32_t now = now_ms();
    held_[key] = {now, now + (waits ? hold_ms : repeat_after_ms), waits};
    rules_.act(Press::by_hand(key, How::down));
    if (!waits) rules_.act(Press::by_hand(key, How::press));
}

void Holding::up(Key key) {
    const auto it = held_.find(key);
    if (it == held_.end()) return;
    const Held was = it->second;
    held_.erase(it);
    if (was.waits)
        rules_.act(Press::by_hand(key, int32_t(now_ms() - was.next) >= 0 ? How::hold : How::press));
    rules_.act(Press::by_hand(key, How::up));
}

void Holding::tick() {
    const uint32_t now = now_ms();
    std::vector<Press> due;
    for (auto& [key, held] : held_) {
        if (int32_t(now - held.next) < 0) continue;
        if (held.waits) {
            held.waits = false;
            held.next = now + (1u << 30);
            due.push_back(Press::by_hand(key, How::hold));
        } else if (rules_.repeats(key)) {
            held.next = now + repeat_every_ms;
            due.push_back(Press::by_hand(key, How::again));
        }
    }
    for (const auto& press : due) rules_.act(press);
}

void Holding::let_go() {
    while (!held_.empty()) {
        const Key key = held_.begin()->first;
        held_.erase(held_.begin());
        rules_.act(Press::by_hand(key, How::up));
    }
}
}  // namespace ox
