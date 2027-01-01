// Running text in the whole service, with a pretend radio, a real PipeWire and a pretend Logbook: what is
// heard stands in `text`, Next signal and Squelch, and what is sent appears as it goes out.
#include <algorithm>
#include <cmath>

#include "digital/digital.hpp"
#include "digital/tests/pretend.hpp"
#include "made_text.hpp"

using namespace ox::digital;
using namespace ox::digital::text;
using ox::Answer, ox::Bus, ox::Caller, ox::json, ox::Loop, ox::Player, ox::Service, ox::wait_for;

namespace {
// Sends words as they are. What a person presses is another part's.
struct Speaking : Part {
    explicit Speaking(Digital& d) {
        d.service().send("test_say", [&d](const json& a, const Caller& c) {
            d.asked_by(a, c);
            d.send({a.at("text"), ""});
            return json();
        });
    }
};

struct Bench {
    Loop loop;
    PretendRadio radio{loop};
    PretendSettings settings{loop};
    Person display{loop, "Display"};
    Bus logbook_bus{loop};
    Service logbook{logbook_bus, "Logbook"};
    json heard = json::array();
    Bus bus{loop};
    std::unique_ptr<Digital> digital;
    std::unique_ptr<Player> player;
    Samples playing;
    size_t played = 0;

