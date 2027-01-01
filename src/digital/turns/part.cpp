// The modes with turns: FT8, FT4, FT2, JS8 and WSPR. Their readers and senders, WSPR's spots and its beacon,
// who is on the mark, and a free place in the sound.
#include <algorithm>
#include <cmath>
#include <thread>
#include <utility>

#include "beacon.hpp"
#include "common/mcp.hpp"
#include "digital/digital.hpp"
#include "js8_reader.hpp"
#include "js8_sender.hpp"
#include "js8_speeds.hpp"
#include "neighbours.hpp"
#include "places.hpp"
#include "quiet.hpp"
#include "spots.hpp"
#include "wsjt_reader.hpp"
#include "wsjt_sender.hpp"

namespace ox::digital {
namespace {
constexpr int usual_every = 5, rarest = 10;

// Listens along with a reader, for a free place.
class Along : public Reader {
public:
    Along(std::unique_ptr<Reader> reader, Quiet& quiet, Neighbours& neighbours)
        : reader_(std::move(reader)), quiet_(quiet), neighbours_(neighbours) {}
    void hear(const Sound& piece) override {
        quiet_.hear(piece);
        reader_->hear(piece);
    }
    void moved() override {
        quiet_.moved();
        neighbours_.moved();
        reader_->moved();
    }
    void mark(float hz) override { reader_->mark(hz); }
    void talking_to(const std::string& call) override {
        neighbours_.talking_to(call);
        reader_->talking_to(call);
    }

private:
    std::unique_ptr<Reader> reader_;
    Quiet& quiet_;
    Neighbours& neighbours_;
};

class Turning : public Part {
public:
    explicit Turning(Digital& digital)
        : digital_(digital),
          spots_(digital),
          beacon_(digital.loop(), digital.clock(), [this](const Turn& t) { send_beacon(t); }) {
        digital.service().look("spots", [this](const json&, const Caller&) { return spots(); });
        digital.service().send("beacon", [this](const json& a, const Caller& c) -> json {
            beacon(a, c);
            return nullptr;
        });
    }

    std::vector<Mode> modes() override;

    void opened() override {
        const Open& o = *digital_.open_now();
        if (!has_turns(o)) return;
        quiet_.follow(o.kind->turn_s);
        neighbours_.follow(o.kind->width_hz, o.kind->turn_s, digital_.me().call);
        finds_place_ = o.by == "person" && finds_its_own(o);
        found_hz_ = o.mark_hz;
        certain_ = false;
    }
    void moved() override {
        const Open& o = *digital_.open_now();
        finds_place_ = o.by == "person" && finds_its_own(o);
        found_hz_ = o.mark_hz;
        certain_ = false;
        // Nobody pressed for this frequency, and the antenna may be for another band.
        if (beacon_.every()) {
            beacon_.stop();
            digital_.tell("The frequency changed, so WSPR stopped sending.");
        }
        tell_spots();
    }
    void turn(const Turn& t) override {
        beacon_.turn(t);
        if (has_turns(*digital_.open_now())) keep_mark_free();
    }
    void read(const Row& row) override {
        if (!has_turns(*digital_.open_now())) return;
        neighbours_.read(row);
        if (digital_.open_now()->mode->name == "wspr") spots_.read(row);
        digital_.changed();  // mark_busy
    }
    void sent(bool whole) override {
        if (!beacon_.every()) return;
        const auto now = digital_.turn_now();
        whole || !now ? beacon_.sent() : beacon_.missed(*now);
        tell_spots();
    }
    void stopped() override {
        if (!beacon_.every()) return;
        beacon_.stop();
        tell_spots();
    }
    bool armed() const override { return beacon_.every(); }

    std::optional<bool> busy(float mark_hz) const override {
        const Open& o = *digital_.open_now();
        const auto turn = digital_.turn_now();
        if (!has_turns(o) || !turn) return {};
        return neighbours_.on(mark_hz, turn->begins);
    }
    std::optional<float> quiet_spot() const override;

private:
    // The other parts have no modes with turns.
    static bool has_turns(const Open& o) { return o.kind->turn_s > 0; }
    static bool finds_its_own(const Open& o) {
        return o.mode->name == "ft8" || o.mode->name == "ft4" || o.mode->name == "ft2";
    }

    std::function<std::unique_ptr<Reader>(const Start&)> reads(WsjtMode mode) {
        return [this, mode = std::move(mode)](const Start& s) {
            return std::make_unique<Along>(wsjt_reader(s, mode), quiet_, neighbours_);
        };
    }

    // ---- The mark, in FT8, FT4 and FT2

    void keep_mark_free();

    // ---- WSPR

    json spots() const {
        json j{{"spots", spots_.newest_first()},
               {"send_every", beacon_.every()},
               {"next_time", nullptr},
               {"every", digital_.kept().get("turns.every", usual_every)}};
        if (const auto time = beacon_.next_time()) j["next_time"] = *time;
        return j;
    }
    void tell_spots() { digital_.service().changed("spots"); }

