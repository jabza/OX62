#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <span>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "../display.hpp"
#include "../frame.hpp"
#include "../letters.hpp"
#include "../list.hpp"
#include "../long_look.hpp"
#include "../moment.hpp"
#include "../moving_line.hpp"
#include "../words.hpp"
#include "broadcast_lines.hpp"
#include "keyboard.hpp"
#include "save_memory.hpp"
#include "screens.hpp"

namespace ox {
namespace {
using namespace broadcasts;

// What a button steps through: its name for Stations and for Settings, and the words for it.
struct Step {
    const char *id, *words;
};
using Steps = std::span<const Step>;
constexpr Step lists[]{{"local", "Local"},     {"global", "Global"},     {"countries", "Countries"},
                       {"special", "Special"}, {"aircraft", "Aircraft"}, {"search", "Search"}};
constexpr Step around_you[]{{"all", "All"}, {"fm", "FM"}, {"am", "AM"}};
constexpr Step of_the_world[]{{"all", "All"}, {"mw", "Medium wave"}, {"sw", "Shortwave"}};
constexpr Step everywhere[]{{"all", "All"}, {"fm", "FM"}, {"mw", "Medium wave"}, {"sw", "Shortwave"}};
constexpr Step areas[]{{"europe", "Europe"}, {"africa", "Africa"},     {"americas", "Americas"},
                       {"asia", "Asia"},     {"airlines", "Airlines"}, {"all", "All"}};

const Step* step(Steps steps, const std::string& id) {
    const auto it = std::find_if(steps.begin(), steps.end(), [&](const Step& s) { return id == s.id; });
    return it == steps.end() ? nullptr : &*it;
}
std::string words_of(Steps steps, const std::string& id) {
    const Step* now = step(steps, id);
    return now ? tr(now->words) : id;
}
std::string after(Steps steps, const std::string& id) {
    const Step* now = step(steps, id);
    return now && now != &steps.back() ? now[1].id : steps.front().id;
}

// The one chosen on a level, to find it again: the row itself, or at least the same station.
struct Chosen {
    std::string key, id;
};
// How far inside a list you are, and what was chosen on each of its levels.
struct Path {
    Inside group, station;  // a country or a kind, and a station
    std::map<Level, Chosen> chosen;
};

// Kept until the radio is switched off. The first ones also for good, by Settings.
struct Session {
    std::string list = "local", local_part = "all", global_part = "all";
    std::string area;  // nothing yet: the one you're in
    bool on_air = true, by_kind = false;
    bool known = false;  // Settings has said what was kept
    std::map<std::string, Path> paths;
    struct Search {
        std::string words, part = "all";
    } search;  // until the app is closed
} session;

void take_kept(const json& kept) {
    const auto take = [&](const char* name, Steps steps, std::string& to) {
        if (const std::string value = field(kept, name, ""); step(steps, value)) to = value;
    };
    take("list", lists, session.list);
    if (session.list == "global" && field(kept, "by_country", false))
        session.list = "countries";  // as it was
    take("local_part", around_you, session.local_part);
    take("global_part", of_the_world, session.global_part);
    take("area", areas, session.area);
    session.on_air = field(kept, "on_air", session.on_air);
    session.by_kind = field(kept, "by_kind", session.by_kind);
    session.known = true;
}

class Broadcasts : public Screen {
    using Line = broadcasts::Line;  // not one of the spectrum

public:
    Broadcasts(Display& d, const std::string& at) : Screen(d, {"broadcasts"}), frame_(root), second_(root) {
        if (step(lists, at)) at_ = at;
        if (session.known)
            begin();
        else
            kept_.emplace(
                d.services, "Settings", "kept", [this] { changed(); }, json{{"name", "display.broadcasts"}});
    }
    ~Broadcasts() override {
        session.search = {};
        session.paths.erase("search");
    }