    explicit Bench(const json& kept = nullptr) {
        settings.kept = kept;
        logbook.listen("heard_add", [this](const json& a, const Caller&) {
            for (const json& h : a) heard.push_back(h);
            return json(a.size());
        });
        logbook.start();
        radio.me.start();
        settings.me.start();
        start();
    }
    void start() {
        digital = std::make_unique<Digital>(bus);
        digital->add(std::make_unique<Speaking>(*digital));
        CHECK(wait_for(loop, 5000, [&] {
            std::optional<bool> ok;
            display.digital->look("state", json::object(), [&](const Answer& a) { ok = a.ok; });
            wait_for(loop, 1000, [&] { return ok.has_value(); });
            return ok.value_or(false);
        }));
    }
    void open(const std::string& mode, const std::string& kind = "") {
        CHECK_EQ(display.listen("open", {{"mode", mode}, {"kind", kind}}), "");
        CHECK(wait_for(loop, 2000, [&] { return digital->radio().value("mode", "") == "usb-d"; }));
        wait_for(loop, 30);
    }
    json text(const char* part) { return display.look("text")[part]; }
    std::string all() {
        std::string t;
        for (const json& l : text("lines")) t += l["text"].get<std::string>() + "|";
        return t;
    }
    bool until(int limit_ms, const std::function<bool()>& fn) { return wait_for(loop, limit_ms, fn); }
    // Into the receiver, from now on, as long as it takes.
    void play(const Band& band) {
        playing = band.sound;
        played = 0;
        player = std::make_unique<Player>(
            loop, "pretend.receiver", rate,
            Player::FillFor([this](std::span<float> room, std::chrono::steady_clock::time_point) {
                const size_t n = std::min(room.size(), playing.size() - played);
                std::copy_n(playing.begin() + static_cast<ptrdiff_t>(played), n, room.begin());
                played += n;
                return n;
            }));
    }
};

Samples signal(const std::string& mode, const std::string& kind, const std::string& text, float hz) {
    return at(at_zero(mode_called(mode).sends(kind, text).wave.samples), hz);
}

void the_modes() {
    Bench b;
    CHECK(b.display.look("text") == json({{"lines", json::array()},
                                          {"quality", "none"},
                                          {"heard_calls", json::array()},
                                          {"squelch", true},
                                          {"signals_hz", json::array()}}));
    CHECK_EQ(b.display.listen("next_signal"), "Open RTTY, PSK or Olivia first.");
    CHECK_EQ(b.display.listen("squelch", {{"on", false}}), "Open RTTY, PSK or Olivia first.");
    const std::vector<std::pair<std::string, std::vector<std::string>>> modes = {
        {"rtty", {"ham", "reversed", "weather"}},
        {"psk31", {""}},
        {"psk63", {""}},
        {"olivia", {"8/250", "16/500", "32/1000"}}};
    for (const auto& [mode, kinds] : modes)
        for (const std::string& kind : kinds) {
            const json places = b.display.look("places", {{"mode", mode}, {"kind", kind}})["places"];
            CHECK(places.size() >= (kind == "weather" ? 5 : 9));
            for (size_t i = 1; i < places.size(); ++i) CHECK(places[i - 1]["hz"] < places[i]["hz"]);
            b.open(mode, kind);
            CHECK_EQ(b.display.state("mode"), mode);
            CHECK_EQ(b.display.state("kind"), kind);
            CHECK(b.display.state("turn_s").is_null());
            CHECK(b.display.state("can_send").is_null());
            CHECK_EQ(b.display.listen("next_signal"), "No signals here.");
        }
    CHECK_EQ(b.display.state("hz"), 14'071'000);
    // The weather service's signal is always in the same place, so the mark goes there.
    b.open("rtty");
    CHECK_EQ(b.display.listen("mark", {{"hz", 700}}), "");
    b.open("rtty", "weather");
    CHECK_EQ(b.display.state("mark_hz"), 1500.0);
    CHECK_EQ(b.display.state("hz"), 14'465'800);
}

// Two at once: one is read, and Next signal goes to the other and back.
void heard() {
    Bench b;
    b.open("psk63");
    CHECK_EQ(b.display.listen("mark", {{"hz", 915}}), "");
    Band band(40);
    band.add(3,
             signal("psk63", "",
                    "CQ CQ de Q9XYZ Q9XYZ Q9XYZ pse k, this is a long call to all of you, anybody at all is "
                    "welcome here",
                    900),
             0.1F);
    band.add(3,
             signal("psk63", "",
                    "CQ de Q5AAA Q5AAA test and here is another one that goes on for a while longer than the "
                    "first one of them",
                    2000),
             0.1F);
    band.noise(0.07F, 10);
    b.play(band);
    CHECK(b.until(20'000, [&] { return b.all().find("Q9XYZ Q9XYZ") != std::string::npos; }));
    CHECK(b.until(3000, [&] { return b.text("signals_hz").size() == 2; }));
    CHECK(b.until(3000, [&] { return std::abs(b.display.state("mark_hz").get<double>() - 900) < 5; }));
    const std::string quality = b.text("quality");
    CHECK(quality == "clear" || quality == "fair");
    CHECK_EQ(b.display.state("doing"), "reading");
    CHECK(b.until(3000, [&] { return b.text("heard_calls").size() == 1; }));
    CHECK_EQ(b.text("heard_calls")[0]["call"], "Q9XYZ");
    const json line = b.text("lines")[0];
    CHECK_EQ(line["yours"], false);
    const std::string text = line["text"];
    CHECK(!line["calls"].empty());
    for (const json& c : line["calls"]) CHECK_EQ(text.substr(c[0], c[1]), "Q9XYZ");

    CHECK_EQ(b.display.listen("next_signal"), "");
    CHECK(std::abs(b.display.state("mark_hz").get<double>() - 2000) < 8);
    CHECK(b.until(10'000, [&] { return b.all().find("another") != std::string::npos; }));
    CHECK_EQ(b.display.listen("next_signal"), "");  // round, to the first
    CHECK(std::abs(b.display.state("mark_hz").get<double>() - 900) < 8);

    // Heard goes to the Logbook, each once a minute, at the signal's own frequency.
    CHECK(b.until(3000, [&] { return !b.heard.empty(); }));
    int times = 0;
    for (const json& h : b.heard) times += h["call"] == "Q9XYZ";
    CHECK_EQ(times, 1);
    CHECK_EQ(b.heard[0]["mode"], "PSK63");
    CHECK(std::abs(b.heard[0]["hz"].get<double>() - 14'070'900) <= 16);
    CHECK(std::abs(b.heard[0]["time"].get<double>() - b.digital->clock().now()) < 40);

    // Another frequency: the text stays, with a line between, and nobody is here.
    CHECK_EQ(b.display.listen("tune", {{"hz", 14'072'000}}), "");
    CHECK(b.text("heard_calls").empty());
    CHECK_EQ(b.text("quality"), "none");
    CHECK(b.all().ends_with("-- 14.072 MHz --|"));
    CHECK(b.all().find("Q9XYZ") != std::string::npos);
}

json switched_off() {
    Bench b;
    b.open("psk63");
    Band noise(60);
    noise.noise(0.1F, 0);
    b.play(noise);
    CHECK_EQ(b.text("squelch"), true);
    CHECK_EQ(b.display.listen("squelch", {{"on", false}}), "");
    CHECK_EQ(b.text("squelch"), false);
    CHECK(b.until(20'000, [&] { return b.all().size() > 20; }));  // noise as letters
    CHECK(!b.display.listen("squelch", {{"on", "yes"}}).empty());
    CHECK(!b.display.listen("squelch").empty());
    b.open("rtty");  // in every mode
    CHECK_EQ(b.text("squelch"), false);
    CHECK(b.until(4000,
                  [&] { return b.settings.kept.is_object() && b.settings.kept.contains("text.squelch"); }));

    return b.settings.kept;
}

void the_squelch() {
    // It's remembered, for the person. Whoever else listens gets no noise.
    Bench again(switched_off());
    again.open("psk31");
    CHECK_EQ(again.text("squelch"), false);
    CHECK_EQ(again.display.listen("close"), "");
    Person mcp(again.loop, "Mcp");
    CHECK_EQ(mcp.listen("open", {{"mode", "psk31"}}), "");
    CHECK(again.until(2000, [&] { return again.display.state("by") == "mcp"; }));
    CHECK_EQ(again.text("squelch"), true);
    CHECK_EQ(mcp.listen("squelch", {{"on", false}}), "");
    CHECK_EQ(again.text("squelch"), false);
    CHECK_EQ(again.display.listen("open", {{"mode", "psk31"}}), "");
    CHECK_EQ(again.display.listen("squelch", {{"on", true}}), "");
    CHECK(!mcp.listen("squelch", {{"on", false}}).empty());
    CHECK(!mcp.listen("next_signal").empty());
    CHECK_EQ(again.text("squelch"), true);
}

// The text of ours that is on the screen.
std::string yours(Bench& b) {
    std::string t;
    for (const json& l : b.text("lines"))
        if (l["yours"] == true) t += l["text"].get<std::string>();
    return t;
}

void sent() {
    Bench b;
    b.open("psk63");
    const std::string words = "CQ CQ de Q0ABC Q0ABC pse k";
    CHECK_EQ(b.display.send("test_say", {{"text", words}}), "");
    CHECK(b.until(4000, [&] { return yours(b).size() >= 5; }));
    const std::string some = yours(b);
    CHECK(some.size() < words.size() && words.starts_with(some));  // letter by letter
    CHECK_EQ(b.display.state("sending")["text"], words);
    CHECK(b.until(15'000, [&] { return b.display.state("doing") != "sending"; }));
    CHECK_EQ(yours(b), words);

    // Cut off, only what was out stays.
    CHECK_EQ(b.display.send("test_say", {{"text", "Q9XYZ de Q0ABC this is much too long to wait for"}}), "");
    CHECK(b.until(5000, [&] { return yours(b).size() > words.size() + 5; }));
    CHECK_EQ(b.display.send("stop"), "");
    CHECK(b.until(2000, [&] { return b.display.state("doing") != "sending"; }));
    const std::string cut = yours(b).substr(words.size());
    CHECK(cut.size() < 40 &&
          std::string("Q9XYZ de Q0ABC this is much too long to wait for").starts_with(cut));
    wait_for(b.loop, 600);
    CHECK_EQ(yours(b), words + cut);

    // Another frequency ends it, too.
    CHECK_EQ(b.display.send("test_say", {{"text", "going somewhere else in the middle of this"}}), "");
    CHECK(b.until(5000, [&] { return yours(b).size() > words.size() + cut.size() + 5; }));
    CHECK_EQ(b.display.listen("tune", {{"hz", 14'075'000}}), "");
    const std::string moved = yours(b);
    wait_for(b.loop, 600);
    CHECK_EQ(yours(b), moved);
    CHECK(b.all().ends_with("-- 14.075 MHz --|"));

    // Nothing that could be sent.
    b.open("rtty");
    b.display.told.clear();
    CHECK_EQ(b.display.send("test_say", {{"text", "~~~"}}), "");
    CHECK(b.until(3000, [&] { return !b.display.told.empty(); }));
    CHECK_EQ(b.display.told[0], "There is nothing in it that this mode can send.");
    CHECK_EQ(yours(b), moved);
    b.open("rtty", "weather");
    b.display.told.clear();
    CHECK_EQ(b.display.send("test_say", {{"text", "CQ"}}), "");
    CHECK(b.until(3000, [&] { return !b.display.told.empty(); }));
    CHECK_EQ(b.radio.count("start"), 3);
}
}  // namespace

int main(int argc, char** argv) {
    const std::vector<std::pair<std::string, void (*)()>> all{
        {"the_modes", the_modes}, {"heard", heard}, {"the_squelch", the_squelch}, {"sent", sent}};
    for (const auto& [name, test] : all) {
        if (argc > 1 && name != argv[1]) continue;
        std::fprintf(stderr, "---- %s\n", name.c_str());
        test();
    }
    return checks_failed();
}