    void beacon(const json& args, const Caller& caller) {
        not_from_mcp(caller);
        const int every = args.at("every").get<int>();
        if (every == 0) return digital_.stop();
        if (every < 2 || every > rarest) throw Refused("WSPR sends in one turn of 2 to 10.");
        const Open* open = digital_.open_now();
        if (!open || open->mode->name != "wspr") throw Refused("Open WSPR first.");
        digital_.asked_by(args, caller);
        digital_.kept().set("turns.every", every);
        beacon_.start(every, digital_.turn_now().value());
        digital_.changed();
        tell_spots();
    }

    void send_beacon(const Turn& t) {
        const Me me = digital_.me();
        const bool second = std::exchange(second_, !second_);
        digital_.send({beacon_text(me.call, me.grid, digital_.watts(), second), ""}, t.begins);
    }

    Digital& digital_;
    Quiet quiet_;
    Neighbours neighbours_;
    Spots spots_;
    Beacon beacon_;
    bool second_ = false;  // of the two messages that some callsigns need

    bool finds_place_ = false;  // until the person moves the mark
    float found_hz_ = 0;        // where we put it, or found it
    bool certain_ = false;      // it's a place that was free for two turns
    bool warned_ = false;
};

std::vector<Mode> Turning::modes() {
    std::vector<Mode> all;
    const auto add = [&](const char* name, const char* label, std::vector<Kind> kinds) -> Mode& {
        Mode m;
        m.name = name;
        m.label = label;
        m.kinds = std::move(kinds);
        m.places = [name = m.name](const std::string&, int) { return places_of(name); };
        all.push_back(std::move(m));
        return all.back();
    };

    Mode& ft8 = add("ft8", "FT8", {{"", 50, 15, 0.5, 1.5}});
    ft8.reader = reads({.name = "FT8", .turn_s = 15, .wanted_s = 14.4, .looks = {2}});
    ft8.sender = [](const Start& s) { return wsjt_sender(s, "FT8"); };

    // The decoder begins when it has 72,576 samples of FT4.
    Mode& ft4 = add("ft4", "FT4", {{"", 90, 7.5, 0.3, 1.0}});
    ft4.reader = reads({.name = "FT4", .turn_s = 7.5, .wanted_s = 6.048, .looks = {1, 3}});
    ft4.sender = [](const Start& s) { return wsjt_sender(s, "FT4"); };

    Mode& ft2 = add("ft2", "FT2", {{"", 170, 3.75, 0.15, 0.5}});
    // Many answer in FT2 as soon as they have read the turn before, and so begin up to a second late.
    ft2.reader = reads(
        {.name = "FT4", .turn_s = 3.75, .wanted_s = 3.024, .looks = {1, 3}, .later_s = 0.35, .slower = 2});
    ft2.sender = [](const Start& s) { return wsjt_sender(s, "FT4", 2); };

    std::vector<Kind> speeds;
    for (const Js8Speed& s : js8_speeds)
        speeds.push_back({s.name, s.width_hz(), static_cast<double>(s.turn_s), s.starts_s, 0.1 * s.turn_s});
    Mode& js8 = add("js8", "JS8", speeds);
    js8.reader = [this](const Start& s) {
        return std::make_unique<Along>(js8_reader(s), quiet_, neighbours_);
    };
    js8.sender = js8_sender;

    Mode& wspr = add("wspr", "WSPR", {{"", 6, 120, 1, 3}});
    wspr.low_hz = 1400;
    wspr.high_hz = 1600;
    wspr.watts = 0.2;
    wspr.own_watts = true;
    wspr.needs_grid = true;
    // One of the radio's four cores stays free for whatever shows, sounds and moves.
    const int cores = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 1, 1, 3);
    wspr.reader = reads({.name = "WSPR",
                         .turn_s = 120,
                         .wanted_s = 114,
                         .looks = {3},
                         .step_s = 0.63,
                         .cores = cores,
                         .low_hz = 1400,
                         .high_hz = 1600});
    wspr.sender = [](const Start& s) { return wsjt_sender(s, "WSPR"); };
    return all;
}

std::optional<float> Turning::quiet_spot() const {
    const Open* o = digital_.open_now();
    if (!o || !has_turns(*o)) return {};
    if (o->mode->name == "wspr") return quiet_.place(o->kind->width_hz, 1410, 1590);
    return quiet_.place(o->kind->width_hz, 300, 2700);
}

// At the beginning of each turn.
void Turning::keep_mark_free() {
    const Open& o = *digital_.open_now();
    if (o.by != "person" || !finds_its_own(o)) return;
    if (o.mark_hz != found_hz_) finds_place_ = false;  // the person turned the knob
    const bool taken = busy(o.mark_hz).value_or(false);
    if (!finds_place_) {
        if (taken && !warned_)
            digital_.tell("Someone else is on your spot. Turn the big knob to move.", "warn");
        warned_ = taken;
        return;
    }
    if (neighbours_.talking() || digital_.sending() || (certain_ && !taken)) return;
    const auto free = quiet_spot();
    if (!free) return;
    digital_.mark(*free);
    found_hz_ = digital_.open_now()->mark_hz;
    certain_ = quiet_.certain();
}
}  // namespace

std::unique_ptr<Part> turns_part(Digital& digital) {
    return std::make_unique<Turning>(digital);
}
}  // namespace ox::digital