    void update() override {
        updated_ = now_ms();
        if (!session.known) wait_for_settings();
        if (session.known) ask_by_itself();
        const Level now = level();
        if (!list_ || now != shown_) {
            list_.reset();
            list_.emplace(root, columns(now), app_box(two_lines(now)));
            list_->keep_in_the_middle();
            shown_ = now;
        }
        const auto [what, help] = nothing();
        list_->empty(what, help, boxed() ? 1 : 0);
        list_->choose(chosen_);
        list_->show(int(lines_.size()), [this](int i) { return row(i); }, of_);
        chosen_ = std::max(list_->chosen(), 0);
        remember();
        show_words(now);
    }

    Buttons buttons() override {
        const Level now = level();
        Button first(tr("List"), words_of(lists, session.list), [this](const Press&) {
            session.list = after(lists, session.list);
            keep();
            open_list();
            if (searching()) type_words();
        });
        if (inside()) first = Button(tr("Back"), "", [this](const Press&) { go_back(); });

        // The one in the middle is always what's chosen.
        if (now == Level::aircraft) return {first, area(), {}, scan(), memory()};
        if (session.list == "special") return {first, no_filter(), {}, view(), memory()};
        return {first, filter(), {}, show(), memory()};
    }

    std::optional<Button> choice() override {
        if (on_box()) return Button(tr("Type"), "", [this](const Press&) { type_words(); });
        const Line* line = chosen();
        const Level now = level();
        if (!line) {
            const bool opens = now == Level::countries || now == Level::kinds;
            return Button(opens ? tr("Open") : tr("Listen to"), "", {}).cannot(nothing_here());
        }
        if (line->inside.what != Inside::What::nothing)
            return Button(tr("Open"), line->inside.says, [this](const Press&) { open_chosen(); });
        const Dial dial = line->dials.empty() ? Dial() : line->dials[size_t(line->dial)];
        return Button(tr("Listen to"), dial_words(dial.hz), [this, dial](const Press&) {
            listen("Radio", "tune", {{"hz", dial.hz}, {"mode", dial.mode}});
        });
    }

    bool turn(const Turn& turn) override {
        if (!list_ || (turn.knob != Knob::outer && turn.knob != Knob::inner)) return false;
        beginning_ = false;
        if (turn.knob == Knob::inner) return change_frequency(turn.clicks);
        const bool moved = list_->turn(turn);
        go_to(std::max(list_->chosen(), 0));
        return moved;
    }

    bool press(const Press& press) override {
        if (press.key == Key::escape && inside()) {
            go_back();
            return true;
        }
        std::string& words = session.search.words;
        if (!on_box() || words.empty()) return false;
        if (press.key == Key::enter) {
            go(Begin::found);
            return true;
        }
        if (press.key != Key::erase) return false;
        words.resize(place_of_letter(words, letters_in(words) - 1));
        return typed();
    }

    // With a real keyboard you just type, whichever list you're in.
    bool type(char32_t letter) override {
        if (!session.known || letter < ' ' || letter == 0x7f) return false;
        if (session.list != "search" || inside()) {
            session.list = "search";
            keep();
            session.paths.erase("search");
            go(Begin::first);
        }
        go_to(0);
        std::string& words = session.search.words;
        if (letters_in(words) < most_letters && (letter != ' ' || !words.empty())) words += to_text(letter);
        return typed();
    }

    // While it waits for an answer or for another letter, it has to look again.
    bool moves() const override { return second_.moves() || ((!read_ || typed_at_) && now_ms() != updated_); }

private:
    static constexpr int most_letters = 40;
    static constexpr uint32_t waits_ms = 300;         // before it says that it's waiting
    static constexpr uint32_t still_typing_ms = 250;  // after the last letter, before it's asked

    // ---- where you are

