#pragma once
// Digital with made-up modes. Nothing listens in them: the test says what is heard. They
// have the real names, as contacts goes by those, and turns of 2 s.
#include <algorithm>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "digital/digital.hpp"
#include "digital/tests/pretend.hpp"

namespace ox::digital {
constexpr double turn_s = 2;

struct Air : Part {
    struct Deaf : Reader {
        void hear(const Sound&) override {}
    };
    // A fifth of a second for each message. JS8 needs two turns for a long one.
    struct Maker : Sender {
        explicit Maker(bool in_parts) : in_parts(in_parts) {}
        void make(const Message& m, Ready ready, No) override {
            const std::vector<float> sound(rate / 5, 0.1F);
            const size_t part = in_parts && m.text.size() > 20 ? 14 : m.text.size();
            std::vector<Wave> waves{{(in_parts ? "Q0ABC: " : "") + m.text.substr(0, part), sound}};
            if (part < m.text.size()) waves.push_back({m.text.substr(part), sound});
            ready(waves);
        }
        bool in_parts;
    };

    explicit Air(Digital& d) : digital(d) {}
    std::vector<Mode> modes() override {
        const auto mode = [this](const std::string& name, const std::string& label, std::vector<Kind> kinds) {
            Mode m;
            m.name = name;
            m.label = label;
            m.kinds = std::move(kinds);
            m.places = [](const std::string&, int) {
                return std::vector<Place>{{"40m", 7'074'000}, {"20m", 14'074'000}};
            };
            m.reader = [this](const Start& s) {
                finds = s.finds;
                return std::make_unique<Deaf>();
            };
            m.sender = [name](const Start&) { return std::make_unique<Maker>(name == "js8"); };
            return m;
        };
        return {mode("ft8", "FT8", {{"", 50, turn_s, 0.3, 1}}), mode("psk31", "PSK31", {{"", 31}}),
                mode("sstv", "SSTV", {{"", 0}}),
                mode("js8", "JS8", {{"normal", 50, turn_s, 0.3, 1}, {"fast", 80, turn_s, 0.3, 1}})};
    }
    void sending(const Wave& w) override { sent_texts.push_back(w.text); }
    void sent(bool whole) override { ended += whole; }

    Digital& digital;
    Finds finds;
    std::vector<std::string> sent_texts;
    int ended = 0;
};

struct Books {
    explicit Books(Loop& loop) : bus(loop), logbook(bus, "Logbook"), stations(bus, "Stations") {
        logbook.look("contacts", [this](const json& a, const Caller&) {
            json rows = json::array();
            for (auto c = contacts.rbegin(); c != contacts.rend(); ++c)
                if (!a.contains("search") || (*c)["call"] == a["search"]) rows.push_back(*c);
            return json{{"total", rows.size()}, {"contacts", rows}};
        });
        logbook.look("worked", [this](const json& a, const Caller&) {
            json all = json::object();
            for (const json& one : a.at("calls")) {
                bool here = false;
                for (const json& c : contacts) here |= c["call"] == one["call"] && c["mode"] == a["mode"];
                all[one["call"].get<std::string>()] = {{"times", here ? 1 : 0},
                                                       {"last", here ? json(1'000'000) : json()},
                                                       {"here", here},
                                                       {"new_country", one["call"] == "Q9NEW"}};
            }
            return all;
        });
        logbook.listen("heard_add", [this](const json& a, const Caller&) {
            for (const json& h : a) heard.push_back(h);
            return json(a.size());
        });
        logbook.change("contact_add", [this](const json& a, const Caller&) -> json {
            if (!refuses.empty()) throw Refused(refuses);
            json c = a;
            c["id"] = contacts.size() + 1;
            c["band"] = "20m";
            contacts.push_back(c);
            logbook.changed("contacts");
            return {{"id", c["id"]}};
        });
        logbook.change("contact_change", [this](const json& a, const Caller&) -> json {
            contacts.at(a.at("id").get<size_t>() - 1).update(a);
            logbook.changed("contacts");
            return nullptr;
        });
        stations.look("country_of", [](const json& a, const Caller&) {
            json all = json::array();
            for (const json& call : a.at("calls"))
                all.push_back({{"call", call},
                               {"prefix", "Q9"},
                               {"name", "Testland"},
                               {"iso", "TL"},
                               {"continent", "EU"},
                               {"lat", 50.0},
                               {"lon", 10.0}});
            return all;
        });
        stations.start();
    }
    Bus bus;
    Service logbook, stations;
    std::vector<json> contacts, heard;
    std::string refuses;
};

struct Table {
    Loop loop;
    PretendRadio radio{loop};
    PretendSettings settings{loop};
    Books books{loop};
    Person display{loop, "Display"};
    std::unique_ptr<Bus> bus;
    std::unique_ptr<Digital> digital;
    Air* air = nullptr;

