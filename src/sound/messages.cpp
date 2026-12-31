#include "messages.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>

#include "common/bus.hpp"
#include "common/log.hpp"
#include "common/paths.hpp"
#include "wav.hpp"

namespace ox {
namespace fs = std::filesystem;
namespace {
std::array<Message, 5> usual() {
    return {{{"CQ", "CQ CQ DE {MY} {MY} K"},
             {"Answer", "{TO} DE {MY} {MY} K"},
             {"Report", "UR {RST} {RST} {TO} DE {MY} K"},
             {"73", "TU 73 {TO} DE {MY} E E"},
             {"My own", ""}}};
}

std::string folder() {
    return paths::data("messages");
}
std::string list_file() {
    return folder() + "/messages.json";
}
std::string voice_file(int n) {
    return folder() + "/" + std::to_string(n) + ".wav";
}

// Puts a finished file in the place of the old one, so that a full card or a flat battery never costs both.
void replace(const std::string& from, const std::string& to) {
    const int fd = open(from.c_str(), O_RDONLY | O_CLOEXEC);
    const bool safe = fd >= 0 && fsync(fd) == 0;
    if (fd >= 0) close(fd);
    std::error_code e;
    if (safe) fs::rename(from, to, e);
    if (!safe || e) throw Refused("The card is full. Delete some recordings.");
}

std::string upper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::toupper(c); });
    return s;
}

// Swaps every {WORD} for what it stands for.
template <class Fn>
std::string swap_words(const std::string& text, Fn stands_for) {
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        const size_t end = text[i] == '{' ? text.find('}', i) : std::string::npos;
        if (end == std::string::npos) {
            out += text[i];
            continue;
        }
        out += stands_for(text.substr(i, end - i + 1));
        i = end;
    }
    return out;
}

void check_letters(const std::string& text) {
    constexpr auto allowed = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/?.,= ";
    if (text.find_first_not_of(allowed) != std::string::npos)
        throw Refused("A message can have letters, digits and / ? . , =");
}

std::string checked_name(const std::string& name) {
    const auto letters = std::count_if(name.begin(), name.end(), [](char c) { return (c & 0xc0) != 0x80; });
    const bool blank = name.find_first_not_of(' ') == std::string::npos;
    const bool strange =
        std::any_of(name.begin(), name.end(), [](unsigned char c) { return c < ' ' || c == 127; });
    if (blank || strange || letters > 12) throw Refused("A name can have 1 to 12 letters.");
    return name;
}

std::string checked_text(const std::string& given) {
    const std::string text = upper(given);
    if (text.size() > 64) throw Refused("A text can have up to 64 letters.");
    check_letters(swap_words(text, [](const std::string& word) {
        for (const char* known : {"{MY}", "{TO}", "{RST}", "{NAME}"})
            if (word == known) return "";
        throw Refused("Only {MY}, {TO}, {RST} and {NAME} can be filled in.");
    }));
    return text;
}

Message changed(Message m, const json& what) {
    try {
        if (what.contains("name")) m.name = checked_name(what["name"].get<std::string>());
        if (what.contains("text")) m.text = checked_text(what["text"].get<std::string>());
        if (what.contains("repeat")) m.repeat = what["repeat"].get<bool>();
        if (what.contains("wait_s")) m.wait_s = what["wait_s"].get<int>();
    } catch (const json::exception&) {
        throw Refused("That isn't a message.");
    }
    if (m.wait_s < 3 || m.wait_s > 300) throw Refused("The wait can be 3 to 300 seconds.");
    return m;
}
}  // namespace

Messages::Messages() : all_(usual()) {
    fs::create_directories(folder());
    std::ifstream in(list_file());
    const json kept = json::parse(in, nullptr, false);
    for (size_t i = 0; i < all_.size(); ++i) {
        Message& m = all_[i];
        try {
            if (kept.is_array() && i < kept.size()) m = changed(m, kept[i]);
        } catch (const Refused& e) {
            log_warning("Message " + std::to_string(i + 1) + " was damaged and has its usual text again");
        }
        const auto wav = WavReader::open(voice_file(static_cast<int>(i) + 1));
        if (!wav || wav->seconds() <= 0) continue;
        m.seconds = wav->seconds();
        m.recorded = std::atoll(wav->note().c_str());
    }
}

const Message& Messages::at(int n) const {
    if (n < 1 || n > 5) throw Refused("There are five messages, 1 to 5.");
    return all_[static_cast<size_t>(n) - 1];
}

void Messages::change(int n, const json& what) {
    const Message before = at(n);
    all_[static_cast<size_t>(n) - 1] = changed(before, what);
    try {
        save();
    } catch (const Refused&) {
        all_[static_cast<size_t>(n) - 1] = before;
        throw;
    }
}

void Messages::save() const {
    json out = json::array();
    for (const Message& m : all_)
        out.push_back({{"name", m.name}, {"text", m.text}, {"repeat", m.repeat}, {"wait_s", m.wait_s}});
    const std::string half = list_file() + ".new";
    std::ofstream(half) << out.dump(2, ' ', false, json::error_handler_t::replace) << '\n';
    replace(half, list_file());
}

void Messages::keep_voice(int n, const std::vector<float>& samples) {
    Message& m = all_[(at(n), static_cast<size_t>(n) - 1)];
    const std::string half = voice_file(n) + ".new";
    fs::remove(half);
    const int64_t now = std::time(nullptr);
    {
        std::vector<int16_t> s(samples.size());
        std::transform(samples.begin(), samples.end(), s.begin(), [](float x) {
            return static_cast<int16_t>(std::lround(std::clamp(x, -1.0f, 1.0f) * 32767));
        });
        WavWriter(half, voice_rate, std::to_string(now)).add(s);
    }
    replace(half, voice_file(n));
    m.recorded = now;
    m.seconds = static_cast<double>(samples.size()) / voice_rate;
}

void Messages::forget_voice(int n) {
    Message& m = all_[(at(n), static_cast<size_t>(n) - 1)];
    fs::remove(voice_file(n));
    m.recorded = 0;
    m.seconds = 0;
}

std::vector<float> Messages::voice(int n) const {
    if (at(n).seconds <= 0) throw Refused("This message is empty. Hold to record it.");
    auto wav = WavReader::open(voice_file(n));
    if (!wav || wav->rate() != voice_rate) throw Refused("This recording is damaged.");
    return wav->read_all();
}

json Messages::list() const {
    json out = json::array();
    for (size_t i = 0; i < all_.size(); ++i) {
        const Message& m = all_[i];
        out.push_back({{"n", i + 1},
                       {"name", m.name},
                       {"text", m.text},
                       {"seconds", m.seconds},
                       {"recorded", m.recorded},
                       {"repeat", m.repeat},
                       {"wait_s", m.wait_s}});
    }
    return out;
}

std::string Messages::fill_in(const std::string& text, const Names& names) {
    if (text.find_first_not_of(' ') == std::string::npos)
        throw Refused("This message is empty. Hold to type it.");
    const std::string out = swap_words(text, [&](const std::string& word) {
        if (word == "{MY}") {
            if (names.my.empty()) throw Refused("Add your callsign first, in Settings, System.");
            return upper(names.my);
        }
        if (word == "{TO}") {
            if (names.his.empty()) throw Refused("Their callsign is missing.");
            return upper(names.his);
        }
        if (word == "{NAME}") {
            if (names.name.empty()) throw Refused("Add your name first, in Settings, System.");
            return upper(names.name);
        }
        return std::string("599");
    });
    check_letters(out);
    return out;
}
}  // namespace ox