    Path& here() const { return session.paths[session.list]; }
    bool searching() const { return session.list == "search"; }
    bool inside() const { return !here().group.id.empty() || !here().station.id.empty(); }
    Level level() const {
        const Path& path = here();
        if (!path.station.id.empty()) return Level::frequencies;
        if (session.list == "local") return Level::local;
        if (session.list == "aircraft") return Level::aircraft;
        const bool in_group = !path.group.id.empty();
        if (session.list == "countries") return in_group ? Level::country : Level::countries;
        if (session.list == "special")
            return in_group ? Level::kind : session.by_kind ? Level::kinds : Level::special;
        return Level::stations;
    }
    // Search has a filter of its own, which goes with its words.
    std::string& part() const {
        return searching()               ? session.search.part
               : session.list == "local" ? session.local_part
                                         : session.global_part;
    }
    // Without the time of day nobody knows what's on.
    bool clock_set() const {
        const Look& clock = display.known.clock;
        return !clock.known() || !(*clock).contains("set_by") || !clock["set_by"].is_null();
    }
    bool only_on_air() const { return session.on_air && clock_set(); }

    void wait_for_settings() {
        if (!kept_->known() && now_ms() - since_ < 2000) return;
        take_kept(**kept_);
        first_time_ = at_.empty() && field(**kept_, "list", "").empty();
        begin();
    }
    void begin() {
        if (!at_.empty()) session.list = at_;
        open_list();
    }
    // Holding APP opens it for the station the radio is on, and a filter from before may hide that one.
    void look_wider() {
        const bool there = std::exchange(at_, "") == session.list && session.list != "special";
        const bool station = display.known.here.get("kind", "band") != "band";
        std::string& narrow = session.list == "aircraft" ? session.area : part();
        if (!there || !station || narrow == "all" || tuned_row() >= 0) return;
        narrow = "all";
        go(Begin::tuned);
    }
    // The lists of what's on now have new rows at the top each time.
    void open_list() {
        go(level() == Level::special || (searching() && !inside()) ? Begin::first : Begin::tuned);
    }
    void keep() {
        if (!session.known) return;  // it would forget what it doesn't know yet
        change("Settings", "keep",
               {{"name", "display.broadcasts"},
                {"value",
                 {{"list", session.list},
                  {"local_part", session.local_part},
                  {"global_part", session.global_part},
                  {"area", session.area},
                  {"on_air", session.on_air},
                  {"by_kind", session.by_kind}}}});
    }

    void open_chosen() {
        const Line* line = chosen();
        if (!line) return;
        const Inside inside = line->inside;
        const int64_t shown = line->dials.empty() ? 0 : line->dials[size_t(line->dial)].hz;
        (inside.what == Inside::What::station ? here().station : here().group) = inside;
        go(Begin::tuned);
        wanted_hz_ = shown;
    }
    void go_back() {
        Path& path = here();
        // Not (a ? b : c) = {}: GCC, 13 and 16 alike, makes c zeros instead of empty strings, and Display
        // ends when one of them is used again.
        Inside& left = path.station.id.empty() ? path.group : path.station;
        left = {};
        go(Begin::left);
    }

    // ---- asking Stations

    struct Question {
        std::string what;
        json args = json::object();
        const char *rows = "", *from = "";  // for a long list: LongLook has the same two
    };
    Question question() const {
        const json part = this->part(), on_air = only_on_air();
        const std::string& group = here().group.id;
        switch (level()) {
            case Level::local:
                return {"local", {{"part", part}, {"on_air", on_air}}};
            case Level::frequencies: {
                json args{{"id", here().station.id}, {"on", "any"}};
                if (session.list != "special") {
                    if (only_on_air()) args["on"] = "now";
                    if (part == "mw" || part == "sw") args["part"] = part;
                }
                return {"station", std::move(args)};
            }
            case Level::special:
                return {"special", {{"view", "guide"}}};
            case Level::kinds:
                return {"special", {{"view", "kinds"}}};
            case Level::kind:
                return {"special", {{"view", "kinds"}, {"kind", group}}};
            case Level::aircraft:
                return {"aircraft", session.area.empty() ? json::object() : json{{"area", session.area}}};
            default:
                break;
        }
        if (searching()) return {"find", find_args(only_on_air()), "rows", "skip"};
        if (level() == Level::countries) return {"countries", {{"part", part}, {"on_air", on_air}}};
        json args{{"part", part}, {"on_air", on_air}};
        if (!group.empty()) args["country"] = group;
        return {"global", std::move(args), "stations", "from"};
    }
    json find_args(bool now) const {
        json args{{"text", session.search.words},
                  {"kinds", {"local", "broadcast", "utility", "volmet", "special", "aircraft"}},
                  {"on", now ? "now" : "any"}};
        const std::string& part = session.search.part;
        if (part != "all") {
            args["from"] = part == "fm" ? 87'500'000 : part == "mw" ? 525'000 : 1'705'001;
            args["to"] = part == "fm" ? 108'000'000 : part == "mw" ? 1'705'000 : 30'000'000;
        }
        return args;
    }

