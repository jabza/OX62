#include "broadcast_lines.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <utility>

#include "../words.hpp"

namespace ox::broadcasts {
namespace {
constexpr int hour_s = 3600, day_s = 86400;
constexpr std::time_t longest_s = 400LL * day_s;  // nothing is announced for later than that

std::string small(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    return text;
}

Dial dial_of(const json& f) {
    return {field(f, "hz", int64_t(0)), field(f, "mode", "")};
}

// One of a station's frequencies, with what is known about it.
struct Frequency {
    explicit Frequency(const json& f)
        : dial(dial_of(f)),
          on(field(f, "on", false)),
          digital(field(f, "digital", false)),
          sure(field(f, "sure", true)),
          next(field(f, "next", int64_t(0))),
          start(field(f, "start", -1)),
          stop(field(f, "stop", -1)),
          days(field(f, "days", "")),
          language(field(f, "lang", "")),
          target(field(f, "target", "")),
          site(field(f, "site", "")),
          flag(small(field(f, "site_iso", ""))),
          slots(field(f, "slots", "")) {}
    bool timed() const { return start >= 0 && stop >= 0; }

    Dial dial;
    bool on, digital, sure;
    std::time_t next;
    int start, stop;  // minutes after 00:00 UTC
    std::string days, language, target, site, flag, slots;
};

std::vector<Frequency> frequencies(const json& station) {
    std::vector<Frequency> out;
    const json& all = field(station, "freqs");
    if (all.is_array())
        for (const json& one : all)
            if (Frequency f(one); f.dial.hz > 0) out.push_back(std::move(f));
    return out;
}
std::vector<Dial> dials(const json& station) {
    std::vector<Dial> out;
    const json& all = field(station, "freqs");
    if (all.is_array())
        for (const json& one : all)
            if (Dial dial = dial_of(one); dial.hz > 0) out.push_back(std::move(dial));
    return out;
}

template <class F>
Lines each(const json& list, F line) {
    Lines out;
    if (!list.is_array()) return out;
    out.reserve(list.size());
    for (const json& one : list) line(out, one);
    return out;
}

Line heading(std::string text, std::string right = "") {
    Line line;
    line.row = {{std::move(text), std::move(right)}, true};
    return line;
}

std::string mark(bool on) {
    return on ? "1" : "0";
}

std::string mode_of(const Frequency& f) {
    return f.digital ? "DRM" : mode_words(f.dial.mode);
}

// "14:00-15:00"
std::string hours(int start, int stop) {
    char text[40];
    snprintf(text, sizeof text, "%02d:%02d-%02d:%02d", start / 60 % 100, start % 60, stop / 60 % 100,
             stop % 60);
    return text;
}

// "14:00-15:00 UTC", or nothing for one without a timetable.
std::string hours_utc(const Frequency& f) {
    if (!f.sure) return tr("no fixed times");
    return f.timed() ? tr("{1} UTC", {hours(f.start, f.stop)}) : "";
}

std::string weekday(std::time_t time) {
    static constexpr std::array days{"Thu", "Fri", "Sat", "Sun", "Mon", "Tue", "Wed"};  // as 1970 began
    return tr(days[size_t(time / day_s % 7)]);
}

// "at 14:00 UTC", "on Sat at 13:30 UTC" or "on 3 Mar"
std::string moment(std::time_t when, std::time_t now) {
    if (when - now < day_s) return tr("at {1} UTC", {clock_words(when)});
    if (when - now < 7 * day_s) return tr("on {1} at {2} UTC", {weekday(when), clock_words(when)});
    return tr("on {1}", {date_words(when, false)});
}

// What the dot means.
std::string air_words(const Frequency& f, std::time_t now) {
    if (f.on) return tr("On air now, but it may be too far away to hear.");
    if (!f.sure) return tr("It has no fixed times.");
    if (f.next <= now || f.next - now > longest_s) return tr("Not on air now.");
    return tr("Not on air now. Next {1}.", {moment(f.next, now)});
}

std::string times_words(int times) {
    return tr("{1} times a day", {std::to_string(times)});
}
std::string frequencies_words(int count) {
    return tr("{1} frequencies", {std::to_string(count)});
}
// As it stands in a row, where there is room for thirteen letters.
std::string short_count(int count) {
    return count < 2 ? "" : count < 10 ? frequencies_words(count) : tr("10 or more");
}

std::string joined(const std::vector<std::string>& parts) {
    std::string out;
    for (const auto& part : parts)
        if (!part.empty()) out = out.empty() ? part : tr("{1}, {2}", {out, part});
    return out;
}

std::string dial_and_mode(const Frequency& f) {
    return tr("{1} {2}", {dial_words(f.dial.hz), mode_of(f)});
}

// Weather for aircraft has its fixed minutes: "05 35".
std::string slots_words(const std::string& slots) {
    const size_t space = slots.find(' ');
    if (slots.empty()) return "";
    if (space == std::string::npos) return tr("speaks at {1} past the hour", {slots});
    return tr("speaks at {1} and {2} past the hour", {slots.substr(0, space), slots.substr(space + 1)});
}

// "9410 kHz AM, Mo-Fr 14:00-15:00 UTC, 2 more times, Hindi and English, to South Asia, from Oman"
std::string frequency_words(const Frequency& f, int more_times) {
    if (f.digital) return tr("{1}. Digital, so you'll only hear noise.", {dial_and_mode(f)});
    std::string when = hours_utc(f);
    if (!f.days.empty() && f.sure && !when.empty()) when = tr("{1} {2}", {f.days, when});
    return joined({dial_and_mode(f), when,
                   more_times < 1    ? ""
                   : more_times == 1 ? tr("1 more time")
                                     : tr("{1} more times", {std::to_string(more_times)}),
                   f.language, f.target.empty() ? "" : tr("to {1}", {f.target}),
                   f.site.empty() ? "" : tr("from {1}", {f.site}), slots_words(f.slots)});
}

// A special station's own sentence says more than a language or an area.
std::string special_words(const Frequency& f, const std::string& country) {
    const bool all_day = f.sure && f.start == 0 && f.stop == 1440 && f.days.empty();
    return joined({dial_and_mode(f), all_day ? tr("all day") : hours_utc(f), country});
}

// Under Open there's room for 14 letters.
std::string if_it_fits(const std::string& name) {
    return std::count_if(name.begin(), name.end(), [](char c) { return (c & 0xC0) != 0x80; }) <= 14 ? name
                                                                                                    : "";
}

std::string stations_words(int count) {
    return count == 1 ? tr("1 station") : tr("{1} stations", {thousands(count)});
}

// "49 m", as shortwave listeners call it. 0 outside the broadcast bands. From OpenX6X00, src/broadcasts.c.
int metre_band(int64_t hz) {
    struct Band {
        int from, to, metres;  // kHz
    };
    static constexpr Band bands[]{
        {2300, 2495, 120},  {3200, 3400, 90},   {3900, 4000, 75},   {4750, 5060, 60},   {5900, 6200, 49},
        {7200, 7450, 41},   {9400, 9900, 31},   {11600, 12100, 25}, {13570, 13870, 22}, {15100, 15830, 19},
        {17480, 17900, 16}, {18900, 19020, 15}, {21450, 21850, 13}, {25670, 26100, 11}};
    for (const Band& band : bands)
        if (hz >= band.from * 1000LL && hz <= band.to * 1000LL) return band.metres;
    return 0;
}

std::string aircraft_words(const std::string& kind) {
    return kind == "volmet" ? tr("Weather for aircraft.") : tr("Aircraft talk here when they need to.");
}

constexpr int name_width = 240, special_width = 230;
// A name that is cut in its row stands whole before the status.
std::string with_long_name(const std::string& name, int width, std::string status) {
    if (width_of(name, Role::list) <= width) return status;
    return tr(name.back() == '.' ? "{1} {2}" : "{1}. {2}", {name, status});
}

// picked is the one of its frequencies the ring has gone to, or -1.
void add_station(Lines& out, const json& station, int picked, Level level, std::time_t now,
                 const Bars& bars) {
    const auto freqs = frequencies(station);
    if (freqs.empty()) return;
    const int on = field(station, "on", 0), times = field(station, "times", 0), count = int(freqs.size());
    const int best = std::clamp(field(station, "best", 0), 0, count - 1);
    const bool several = on > 1 && count > 1, often = !on && times > 1,
               chosen = picked >= 0 && picked < count;
    const Frequency& f = freqs[size_t(chosen ? picked : best)];
    const std::string kind = field(station, "kind", ""), country = field(station, "country", "");

    Line line;
    line.key = line.id = field(station, "id", "");
    line.name = field(station, "name", "");
    line.from = &station;
    line.dial = chosen ? picked : best;
    for (const auto& one : freqs) line.dials.push_back(one.dial);

    const std::string which = tr("{1} of {2}", {std::to_string(picked + 1), std::to_string(count)});
    if (level == Level::country) {
        const std::string right = chosen    ? which
                                  : several ? frequencies_words(count)
                                  : often   ? times_words(times)
                                            : hours_utc(f);
        line.row = {{mark(on), line.name, dial_words(f.dial.hz), mode_of(f),
                     chosen || !(several || often) ? f.language : "", right}};
    } else {
        const std::string middle = chosen       ? which
                                   : several    ? short_count(count)
                                   : !often     ? ""
                                   : times < 10 ? times_words(times)
                                                : tr("many times");
        line.row = {{mark(on), line.name, dial_words(f.dial.hz), mode_of(f), middle,
                     small(field(station, "iso", "")), country}};
        if (const auto it = bars.find(f.dial.hz); kind == "local" && it != bars.end()) {
            line.row.columns = columns(level);
            line.row.columns.resize(5);
            line.row.columns.push_back({732, Column::bars});
            line.row.cells.resize(5);
            line.row.cells.push_back(std::to_string(it->second));
            line.second = strength_words(it->second);
        }
    }
    line.status = chosen              ? frequency_words(f, 0)
                  : several           ? tr("On {1} frequencies now.", {std::to_string(count)})
                  : often             ? tr("{1} times a day.", {std::to_string(times)})
                  : kind == "special" ? special_words(f, country)
                                      : frequency_words(f, times - 1);
    line.status = with_long_name(line.name, name_width, std::move(line.status));
    if (line.second.empty()) {
        line.by_clock = f.timed() || !f.on;
        line.second = line.by_clock ? air_words(f, now) : kind == "local" ? "" : aircraft_words(kind);
    }
    if (!chosen && (several || often))
        line.inside = {Inside::What::station, line.id, line.name,
                       several ? frequencies_words(count) : if_it_fits(times_words(times))};
    out.push_back(std::move(line));
}
// "until 01:00 UTC", "in 46 min", "02:00 UTC", "Sat 13:30 UTC", "3 Mar", "all day" or "no fixed times"
std::string when_words(const std::string& when, std::time_t start, std::time_t stop, bool heading_says_on,
                       std::time_t now) {
    if (when == "all_day") return tr("all day");
    if (when == "on")
        return heading_says_on && stop - now < day_s ? tr("until {1} UTC", {clock_words(stop)})
                                                     : tr("on now");
    if (when != "next" || start <= 0 || start - now > longest_s) return tr("no fixed times");
    if (start - now < hour_s)
        return tr("in {1} min", {std::to_string(std::max<long>((start - now) / 60, 0))});
    if (start / day_s == now / day_s) return tr("{1} UTC", {clock_words(start)});
    if (start - now < 7 * day_s) return tr("{1} {2} UTC", {weekday(start), clock_words(start)});
    return date_words(start, false);
}

void add_special(Lines& out, const json& station, int picked, Level level, std::time_t now) {
    const auto freqs = frequencies(station);
    if (freqs.empty()) return;
    const int count = int(freqs.size()), best = std::clamp(field(station, "best", 0), 0, count - 1);
    const bool chosen = picked >= 0 && picked < count;
    const std::string when = field(station, "when", ""), country = field(station, "country", "");
    const std::time_t start = field(station, "start", int64_t(0)), stop = field(station, "stop", int64_t(0));
    const bool on = when == "on" || when == "all_day";

    Line line;
    line.dial = chosen ? picked : best;
    const Frequency& f = freqs[size_t(line.dial)];
    line.id = field(station, "id", "");
    line.key = line.id + " " + std::to_string(start);
    line.name = field(station, "name", "");
    line.from = &station;
    for (const auto& one : freqs) line.dials.push_back(one.dial);
    line.row = {
        {mark(on), when_words(when, start, stop, level == Level::special, now), line.name,
         dial_words(f.dial.hz), mode_of(f),
         chosen ? tr("{1} of {2}", {std::to_string(picked + 1), std::to_string(count)}) : short_count(count),
         small(field(station, "iso", ""))}};
    // This start's own hours: its frequencies can go on for longer.
    const bool timed =
        (when == "on" || when == "next") && start > 0 && stop > start && stop < start + longest_s;
    line.status = joined({dial_and_mode(f),
                          when == "all_day" ? tr("all day")
                          : timed ? tr("{1} UTC", {tr("{1}-{2}", {clock_words(start), clock_words(stop)})})
                                  : tr("no fixed times"),
                          country});
    line.status = with_long_name(line.name, special_width, std::move(line.status));
    line.second = field(station, "text", "");
    line.heard = true;
    if (!chosen && count > 1)
        line.inside = {Inside::What::station, line.id, line.name, frequencies_words(count)};
    out.push_back(std::move(line));
}
}  // namespace

std::string dial_words(int64_t hz) {
    if (hz >= 30'000'000) return tr("{1} MHz", {number(double(hz) / 1e6, hz % 100'000 ? 2 : 1)});
    return tr("{1} kHz", {number(double(hz) / 1e3, hz % 1000 == 0 ? 0 : hz % 100 == 0 ? 1 : 2)});
}

std::string strength_words(int bars) {
    return bars >= 4 ? tr("Strong.") : bars == 3 ? tr("Good.") : bars == 2 ? tr("Fair.") : tr("Weak.");
}

std::string kind_words(std::string kind) {
    static const std::map<std::string, const char*> words{
        {"numbers", "Number stations"}, {"military", "Military"}, {"marker", "Markers and beacons"},
        {"jammer", "Jammers"},          {"time", "Time signals"}, {"other", "Other"}};
    const auto it = words.find(kind);
    return it == words.end() ? std::move(kind) : tr(it->second);
}

// FM stations are wide, and the lists have them 100 kHz apart.
bool same_place(int64_t hz, int64_t radio_hz) {
    return std::abs(hz - radio_hz) <= (hz >= 30'000'000 ? 50'000 : 1000);
}

std::vector<Column> columns(Level level) {
    using enum Column::Kind;
    using enum Colour;
    const Column dot{28, mark}, name{50, left, name_width, text};
    // About 10 dots between the longest words of two columns, and as much on both sides of a flag.
    switch (level) {
        case Level::local:
            return {dot, {50, left, 480, text}, {668, right, 120, accent}, {678, left, 44}, {732, bars}};
        case Level::stations:
            return {dot,
                    name,
                    {409, right, 120, accent},
                    {419, left, 44},
                    {461, left, 130},
                    {599, flag},
                    {625, left, 140}};
        case Level::countries:
            return {{28, flag}, {54, left, 500, text}, {765, right, 200, accent}};
        case Level::country:
            return {
                dot, name, {409, right, 120, accent}, {419, left, 44}, {461, left, 140}, {765, right, 155}};
        case Level::frequencies:
            return {dot,
                    {160, right, 120, accent},
                    {170, left, 44},
                    {212, left, 110, text},
                    {332, left, 98},
                    {440, left, 239},
                    {689, flag},
                    {765, right, 56}};
        case Level::special:
        case Level::kind:
            return {dot,
                    {50, left, 150, text},
                    {209, left, special_width, text},
                    {559, right, 120, accent},
                    {569, left, 44},
                    {611, left, 130},
                    {749, flag}};
        case Level::kinds:
            return {dot, {50, left, 300, text}, {544, right, 170}, {765, right, 200, accent}};
        case Level::aircraft:
            return {{118, right, 100, text_value}, {218, left, 540, accent}};
    }
    return {};
}

Lines local_lines(const json& stations) {
    int part = -1;
    return each(stations, [&part](Lines& out, const json& one) {
        const Dial dial = dial_of(one);
        if (dial.hz <= 0) return;
        const bool fm = dial.hz >= 30'000'000, on = field(one, "on", true);
        if (part != int(fm)) out.push_back(heading(fm ? tr("FM") : tr("AM")));
        part = fm;
        const int bars = std::clamp(field(one, "bars", 1), 1, 4);
        const std::string hours = field(one, "hours", "");

        Line line;
        line.name = field(one, "name", "");
        line.key = line.name + " " + std::to_string(dial.hz);
        line.row = {{mark(on), line.name, dial_words(dial.hz), mode_words(dial.mode), std::to_string(bars)}};
        line.status = tr("{1}, {2} {3}. {4}",
                         {line.name, dial_words(dial.hz), mode_words(dial.mode), strength_words(bars)});
        if (hours == "day") line.status += " " + tr("By day only.");
        if (hours == "night") line.status += " " + tr("By night only.");
        if (!on) line.status += " " + tr("Off air now.");
        line.dials = {dial};
        out.push_back(std::move(line));
    });
}

Lines station_lines(const json& stations) {
    return each(stations, [](Lines& out, const json& one) {
        Line line;
        line.dials = dials(one);
        if (line.dials.empty()) return;
        line.dial = std::clamp(field(one, "best", 0), 0, int(line.dials.size()) - 1);
        line.key = line.id = field(one, "id", "");
        line.from = &one;
        out.push_back(std::move(line));
    });
}

Line with_dial(const Line& line, int dial, Level level, std::time_t now, const Bars& bars) {
    Lines out;
    if (level == Level::special || level == Level::kind)
        add_special(out, *line.from, dial, level, now);
    else
        add_station(out, *line.from, dial, level, now, bars);
    return out.empty() ? line : std::move(out.back());
}

Lines special_lines(const json& stations, Level level, std::time_t now) {
    std::string part;
    return each(stations, [&](Lines& out, const json& one) {
        const std::string when = field(one, "when", "");
        if (level == Level::special && when != std::exchange(part, when))
            out.push_back(heading(when == "on"        ? tr("On now")
                                  : when == "next"    ? tr("Next")
                                  : when == "all_day" ? tr("All day")
                                                      : tr("No fixed times")));
        add_special(out, one, -1, level, now);
    });
}

Lines kind_lines(const json& kinds) {
    return each(kinds, [](Lines& out, const json& one) {
        const int on = field(one, "on", 0), stations = field(one, "stations", 0);
        Line line;
        line.key = field(one, "kind", "");
        const std::string name = kind_words(line.key);
        line.row = {
            {mark(on), name, on > 0 ? tr("{1} on air", {std::to_string(on)}) : "", stations_words(stations)}};
        line.inside = {Inside::What::kind, line.key, name, if_it_fits(name)};
        out.push_back(std::move(line));
    });
}

Lines country_lines(const json& countries) {
    return each(countries, [](Lines& out, const json& one) {
        Line line;
        line.key = field(one, "name", "");
        line.row = {{small(field(one, "iso", "")), line.key, stations_words(field(one, "stations", 0))}};
        line.inside = {Inside::What::country, field(one, "itu", ""), line.key, if_it_fits(line.key)};
        out.push_back(std::move(line));
    });
}

Lines frequency_lines(const json& station, std::time_t now) {
    Lines out;
    const std::string own_flag = small(field(station, "iso", "")), text = field(station, "text", "");
    for (const Frequency& f : frequencies(station)) {
        const int metres = metre_band(f.dial.hz);
        Line line;
        line.key =
            std::to_string(f.dial.hz) + " " + std::to_string(f.start) + " " + f.days + " " + f.language;
        line.name = field(station, "name", "");
        line.dials = {f.dial};
        line.row = {{mark(f.on), dial_words(f.dial.hz), mode_of(f), f.timed() ? hours(f.start, f.stop) : "",
                     f.days, joined({f.language, f.target}), f.flag.empty() ? own_flag : f.flag,
                     metres ? tr("{1} m", {std::to_string(metres)}) : ""}};
        line.status = frequency_words(f, 0);
        line.by_clock = f.timed() || !f.on;
        line.second = line.by_clock ? air_words(f, now) : text;
        out.push_back(std::move(line));
    }
    if (std::any_of(out.begin(), out.end(), [](const Line& line) { return !line.row.cells[4].empty(); }))
        return out;
    // Without days in any row the words take their place, so that fewer are cut.
    std::vector<Column> without = columns(Level::frequencies);
    without[5].width += without[5].x - without[4].x;
    without[5].x = without[4].x;
    for (Line& line : out) line.row.columns = without;
    return out;
}

Lines aircraft_lines(const json& families) {
    return each(families, [](Lines& out, const json& family) {
        const json& freqs = field(family, "freqs");
        if (!freqs.is_array() || freqs.empty()) return;
        const std::string name = field(family, "name", "");
        out.push_back(heading(name, field(family, "code", "")));
        for (const json& one : freqs) {
            const Dial dial{field(one, "hz", int64_t(0)), "usb"};
            if (dial.hz <= 0) continue;
            const std::string on = field(one, "on", "");
            Line line;
            line.key = name + " " + std::to_string(dial.hz);
            line.name = on.empty() ? field(family, "short", "") : on;
            line.row = {{dial_words(dial.hz), on}};
            line.status = on.empty() ? tr("{1} USB. {2}.", {dial_words(dial.hz), name})
                                     : tr("{1} USB. {2} is on air here now.", {dial_words(dial.hz), on});
            line.dials = {dial};
            out.push_back(std::move(line));
        }
    });
}
}  // namespace ox::broadcasts
