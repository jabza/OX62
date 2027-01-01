// What PSK Reporter is told, who is told to it and how often, and what it answers.
#include "../packet.hpp"
#include "../read.hpp"
#include "../waiting.hpp"
#include "ipfix.hpp"
#include "online/tests/hurt.hpp"

using namespace ox::online;
using namespace ox::online::psk;

namespace {
constexpr double now = 1798747200;  // 2026-12-31, 20:00 UTC
const Me me{"1Q0A", "IO91WM", "Homebrew v5.6"};

std::string bytes(const std::string& hex) {
    std::string out;
    for (size_t i = 0; i + 1 < hex.size();) {
        if (hex[i] == ' ') {
            ++i;
            continue;
        }
        out += static_cast<char>(std::stoi(hex.substr(i, 2), nullptr, 16));
        i += 2;
    }
    return out;
}

void a_packet() {
    // The example on pskreporter.info/pskdev.html with invented callsigns in it, as far as ours has the same
    // fields: only four characters of the grid square are told, and how strong each one was.
    const std::vector<psk::Heard> heard{{"1Q0A", "IO91WM", "20m", 14070567, -14, "PSK", 1200960084},
                                        {"1Q0ABC", "", "20m", 14070987, 200, "PSK", 1200960104}};
    size_t taken = 0;
    const std::string p = packet(me, heard, 1200960114, {0x01020304, 7}, true, taken);
    CHECK_EQ(taken, 2u);
    CHECK(p.starts_with(std::string("\x00\x0A", 2)));
    CHECK(p.substr(4, 12) == bytes("47 95 32 72 00 00 00 07 01 02 03 04"));
    CHECK(p.find(bytes("00 03 00 24 99 92 00 03 00 01 80 02 FF FF 00 00 76 8F 80 04 FF FF 00 00 76 8F 80 08 "
                       "FF FF 00 00 76 8F 00 00")) == 16);
    CHECK(p.find(
              bytes("99 92 00 1C 04 31 51 30 41 04 49 4F 39 31 0D 48 6F 6D 65 62 72 65 77 20 76 35 2E 36")) !=
          std::string::npos);
    CHECK(p.find(bytes("06 31 51 30 41 42 43 00 D6 B4 CB 7F 03 50 53 4B 01 00 47 95 32 68")) !=
          std::string::npos);

    Known known;
    const Packet read = *read_packet(p, known);
    CHECK(read.descriptors);
    CHECK_EQ(read.receivers.size(), 1u);
    CHECK_EQ(read.receivers[0].at(4), "IO91");
    CHECK_EQ(read.senders.size(), 2u);
    CHECK_EQ(read.senders[0].at(1), "1Q0A");
    CHECK_EQ(read.senders[0].at(5), "14070567");
    CHECK_EQ(read.senders[0].at(6), "-14");
    CHECK_EQ(read.senders[0].at(10), "PSK");
    CHECK_EQ(read.senders[0].at(11), "1");
    CHECK_EQ(read.senders[0].at(3), "IO91WM");
    CHECK_EQ(read.senders[0].at(150), "1200960084");

    // Without the descriptors it's read with those from before.
    const Packet later = *read_packet(packet(me, heard, now, {1, 2}, false, taken), known);
    CHECK(!later.descriptors);
    CHECK_EQ(later.senders[1].at(1), "1Q0ABC");

    // More than fit. However long everything is, no packet is cut into pieces on its way.
    std::vector<psk::Heard> many(500, {"1Q0ABCDEFGH/", "JO62QM", "20m", 14'074'000, -5, "FT8", now});
    const std::string full =
        packet({"1Q0ABC/P", "IO91WM", std::string(1000, 'x')}, many, now, {1, 2}, true, taken);
    CHECK(full.size() <= 1200);
    CHECK(taken > 15 && taken < 40);
    CHECK_EQ(read_packet(full, known)->senders.size(), taken);
    CHECK_EQ(read_packet(full, known)->receivers[0].at(8).size(), 254u);
}

int ids = 0;
json row(const std::string& call, double last, const std::string& band = "20m",
         const std::string& mode = "FT8") {
    return {{"id", ++ids},
            {"source", "digital"},
            {"call", call},
            {"band", band},
            {"hz", band == "20m" ? 14'075'200 : 7'075'200},
            {"mode", mode},
            {"strength", "-14 dB"},
            {"grid", "JO62"},
            {"last", last}};
}
std::string calls(const std::vector<psk::Heard>& some) {
    std::string all;
    for (const auto& h : some) all += (all.empty() ? "" : " ") + h.call + ":" + h.band;
    return all;
}

void who_counts() {
    Waiting w;
    json typed = row("1Q1ABC", now), morse = row("1Q2ABC", now, "20m", "CW"),
         other = row("1Q3ABC", now, "20m", "RTTY"), meter = row("1Q4ABC", now), lie = row("1Q5ABC", now),
         odd = row("nobody", now), far = row("1Q6ABC", now);
    typed["source"] = "you";
    morse["source"] = "morse";
    meter["strength"] = "S7";
    lie["hz"] = -5;
    far["hz"] = 1e12;
    w.add({typed, morse, other, meter, lie, odd, far, row("1Q0ABC", now - 400), 5, nullptr}, now - 300);
    CHECK_EQ(w.size(), 0u);
    w.add("no list", 0);
    json bad_grid = row("1Q8ABC", now - 20, "20m", "WSPR");
    bad_grid["grid"] = "nowhere";
    w.add({row("1Q7ABC", now - 30), bad_grid, row("1Q9ABC", now - 10, "20m", "JS8")}, now - 300);
    const auto due = w.due(now);
    CHECK_EQ(calls(due), "1Q9ABC:20m 1Q8ABC:20m 1Q7ABC:20m");
    CHECK_EQ(due[1].grid, "");
    CHECK_EQ(due[2].grid, "JO62");
    CHECK_EQ(due[2].snr_db, -14);
    CHECK_EQ(due[2].hz, 14'075'200);
}

// Each callsign once in five minutes on whatever band, and once an hour on the same one.
void how_often() {
    Waiting w;
    w.add({row("1Q0ABC", now), row("1Q0ABC", now - 5, "40m"), row("1Q1ABC", now - 9)}, now - 300);
    CHECK_EQ(calls(w.due(now)), "1Q0ABC:20m 1Q1ABC:20m");
    w.told(w.due(now), now);
    CHECK_EQ(w.told_since(now - 3600), 2);
    CHECK_EQ(calls(w.due(now + 290)), "");
    CHECK_EQ(calls(w.due(now + 301)), "1Q0ABC:40m");
    w.add({row("1Q0ABC", now + 600), row("1Q1ABC", now + 600)}, now + 300);
    w.told(w.due(now + 601), now + 601);
    CHECK_EQ(calls(w.due(now + 1000)), "");
    w.add(json::array({row("1Q1ABC", now + 3700)}), now + 3400);
    CHECK_EQ(calls(w.due(now + 3701)), "1Q1ABC:20m");
}

// A hearing counts once, and a callsign that a person has corrected isn't one: the site is for what radios
// have really read.
void corrected() {
    Waiting w;
    json r = row("1Q0ABC", now);
    w.add(json::array({r}), now - 300);
    w.told(w.due(now), now);
    r["call"] = "1Q0XYZ";
    w.add(json::array({r}), now - 300);
    CHECK_EQ(w.size(), 0u);

    Waiting again;  // the service was started again
    again.take_kept(json::parse(w.kept().dump()));
    again.add(json::array({r}), now - 300);
    CHECK_EQ(again.size(), 0u);
    r["last"] = now + 15;  // and really heard
    again.add(json::array({r}), now - 300);
    CHECK_EQ(calls(again.due(now + 16)), "1Q0XYZ:20m");
    for (const json& bad :
         {json(), json(5), json{{"told", 5}}, json{{"told", {{"a", "b"}}}, {"seen", {{1}}}}})
        Waiting().take_kept(bad);
}

void a_flood() {
    Waiting w;
    json rows = json::array();
    for (int i = 0; i < 3000; ++i) rows.push_back(row("1Q" + std::to_string(i) + "A", now - i * 0.01));
    w.add(rows, now - 300);
    CHECK_EQ(w.size(), 1000u);
    CHECK_EQ(w.due(now)[0].call, "1Q0A");
}

// ---- Who hears me

std::string answer(const std::string& rows) {
    return "<?xml version=\"1.0\"?>\n<receptionReports currentSeconds=\"1798747200\">\n" + rows +
           "<senderSearch callsign=\"N0CALL\" />\n</receptionReports>\n";
}
std::string one(const std::string& by, const std::string& hz = "14075211",
                const std::string& time = "1798747000", const std::string& of = "N0CALL") {
    return "<receptionReport receiverCallsign=\"" + by + "\" receiverLocator=\"JO62qm\" senderCallsign=\"" +
           of + "\" senderLocator=\"IO91\" frequency=\"" + hz + "\" flowStartSeconds=\"" + time +
           "\" mode=\"FT8\" isSender=\"1\" receiverDXCC=\"Federal Republic of Germany\" "
           "receiverDXCCCode=\"DL\" sNR=\"-19\" />\n";
}

void who_hears_me() {
    const auto all = *read_hears_me(
        answer(one("1Q0ABC") + one("1Q1ABC", "7075000", "1798747100") +
               one("1Q0ABC", "14075300", "1798747150") + one("1Q2ABC", "14075211", "1798747000", "1Q9ABC") +
               one("1Q3ABC", "x") + one("&lt;b&gt;1Q4") +
               "<receptionReport receiverCallsign=1Q5ABC receiverLocator=\"ZZ99\" senderCallsign='N0CALL' "
               "frequency=14070987 flowStartSeconds=1798746000 />"),
        "N0CALL", now);
    CHECK_EQ(all.size(), 3u);
    CHECK_EQ(all[0].call, "1Q0ABC");  // once, the newest
    CHECK_EQ(all[0].hz, 14'075'300);
    CHECK_EQ(*all[0].snr_db, -19);
    CHECK_EQ(all[0].grid, "JO62qm");
    CHECK_EQ(all[1].call, "1Q1ABC");
    CHECK_EQ(all[2].call, "1Q5ABC");
    CHECK_EQ(all[2].grid, "");
    CHECK(!all[2].snr_db);

    CHECK_EQ(read_hears_me(answer(""), "N0CALL", now)->size(), 0u);
    CHECK(!read_hears_me("<html>Too many queries</html>", "N0CALL", now));
    CHECK(!read_hears_me("<receptionReports><receptionReport ", "N0CALL", now));
    CHECK_EQ(read_hears_me(answer(one("1Q0ABC", "14075211", "1798740000000")), "N0CALL", now)->size(), 0u);

    std::string flood;
    for (int i = 0; i < 20'000; ++i) flood += one("1Q" + std::to_string(i) + "A");
    CHECK_EQ(read_hears_me(answer(flood), "N0CALL", now)->size(), 1000u);
    read_hears_me(answer("<receptionReport " + std::string(3'000'000, '=') + "/>"), "N0CALL", now);
    read_hears_me(answer("<receptionReport " + std::string(3'000'000, '"') + "/>"), "N0CALL", now);
    hurt(answer(one("1Q0ABC") + one("1Q1ABC", "7075000")), [](const std::string& s) {
        for (const HearsMe& h : read_hears_me(s, "N0CALL", now).value_or(std::vector<HearsMe>{})) {
            CHECK(h.call.size() <= 12 && h.grid.size() <= 6 && h.mode.size() <= 160);
            CHECK(h.hz >= 100'000 && h.time <= now + 60);
        }
    });
}
}  // namespace

int main() {
    a_packet();
    who_counts();
    how_often();
    corrected();
    a_flood();
    who_hears_me();
    return checks_failed();
}