    enum class Begin {
        tuned,  // on the row the radio is on, or else the one that was left
        left,
        first,
        found  // the first one that was found: under the box
    };
    // Another list, or another level of it.
    void go(Begin how) {
        lines_ = level() == Level::stations && searching() ? with_box({}) : Lines();
        data_ = nullptr;
        chosen_ = total_ = 0;
        picked_hz_ = wanted_hz_ = 0;
        read_ = false;
        beginning_ = true;
        begin_ = how;
        since_ = now_ms();
        ask();
    }
    // Other rows of the same list. Those that are there stay until the answer comes.
    void ask() {
        typed_at_ = 0;
        clock_was_set_ = clock_set();
        minute_ = utc_now() / 60;
        answer_.reset();
        long_.reset();
        elsewhere_.reset();
        if (!searching()) {
            bars_.reset();
            text_.reset();
        } else if (!bars_) {
            bars_.emplace(
                display.services, "Stations", "local", [this] { take_bars(); }, json{{"part", "all"}});
        }
        Question ask = question();
        asked_ = ask.what + ask.args.dump();
        if (searching() && !inside() && session.search.words.empty()) {
            data_ = nullptr;
            settle();
        } else if (*ask.rows) {
            long_.emplace(display.services, "Stations", ask.what, std::move(ask.args), ask.rows, ask.from,
                          [this] {
                              data_ = long_->take();
                              settle();
                          });
        } else {
            answer_.emplace(
                display.services, "Stations", ask.what,
                [this] {
                    data_ = **answer_;
                    settle();
                },
                std::move(ask.args));
        }
        changed();
    }
    bool all_here() const { return !long_ || long_->whole(); }

    void ask_by_itself() {
        if (!at_.empty() && read_ && all_here()) look_wider();
        // It begins with what's near you, unless nothing is.
        if (read_ && std::exchange(first_time_, false) && session.list == "local" && lines_.empty()) {
            session.list = "global";
            open_list();
        }
        if (typed_at_ && now_ms() - typed_at_ >= still_typing_ms) ask();
        if (clock_set() != clock_was_set_) ask();
        // Stations tells when most lists have changed, but not these two. It needs a second for the new
        // minute.
        const std::time_t now = utc_now();
        if (now / 60 == minute_ || now % 60 < 2) return;
        minute_ = now / 60;
        if (searching() && long_) long_->again();
        if (level() == Level::frequencies && answer_) answer_->again();
    }

    void take_bars() {
        strengths_.clear();
        const json& all = (*bars_)["stations"];
        if (all.is_array())
            for (const json& one : all) strengths_[field(one, "hz", int64_t(0))] = field(one, "bars", 1);
        if (read_ && !data_.is_null()) settle();
    }

    // ---- the rows

    Lines made() const {
        const std::time_t now = utc_now();
        const Level level = this->level();
        switch (level) {
            case Level::local:
                return local_lines(field(data_, "stations"));
            case Level::frequencies:
                return frequency_lines(data_, now);
            case Level::special:
            case Level::kind:
                return special_lines(field(data_, "stations"), level, now);
            case Level::kinds:
                return kind_lines(field(data_, "kinds"));
            case Level::aircraft:
                return aircraft_lines(field(data_, "families"));
            case Level::countries:
                return country_lines(field(data_, "countries"));
            case Level::country:
            case Level::stations:
                break;
        }
        Lines all = station_lines(data_);
        return searching() ? with_box(std::move(all)) : all;
    }
    static Lines with_box(Lines lines) {
        Line box;
        box.key = "box";
        lines.insert(lines.begin(), std::move(box));
        return lines;
    }

