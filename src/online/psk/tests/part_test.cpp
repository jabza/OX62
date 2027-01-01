// Reporter as the others meet it: nothing leaves the radio before the person turns it on.
#include <set>

#include "ipfix.hpp"
#include "online/tests/world.hpp"

using namespace ox::online;
using namespace ox::online::psk;

namespace {
const json me{{"me.call", "N0CALL"}, {"me.ending", "/P"}, {"me.grid", "IO91WM"}};
json with(json more) {
    more.update(me);
    return more;
}

struct Here : World {
    explicit Here(const json& settings_too, double speed = 600) : World(speed, settings_too), logbook(loop) {
        stations.home("IO91WM");
        site.answer("/psk_reporter/query", [this](const Asked&) {
            return Answered{200,
                            "<receptionReports><receptionReport receiverCallsign=\"1Q0ABC\" "
                            "receiverLocator=\"JO62\" senderCallsign=\"N0CALL/P\" "
                            "frequency=\"14075211\" flowStartSeconds=\"" +
                                std::to_string(std::lround(time.now() - 60)) +
                                "\" mode=\"FT8\" sNR=\"-19\" /></receptionReports>"};
        });
        go();
    }
    void go() {
        begin(psk_part);
        screen = std::make_unique<Person>(loop, "Reporter", "Display");
        CHECK(until([&] { return screen->them_there; }));
    }
    void minutes(double n) {
        const double end = time.now() + n * 60;
        until([&] { return time.now() > end; }, 30'000);
    }
    json state() { return screen->look("state"); }
    PretendLogbook logbook;
    std::unique_ptr<Person> screen;
};

void off_until_turned_on() {
    Here h(me);
    h.logbook.hear("1Q0ABC", "20m", 14'075'000, h.time.now());
    h.logbook.tell();
    h.screen->listen("open");
    h.minutes(12);
    CHECK_EQ(h.state()["state"], "off");
    CHECK_EQ(h.screen->look("hears_me")["state"], "off");
    CHECK_EQ(h.screen->look("hears_me")["call"], "");
    CHECK_EQ(h.site.packets().size(), 0u);
    CHECK_EQ(h.site.count("/psk_reporter"), 0);
    CHECK_EQ(h.logbook.reads, 0);

    // Turned on, only what is heard from now on goes.
    h.screen->listen("close");
    h.settings.set({{"report.on", true}});
    CHECK(h.until([&] { return h.state()["state"] == "on"; }));
    h.logbook.hear("1Q1ABC", "20m", 14'075'000, h.time.now() + 1);
    h.logbook.tell();
    CHECK(h.until([&] { return h.site.packets().size() == 1; }));
    Known known;
    const Packet p = *read_packet(h.site.packets()[0], known);
    CHECK_EQ(p.receivers[0].at(2), "N0CALL/P");
    CHECK_EQ(p.receivers[0].at(4), "IO91");  // not where exactly
    CHECK_EQ(p.receivers[0].at(8), "OX62/" OX62_VERSION);
    CHECK_EQ(p.senders.size(), 1u);
    CHECK_EQ(p.senders[0].at(1), "1Q1ABC");
    CHECK(h.until([&] { return h.state()["stations"] == 1; }));
    CHECK_EQ(h.state()["waiting"], 0);
    CHECK_EQ(h.site.count("/psk_reporter"), 0);  // and nobody looked

    // Off again.
    h.settings.set({{"report.on", false}});
    CHECK(h.until([&] { return h.state()["state"] == "off"; }));
    h.logbook.hear("1Q2ABC", "20m", 14'075'000, h.time.now());
    h.logbook.tell();
    h.minutes(12);
    CHECK_EQ(h.site.packets().size(), 1u);
}

void five_minutes_apart() {
    Here h(with({{"report.on", true}}));
    int n = 0;
    const double end = h.time.now() + 32 * 60;
    double next = 0;
    const auto hear = [&] {
        if (h.time.now() <= next) return;  // ten new ones each turn, which is more than fits
        next = h.time.now() + 15;
        for (int i = 0; i < 10; ++i)
            h.logbook.hear("1Q" + std::to_string(n++) + "A", "20m", 14'075'000, h.time.now());
        h.logbook.tell();
    };
    h.until([&] { return hear(), h.time.now() > end; }, 30'000);
    h.screen.reset();
    h.end();
    h.until([] { return false; }, 100);  // one may still have been on its way
    Known known;
    std::set<std::string> once;
    size_t reports = 0;
    const auto packets = h.site.packets();
    CHECK(packets.size() >= 5 && packets.size() <= 7);
    uint32_t id = 0, last = 0;
    for (size_t i = 0; i < packets.size(); ++i) {
        const Packet p = *read_packet(packets[i], known);
        CHECK_EQ(p.descriptors, i < 3);
        CHECK_EQ(p.sequence, reports);
        if (i) CHECK_EQ(p.id, id);
        if (i) CHECK(p.time - last >= 300);
        id = p.id;
        last = p.time;
        // The first one goes at a moment by chance in the first five minutes, perhaps after one turn only.
        CHECK(p.senders.size() > (i ? 20u : 0u));
        for (const Record& s : p.senders) CHECK(once.insert(s.at(1)).second);
        reports += p.senders.size();
    }

    // A new start doesn't send at once, and nobody twice.
    h.go();
    // Somebody still has to be heard, as five minutes are half a second here and then it's no news any more.
    CHECK(h.until([&] { return hear(), h.site.packets().size() > packets.size(); }));
    Known fresh;
    const Packet next_one = *read_packet(h.site.packets().back(), fresh);
    CHECK(next_one.time - last >= 300);
    for (const Record& s : next_one.senders) CHECK(!once.contains(s.at(1)));
}

void not_without_a_callsign() {
    Here h({{"report.on", true}, {"me.grid", "IO91WM"}});
    h.screen->listen("open");
    h.logbook.hear("1Q0ABC", "20m", 14'075'000, h.time.now());
    h.logbook.tell();
    h.minutes(12);
    CHECK_EQ(h.state()["state"], "no_call");
    CHECK_EQ(h.site.packets().size(), 0u);
    CHECK_EQ(h.site.count("/psk_reporter"), 0);
    h.network = false;
    h.settings.set({{"me.call", "N0CALL"}});
    CHECK(h.until([&] { return h.state()["state"] == "no_internet"; }));
}

void who_hears_me() {
    Here h(with({{"report.on", true}}));
    h.minutes(10);
    CHECK_EQ(h.site.count("/psk_reporter"), 0);  // nobody looks
    h.screen->listen("open");
    CHECK(h.until([&] { return h.screen->look("hears_me")["state"] == "ok"; }));
    const json r = h.screen->look("hears_me");
    CHECK_EQ(r["call"], "N0CALL/P");
    CHECK_EQ(r["reports"].size(), 1u);
    CHECK_EQ(r["reports"][0]["call"], "1Q0ABC");
    CHECK_EQ(r["reports"][0]["band"], "20m");
    CHECK_EQ(r["reports"][0]["snr_db"], -19);
    CHECK(r["reports"][0]["km"].get<double>() > 800);
    const std::string path = h.site.asked("/psk_reporter")[0].path;
    CHECK(path.find("senderCallsign=N0CALL%2FP&") != std::string::npos);
    CHECK(path.find("IO91") == std::string::npos);
    h.minutes(22);
    CHECK(h.site.count("/psk_reporter") >= 3 && h.site.count("/psk_reporter") <= 5);

    h.site.answer("/psk_reporter/query", "<html>Too many queries</html>");
    CHECK(h.until([&] { return h.screen->look("hears_me")["state"] == "no_answer"; }));
    CHECK_EQ(h.screen->look("hears_me")["reports"].size(), 1u);  // what was known still is
    // Another callsign: what was said about the old one goes.
    h.settings.set({{"me.ending", ""}});
    CHECK(h.until([&] { return h.screen->look("hears_me")["reports"].empty(); }));
    h.screen.reset();
    h.minutes(5);
    const int asked = h.site.count("/psk_reporter");
    h.minutes(20);
    CHECK_EQ(h.site.count("/psk_reporter"), asked);
}
}  // namespace

int main() {
    off_until_turned_on();
    five_minutes_apart();
    not_without_a_callsign();
    who_hears_me();
    return checks_failed();
}
