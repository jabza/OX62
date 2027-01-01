#include "scanner.hpp"

#include <algorithm>
#include <utility>

#include "common/text.hpp"

namespace ox::scanner {
namespace {
constexpr Millis tell_again(200);

bool is_mcp(const Caller& c) {
    return c.user == "ox62-mcp";
}

std::vector<WatchRow> rows_from(const json& rows) {
    std::vector<WatchRow> out;
    for (const json& r : rows) {
        WatchRow row{.hz = r.at("hz").get<int64_t>(),
                     .mode = r.at("mode").get<std::string>(),
                     .name = plain_text(r.value("name", ""), "The name", 60)};
        if (std::any_of(out.begin(), out.end(), [&](const WatchRow& o) { return o.hz == row.hz; })) continue;
        out.push_back(std::move(row));
    }
    return out;
}
}  // namespace

Scanner::Scanner(Bus& bus)
    : loop_(bus.loop()),
      settings_(bus),
      receiver_(bus, settings_),
      around_(bus, [this] { scan_.around_changed(); }),
      kept_(bus,
            [this] {
                scan_.know_kept();
                tell("noise");
            }),
      scan_(bus, receiver_, settings_, kept_, around_,
            [this] {
                tell("state");
                tell("cb");
            }),
      birdies_(bus, receiver_,
               [this] {
                   tell("birdie_search");
                   tell("birdie_result");
               }),
      meter_(bus, receiver_, kept_, around_, [this] { tell("noise"); }),
      walk_(bus, receiver_, around_, [this] { tell("hunt"); }),
      watcher_(bus, receiver_, around_,
               [this] {
                   tell("watches");
                   tell("watch");
               }),
      service_(bus, "Scanner") {
    receiver_.on_state([this] { scan_.radio_changed(); });
    offer_looks();
    offer_scan();
    offer_noise();
    offer_watch();
    service_.start();
}

Scanner::~Scanner() {
    loop_.cancel(telling_);
}

void Scanner::tell(const std::string& what) {
    to_tell_.insert(what);
    if (telling_) return;
    telling_ = loop_.after(tell_again, [this] {
        telling_ = 0;
        for (const std::string& w : std::exchange(to_tell_, {})) service_.changed(w);
    });
}

// ---- Who goes first

void Scanner::not_over_a_person(const Caller& caller) const {
    const bool person = (scan_.is_open() && !scan_.by_mcp()) || (meter_.running() && !meter_.by_mcp()) ||
                        (walk_.running() && !walk_.by_mcp()) || birdies_.running();
    if (is_mcp(caller) && person) throw Refused("Someone is using this at the radio.");
}

// What runs ends when something else begins. But never the night of a Watch, or some minutes of searching.
void Scanner::make_way(const Caller& caller, const Job& for_this) {
    not_over_a_person(caller);
    if (watcher_.running()) throw Refused("Watch is running. Stop it first.");
    if (birdies_.running()) throw Refused("The search for birdies is running. Stop it first.");
    if (&for_this != &scan_) scan_.make_way();
    if (meter_.running() && (&for_this != &meter_ || meter_.by_mcp())) meter_.stop();
    if (walk_.running() && (&for_this != &walk_ || (walk_.by_mcp() && !is_mcp(caller)))) walk_.stop();
}

void Scanner::open(const Caller& caller) {
    not_over_a_person(caller);
    scan_.open(is_mcp(caller));
    if (open_.contains(caller.name)) return;
    open_[caller.name] = {is_mcp(caller),
                          service_.when_gone(caller, [this, name = caller.name] { close(name); })};
}

void Scanner::close(const std::string& caller) {
    const auto it = open_.find(caller);
    if (it == open_.end()) return;
    open_.erase(it);
    // What a person had is never left to MCP.
    const bool person = std::any_of(open_.begin(), open_.end(), [](const auto& o) { return !o.second.mcp; });
    if (open_.empty() || (!person && !scan_.by_mcp())) {
        open_.clear();
        scan_.close();
    }
}

// ---- The doors

void Scanner::offer_looks() {
    service_.look("state", [this](const json&, const Caller&) { return scan_.look(); });
    service_.look("cb", [this](const json&, const Caller&) { return scan_.cb(); });
    service_.look("birdie_search", [this](const json&, const Caller&) { return birdies_.look(); });
    service_.look("birdie_result", [this](const json&, const Caller&) { return birdies_.result(); });
    service_.look("noise", [this](const json&, const Caller&) { return meter_.look(); });
    service_.look("hunt", [this](const json&, const Caller&) { return walk_.look(); });
    service_.look("watches", [this](const json&, const Caller&) { return watcher_.list(); });
    service_.look("watch", [this](const json& a, const Caller&) { return watcher_.look(a.at("id")); });
}

void Scanner::offer_scan() {
    const auto add = [this](const char* action, std::function<void(const json&, const Caller&)> fn) {
        service_.listen(action, [this, fn](const json& a, const Caller& c) -> json {
            open(c);  // whoever asks for something has the app open
            fn(a, c);
            return nullptr;
        });
    };
    add("open", [](const json&, const Caller&) {});
    service_.listen("close", [this](const json&, const Caller& c) -> json {
        close(c.name);
        return nullptr;
    });
    add("list", [this](const json& a, const Caller&) {
        scan_.choose(a.at("name"), a.value("plan", ""), a.value("area", ""));
    });
    add("start", [this](const json&, const Caller& c) {
        make_way(c, scan_);
        scan_.start();
    });
    add("carry_on", [this](const json&, const Caller& c) {
        make_way(c, scan_);
        scan_.carry_on();
    });
    add("stop", [this](const json&, const Caller&) { scan_.stop(); });
    add("skip", [this](const json&, const Caller&) { scan_.skip(); });
    add("listen_to", [this](const json& a, const Caller& c) {
        make_way(c, scan_);
        scan_.listen_to(a.at("hz"));
    });
    add("ignore", [this](const json& a, const Caller&) { scan_.ignore(a.at("hz"), a.at("on")); });
    add("stop_level", [this](const json& a, const Caller&) { scan_.stop_level(a.at("level")); });
    add("wait", [this](const json& a, const Caller&) { scan_.wait(a.at("s")); });

    // It takes the radio for minutes and replaces a list, so it isn't where MCP is let in.
    service_.change("birdie_search", [this](const json& a, const Caller& c) -> json {
        if (!a.at("on").get<bool>()) {
            birdies_.stop();
        } else if (!birdies_.running()) {
            make_way(c, birdies_);
            birdies_.start(used_stretches(around_.region()));
        }
        return nullptr;
    });
}

// It ends with whoever it's for.
void Scanner::noise_for(const Caller& caller) {
    noise_gone_ = service_.when_gone(caller, [this] {
        meter_.stop();
        walk_.stop();
    });
}

void Scanner::offer_noise() {
    service_.listen("noise_measure", [this](const json&, const Caller& c) -> json {
        make_way(c, meter_);
        if (!meter_.running()) meter_.start(is_mcp(c));
        noise_for(c);
        return nullptr;
    });
    service_.listen("noise_keep", [this](const json&, const Caller& c) -> json {
        not_over_a_person(c);
        meter_.keep();
        return nullptr;
    });
    service_.listen("noise_stop", [this](const json&, const Caller& c) -> json {
        not_over_a_person(c);
        meter_.stop();
        walk_.stop();
        return nullptr;
    });
    service_.listen("hunt", [this](const json& a, const Caller& c) -> json {
        std::string band = a.value("band", "");
        if (band.empty()) band = meter_.worst();
        make_way(c, walk_);
        walk_.start(band, is_mcp(c));
        noise_for(c);
        return nullptr;
    });
    service_.listen("hunt_mark", [this](const json&, const Caller& c) -> json {
        not_over_a_person(c);
        walk_.mark();
        return nullptr;
    });
    service_.listen("hunt_clear", [this](const json&, const Caller& c) -> json {
        not_over_a_person(c);
        walk_.clear();
        return nullptr;
    });
}

void Scanner::offer_watch() {
    service_.listen("watch_start", [this](const json& a, const Caller& c) -> json {
        make_way(c, watcher_);
        return {{"id", watcher_.start(rows_from(a.at("rows")), a.value("until", int64_t{0}), is_mcp(c))}};
    });
    service_.listen("watch_stop", [this](const json& a, const Caller& c) -> json {
        const json w = watcher_.look(a.at("id"));
        if (is_mcp(c) && !w["by_mcp"])
            throw Refused("That watch was started at the radio, so only a person can stop it.");
        if (w["state"] == "running") watcher_.stop(is_mcp(c) ? "Stopped by MCP" : "Stopped by you");
        return nullptr;
    });
    service_.listen("watch_save", [this](const json& a, const Caller&) -> json {
        watcher_.save(a.at("id"), a.at("n"));
        return nullptr;
    });
    service_.change("watch_delete", [this](const json& a, const Caller&) -> json {
        watcher_.remove(a.at("id"), a.value("n", 0));
        return nullptr;
    });
}
}  // namespace ox::scanner