    // New rows. The chosen one stays chosen, and when it's gone the next one is.
    void settle() {
        const Lines old = std::exchange(lines_, made());
        of_ = asked_;
        read_ = true;
        total_ = long_ ? long_->total() : int(std::count_if(lines_.begin(), lines_.end(), counts));
        if (beginning_)
            choose_first();
        else
            keep_chosen(old);
        pick_again();
        if (searching() && long_ && lines_.size() < 2 && only_on_air() && !elsewhere_) {
            json any = find_args(false);
            any["max"] = 0;
            elsewhere_.emplace(display.services, "Stations", "find", [this] { changed(); }, std::move(any));
        }
        changed();
    }
    static bool counts(const Line& line) { return !line.row.heading && line.key != "box"; }

    void choose_first() {
        int row = -1;
        if (begin_ == Begin::tuned) row = tuned_row();
        if (row < 0 && wanted_hz_) row = row_with(wanted_hz_);
        if (row < 0 && (begin_ == Begin::tuned || begin_ == Begin::left)) row = left_row();
        if (row < 0) row = begin_ == Begin::found && lines_.size() > 1 ? 1 : 0;
        chosen_ = row;
        if (all_here()) beginning_ = false;
    }
    int row_with(int64_t hz) const {
        for (size_t i = 0; i < lines_.size(); ++i)
            for (const Dial& dial : lines_[i].dials)
                if (dial.hz == hz) return int(i);
        return -1;
    }
    int tuned_row() const {
        int any = -1;
        for (size_t i = 0; i < lines_.size(); ++i) {
            const Line& line = lines_[i];
            if (!line.dials.empty() && tuned(line.dials[size_t(line.dial)])) return int(i);
            if (any < 0 && tuned(line)) any = int(i);
        }
        return any;
    }
    int left_row() const {
        const auto it = here().chosen.find(level());
        if (it == here().chosen.end()) return -1;
        const Chosen& was = it->second;
        int same_station = -1;
        for (size_t i = 0; i < lines_.size(); ++i) {
            if (!counts(lines_[i])) continue;
            if (lines_[i].key == was.key) return int(i);
            if (same_station < 0 && !was.id.empty() && lines_[i].id == was.id) same_station = int(i);
        }
        return same_station;
    }
    void keep_chosen(const Lines& old) {
        std::unordered_map<std::string_view, int> rows;
        for (size_t i = 0; i < lines_.size(); ++i)
            if (!lines_[i].key.empty()) rows.emplace(lines_[i].key, int(i));
        for (size_t i = size_t(chosen_); i < old.size(); ++i)
            if (const auto it = rows.find(old[i].key); it != rows.end()) return void(chosen_ = it->second);
        chosen_ = std::clamp(chosen_, 0, std::max(int(lines_.size()) - 1, 0));
    }

    bool tuned(const Dial& dial) const {
        return same_place(dial.hz, display.known.radio.get("hz", int64_t(0)));
    }
    bool tuned(const Line& line) const {
        return std::any_of(line.dials.begin(), line.dials.end(), [this](const Dial& d) { return tuned(d); });
    }
    // Of thousands of stations only those that are looked at get their words.
    const Line& looked_at(size_t i) const {
        Line& line = lines_[i];
        if (line.row.cells.empty() && line.from) line = with_dial(line, -1, level(), utc_now(), strengths_);
        return line;
    }
    const Line* chosen() const {
        const auto i = size_t(chosen_);
        return i < lines_.size() && counts(lines_[i]) ? &looked_at(i) : nullptr;
    }
    bool boxed() const { return !lines_.empty() && lines_[0].key == "box"; }
    bool on_box() const { return boxed() && chosen_ == 0; }

