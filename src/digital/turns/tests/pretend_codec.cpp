// Stands in for wsjt-codec: speaks as that does, and what it "reads" is how loud the first sample of a period
// was, with which look and in how many samples. Some levels make it fail.
#include <unistd.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "common/bus.hpp"
#include "levels.hpp"

using ox::json;

namespace {
json settings = json::object();
std::vector<int16_t> period;
const int slow_ms = std::getenv("OX62_SLOW_MS") ? std::atoi(std::getenv("OX62_SLOW_MS")) : 0;

void say(const json& line) {
    std::cout << line.dump() << "\n" << std::flush;
}

[[noreturn]] void hang() {
    for (;;) pause();
}

std::string label() {
    std::string s = settings.value("utc", "");
    std::erase(s, ':');
    return s;
}

void decode() {
    // The real one leaves looks out in this way of working when it's slow. This one leaves out all of them.
    if (settings.value("live_audio", true)) return period.clear();
    const int level = period.empty() ? 0 : period.front();
    const bool wspr = settings["mode"] == "WSPR";
    const int steps = static_cast<int>((period.size() + 1) / (wspr ? 7557 : 3456));
    say({{"t", "busy"},
         {"busy", true},
         {"mode", settings["mode"]},
         {"period_end", label()},
         {"nzhsym", steps}});
    if (level == crashes) std::abort();
    if (level == hangs) hang();
    if (level == talks_nonsense) {
        std::cout
            << "\n{\n[1,2]\nnull\n{\"t\":5}\n{\"t\":\"decode\",\"time\":7}\n{\"t\":\"busy\",\"busy\":\"x\"}\n"
            << std::string(300'000, 'x') << "\n{\"t\":\"decode_finished\",\"period_end\":\"999999\"}\n";
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(slow_ms));
    std::string text = "L" + std::to_string(level) + " D" + settings["depth"].dump() + " N" +
                       std::to_string(period.size()) + " " + settings["mycall"].get<std::string>();
    if (const std::string other = settings.value("his_call", ""); !other.empty()) text += " " + other;
    if (wspr) text = "Q0ABC IO91 23";
    if (level == is_not_sure) text = text + std::string(36 - text.size(), ' ') + "?";
    json line{{"t", "decode"}, {"mode", settings["mode"]}, {"time", label()}, {"snr", -12}, {"dt", 0.4},
              {"freq", 1000},  {"message", text}};
    if (wspr) line.update({{"audio_freq", 1512.3}, {"drift", 2}});
    say(line);
    if (settings["mode"] == "FT4") {
        line["message"] = "CQ Q9XYZ IO91";  // each look finds this one
        say(line);
    }
    say({{"t", "decode_finished"}, {"period_end", label()}, {"decoded", 1}});
    say({{"t", "busy"}, {"busy", false}});
    period.clear();
}

// The sound is 10,000, 0, -10,000 and round again for 50 ms, in base64.
void render(const json& what) {
    const std::string text = what["text"];
    if (text == "CQ CRASH") std::abort();
    if (text == "CQ HANG") hang();
    if (text.starts_with("NO ")) return say({{"t", "rejected"}, {"id", what["id"]}, {"reason", "text"}});
    say({{"t", "encoded"}, {"id", what["id"]}, {"msgsent", text.substr(0, 20)}, {"tones", json::array()}});
    std::string data;
    for (int i = 0; i < 200; ++i) data += "ECcAAPDY";
    say({{"t", "pcm"}, {"id", what["id"]}, {"seq", 0}, {"data", data.substr(0, 800)}});
    say({{"t", "pcm"}, {"id", what["id"]}, {"seq", 1}, {"data", data.substr(800, 800)}});
    say({{"t", "rendered"}, {"id", what["id"]}});
}

void control(const json& what) {
    if (what["t"] == "configure") settings.update(what);
    if (what["t"] == "discontinuity") period.clear();
    if (what["t"] == "flush") decode();
    if (what["t"] == "render") render(what);
}

void sound(const std::vector<char>& body) {
    const auto* samples = reinterpret_cast<const int16_t*>(body.data());
    period.insert(period.end(), samples, samples + body.size() / 2);
    if (settings["mode"] == "FT4" && period.size() == 72'576) decode();
}
}  // namespace

int main() {
    char header[8];
    if (!std::cin.read(header, 8) || std::string(header, 4) != "WSJT") return 2;
    say({{"t", "ready"}});
    char head[5];
    while (std::cin.read(head, 5)) {
        uint32_t size = 0;
        std::memcpy(&size, head + 1, sizeof size);
        std::vector<char> body(size);
        if (!std::cin.read(body.data(), static_cast<std::streamsize>(body.size()))) return 3;
        if (head[0] == 1) sound(body);
        if (head[0] == 2) control(json::parse(body.begin(), body.end()));
    }
}