    explicit Table(const json& kept = nullptr) {
        settings.kept = kept;
        settings.values["me.name"] = "Ada";
        radio.me.start();
        settings.me.start();
        start();
    }
    void start() {
        digital.reset();
        bus = std::make_unique<Bus>(loop);
        digital = std::make_unique<Digital>(*bus);
        auto a = std::make_unique<Air>(*digital);
        air = a.get();
        digital->add(std::move(a));
        CHECK(wait_for(loop, 5000, [&] {
            std::optional<bool> ok;
            display.digital->look("state", json::object(), [&](const Answer& answer) { ok = answer.ok; });
            wait_for(loop, 1000, [&] { return ok.has_value(); });
            return ok.value_or(false);
        }));
    }
    void open(const std::string& mode, const std::string& kind = "") {
        CHECK_EQ(display.listen("open", {{"mode", mode}, {"kind", kind}}), "");
        CHECK(wait_for(loop, 3000, [&] { return digital->radio().value("mode", "").ends_with("-d"); }));
        rest(60);
    }
    void rest(int ms) { wait_for(loop, ms); }
    bool until(int ms, const std::function<bool()>& fn) { return wait_for(loop, ms, fn); }
    double now() const { return digital->clock().now(); }
    // Waits until so far into the next turn.
    void next_turn(double into = 0.05) {
        const double then = turn_at(now(), turn_s).ends() + into;
        rest(static_cast<int>((then - now()) * 1000));
    }
    // To the moment when a message of the next turn has been read.
    void next_heard() { next_turn(1.6); }
    // What is read, near the end of the turn it was sent in or just after it.
    void hears(const std::string& text, float snr = -12) {
        Row r;
        r.time = turn_at(now() - turn_s / 2, turn_s).begins;
        r.text = text;
        r.snr_db = snr;
        r.hz = 1000;
        r.speed = "normal";
        air->finds.row(r);
    }
    void reads(const std::string& text, const std::vector<std::string>& calls) {
        air->finds.words({now(), text, calls});
    }
    const std::vector<std::string>& sent() const { return air->sent_texts; }
    std::string all_sent() const {
        std::string all;
        for (const std::string& text : sent()) all += (all.empty() ? "" : " | ") + text;
        return all;
    }
    bool was_sent(const std::string& text) const {
        return std::count(sent().begin(), sent().end(), text) > 0;
    }
    bool was_told(const std::string& text) const {
        return std::count(display.told.begin(), display.told.end(), text) > 0;
    }
    json row(const std::string& call) {
        for (const json& r : display.look("rows"))
            if (r["call"] == call) return r;
        return json::object();
    }
};

// All of them, or the one that is named.
inline int run_all(const std::vector<std::pair<std::string, void (*)()>>& all, int argc, char** argv) {
    for (const auto& [name, test] : all) {
        if (argc > 1 && name != argv[1]) continue;
        const auto began = Steady::now();
        const int before = check_failures;
        test();
        std::fprintf(stderr, "%s %s, %.1f s\n", check_failures == before ? "ok  " : "BAD ", name.c_str(),
                     std::chrono::duration<double>(Steady::now() - began).count());
    }
    return checks_failed();
}
}  // namespace ox::digital