    Row row(int i) const {
        if (i < 0 || i >= int(lines_.size())) return {};
        const Line& line = looked_at(size_t(i));
        if (line.key == "box") {
            const std::string& words = session.search.words;
            const Colour with = words.empty() ? Colour::text_dim : Colour::text;
            return {.cells = {tr("Search"), words.empty() ? tr("a name, a country or a frequency") : words},
                    .columns = {{28, Column::left, 70, Colour::text_head}, {104, Column::left, 660, with}},
                    .key = line.key};
        }
        Row row = line.row;
        row.near = tuned(line);
        row.key = line.key;
        if (!clock_set() && !row.heading && columns(shown_)[0].kind == Column::mark) row.cells[0].clear();
        return row;
    }

    void remember() {
        const Line* line = chosen();
        if (!line || beginning_) return;
        auto& chosen = here().chosen;
        const Level now = level();
        const Chosen one{line->key, line->id};
        chosen[now] = one;
        // The other view of Special begins on it as well.
        if (now == Level::special || now == Level::kind) {
            chosen[Level::special] = chosen[Level::kind] = one;
            chosen[Level::kinds] = {field(*line->from, "kind", ""), ""};
        }
    }

    void go_to(int row) {
        if (row == chosen_) return;
        beginning_ = false;
        drop_picked();
        chosen_ = row;
        changed();
    }

    // ---- which of its frequencies a row shows

    bool change_frequency(int clicks) {
        const Line* line = chosen();
        if (!line || line->dials.size() < 2) return false;
        const int count = int(line->dials.size()), next = ((line->dial + clicks) % count + count) % count;
        picked_hz_ = line->dials[size_t(next)].hz;
        show_dial(next);
        return true;
    }
    void show_dial(int dial) {
        Line& line = lines_[size_t(chosen_)];
        line = with_dial(line, dial, level(), utc_now(), strengths_);
        changed();
    }
    void drop_picked() {
        if (std::exchange(picked_hz_, 0) && chosen()) show_dial(-1);
    }
    // After the rows have changed. One that went off air is no longer among them.
    void pick_again() {
        const Line* line = picked_hz_ ? chosen() : nullptr;
        if (!line || line->dials.size() < 2) return void(picked_hz_ = 0);
        for (size_t i = 0; i < line->dials.size(); ++i)
            if (line->dials[i].hz == picked_hz_) return show_dial(int(i));
        picked_hz_ = 0;
    }

    // ---- searching

    void type_words() {
        TextWish wish;
        wish.title = tr("Search");
        wish.help = tr("A name, a country, a kind or a frequency");
        wish.text = session.search.words;
        wish.least = 0;
        wish.most = most_letters;
        wish.button = tr("Search");
        wish.done = [this](const std::string& words, const Press&) {
            session.search.words = words;
            here().station = {};
            go(words.empty() ? Begin::first : Begin::found);
        };
        ask_text(display, std::move(wish));
    }
    bool typed() {
        typed_at_ = std::max(now_ms(), 1u);
        changed();
        return true;
    }

    // ---- the words around the list

    void show_words(Level now) {
        const Line* line = chosen();
        const Path& path = here();
        FrameLook look;
        look.title = tr("Broadcasts");
        look.part = !path.station.id.empty() ? path.station.name
                    : !path.group.id.empty() ? path.group.name
                                             : words_of(lists, session.list);
        look.right = now == Level::local      ? display.known.place.get("grid", "")
                     : now == Level::aircraft ? tr("USB")
                     : !clock_set()           ? ""
                                              : tr("{1} UTC", {clock_words(utc_now())});
        if (now != Level::local && lists_.get("season_over", false)) look.warning = tr("Last season's times");
        if (now == Level::frequencies) look.headings = {{tr("UTC"), columns(now)[3].x}};
        look.two_lines = two_lines(now);
        look.status = now == Level::countries ? countries_words() : line ? line->status : "";
        look.count = count_words(now);
        frame_.show(std::move(look));

        const std::string own = line && searching() ? sentence(*line) : "";
        const bool heard = !own.empty() || (line && line->heard);
        const std::string second = !own.empty() ? own
                                   : !line || !two_lines(now) || (line->by_clock && !clock_set())
                                       ? ""
                                       : line->second;
        second_.show(second, heard ? Colour::text : Colour::text_dim);
    }
    // What you hear on a special station that was found: its row doesn't have it.
    std::string sentence(const Line& line) {
        if (!line.from || field(*line.from, "kind", "") != "special") return "";
        const json args{{"id", line.id}};
        if (text_)
            text_->ask(args);
        else
            text_.emplace(display.services, "Stations", "station", [this] { changed(); }, args);
        return text_->get("id", "") == line.id ? text_->get("text", "") : "";
    }
    std::string countries_words() const {
        const int stations = field(data_, "stations", 0);
        if (!read_ || lines_.empty()) return "";
        if (!only_on_air())
            return stations == 1 ? tr("1 station.") : tr("{1} stations.", {thousands(stations)});
        return stations == 1 ? tr("1 station on air now.")
                             : tr("{1} stations on air now.", {thousands(stations)});
    }
    std::string count_words(Level now) const {
        if (on_box()) return read_ && total_ ? tr("{1} found", {thousands(total_)}) : "";
        if (!chosen()) return "";
        const auto place = std::count_if(lines_.begin(), lines_.begin() + chosen_ + 1, counts);
        const std::string at = thousands(place), all = thousands(std::max<int64_t>(total_, place));
        if (now == Level::countries)
            return total_ == 1 ? tr("1 of 1 country") : tr("{1} of {2} countries", {at, all});
        if (now == Level::local || now == Level::country || (now == Level::stations && !searching()))
            return total_ == 1 ? tr("1 of 1 station") : tr("{1} of {2} stations", {at, all});
        return tr("{1} of {2}", {at, all});
    }

    static std::string nothing_here() { return tr("There's nothing here to choose."); }
    // In an empty list: what's missing, and what to do about it.
    std::pair<std::string, std::string> nothing() const {
        if (!read_) {
            if (now_ms() - since_ < waits_ms) return {};
            return {lists_.known() ? tr("Reading the stations...") : tr("Starting Broadcasts..."), ""};
        }
        if (searching() && boxed()) return nothing_found();
        if (session.list == "local") return nothing_local();
        const bool filtered = part() != "all" || only_on_air();
        if (session.list == "special" || session.list == "aircraft" || !filtered ||
            lists_.get("from", "") == "none")
            return {tr("There are no station lists on this radio."),
                    tr("Update gets them, in Settings, System, Updates.")};
        if (only_on_air()) return {tr("Nothing on air here now."), tr("Show, All has every time of day.")};
        return {tr("Nothing in this part of the dial."), tr("Turn Filter to All.")};
    }
    std::pair<std::string, std::string> nothing_found() const {
        if (session.search.words.empty()) return {};
        if (elsewhere_ && !elsewhere_->known()) return {};
        const int others = elsewhere_ ? elsewhere_->get("total", 0) : 0;
        if (others > 0)
            return {tr("None on air now."), others == 1 ? tr("1 is at another time.")
                                                        : tr("{1} are at other times.", {thousands(others)})};
        return {tr("Nothing found."), tr("Try fewer words.")};
    }
    std::pair<std::string, std::string> nothing_local() const {
        const std::string grid = field(data_, "grid", "");
        if (grid.empty())
            return {tr("Local needs to know where you are."),
                    tr("Choose your town first, in Settings, System, Grid square.")};
        if (!field(data_, "has_list", true))
            return {tr("No list of local stations for this country yet."),
                    tr("Global has the stations of the world.")};
        if (only_on_air() && field(data_, "part_time", false))
            return {tr("Nothing on air here now."), tr("Show, All has every time of day.")};
        const std::string& part = session.local_part;
        if (part == "all") return {tr("No station near enough to {1} to be heard.", {grid}), ""};
        return {tr("No {1} station near enough to {2} to be heard.", {words_of(around_you, part), grid}), ""};
    }

    // ---- the buttons

    Button filter() {
        const Steps steps = searching()               ? Steps(everywhere)
                            : session.list == "local" ? Steps(around_you)
                                                      : Steps(of_the_world);
        return Button(tr("Filter"), words_of(steps, part()), [this, steps](const Press&) {
            part() = after(steps, part());
            if (!searching()) keep();
            ask();
        });
    }
    static Button no_filter() {
        return Button(tr("Filter"), "", {}).cannot(tr("Special always shows them all."));
    }
    Button show() {
        Button out(tr("Show"), only_on_air() ? tr("On air") : tr("All"), [this](const Press&) {
            session.on_air = !session.on_air;
            keep();
            ask();
        });
        if (!clock_set()) out.cannot(tr("Set the clock first, in Settings, System."));
        if (session.list == "local" && !lines_.empty() && !field(data_, "part_time", true)) {
            out.value.clear();
            out.cannot(tr("They're all on air all day."));
        }
        return out;
    }
    Button view() {
        return Button(tr("View"), session.by_kind ? tr("Grouped") : tr("Scheduled"), [this](const Press&) {
            session.by_kind = !session.by_kind;
            here().group = here().station = {};
            keep();
            go(Begin::left);
        });
    }
    Button area() {
        const std::string now = !session.area.empty() ? session.area : field(data_, "area", "europe");
        return Button(tr("Area"), words_of(areas, now), [this, now](const Press&) {
            session.area = after(areas, now);
            keep();
            ask();
        });
    }
    Button scan() {
        if (!have_app("scanner")) return {};
        return Button(tr("Scan"), "", [this](const Press&) { display.open_app("scanner", "aircraft"); });
    }
    Button memory() {
        Button out(tr("Memory"), tr("Save"), [this](const Press&) { save(); });
        if (on_box()) return out.cannot(tr("Choose a station first."));
        if (level() == Level::kinds || level() == Level::countries)
            return out.cannot(tr("Open it and choose a station."));
        const Line* line = chosen();
        return line && !line->dials.empty() ? out : out.cannot(nothing_here());
    }
    // Where the radio is, when that's one of this station's frequencies, and otherwise the one the row shows.
    void save() {
        const Line* line = chosen();
        if (!line || line->dials.empty()) return;
        const auto& dials = line->dials;
        auto dial = dials.begin() + line->dial;
        if (!tuned(*dial) && !picked_hz_)
            if (const auto it =
                    std::find_if(dials.begin(), dials.end(), [this](const Dial& d) { return tuned(d); });
                it != dials.end())
                dial = it;
        save_memory(display, dial->hz, dial->mode, line->name);
    }

    AppFrame frame_;
    MovingLine second_;
    std::optional<List> list_;
    Level shown_ = Level::local;
    std::string at_;  // the list it was opened at, by its name

    Look lists_{display.services, "Stations", "lists", [this] { changed(); }};
    std::optional<Look> kept_, answer_, elsewhere_, bars_, text_;
    std::optional<LongLook> long_;  // or this one, for a list that can be long
    json data_;                     // the answer the rows are made of, and point into
    std::string asked_, of_;        // the question, and the one that this is the answer to
    std::time_t minute_ = 0;
    bool clock_was_set_ = true;
    Bars strengths_;

    mutable Lines lines_;
    int chosen_ = 0, total_ = 0;
    bool first_time_ = false;  // nothing was kept
    bool read_ = false, beginning_ = true;
    Begin begin_ = Begin::tuned;
    uint32_t since_ = now_ms(), updated_ = 0;
    int64_t picked_hz_ = 0, wanted_hz_ = 0;

    uint32_t typed_at_ = 0;  // when the last letter was typed that hasn't been asked for yet, or 0
};
}  // namespace

std::unique_ptr<Screen> make_broadcasts(Display& display, const std::string& at) {
    return std::make_unique<Broadcasts>(display, at);
}
}  // namespace ox
