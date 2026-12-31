// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in December
// 2026.
//   src/field/flog.c: names no author

#include "contact.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "common/geo.hpp"
#include "common/references.hpp"
#include "list.hpp"
#include "log_words.hpp"

namespace ox {
namespace {
// What SIG calls the award for each kind. From OpenX6X00's src/field/flog.c, field_prog_sig().
constexpr struct {
    const char *kind, *sig;
} awards[] = {
    {"hill", "SOTA"},    {"park", "POTA"},  {"nature", "WWFF"}, {"bunker", "WWBOTA"}, {"lake", "LLOTA"},
    {"history", "HOTA"}, {"tower", "TOTA"}, {"castle", "WCA"},  {"mill", "MOTA"},     {"lighthouse", "ARLHS"},
};
// Those that have a field of their own, in the order they are shown.
constexpr struct {
    const char *kind, *field;
} own_places[] = {{"hill", "sota_ref"}, {"park", "pota_ref"}, {"nature", "wwff_ref"}, {"island", "iota"}};

// The fields that may be set as they are, and how long each may be when a person types it.
constexpr struct {
    const char* name;
    size_t longest;
} texts[] = {{"name", 60}, {"qth", 60}, {"notes", 250}, {"comment", 250}, {"country", 60}, {"dxcc", 3}};

// What an old log said about the other station, which isn't so for another callsign.
constexpr const char* about_them[] = {"CQZ", "ITUZ",   "CONT",    "STATE", "CNTY",
                                      "PFX", "REGION", "ADDRESS", "EMAIL", "QSL_VIA"};

std::string text_of(const json& c, const std::string& name) {
    return c.at(name).get<std::string>();
}
bool is_figures(const std::string& text) {
    return fits(text, "[0-9]+");
}

// ---- Hills and parks

struct Place {
    std::string field, reference, kind;
};
// One park inside another is written "US-0001@US-ME,US-0002".
std::string first_of(const std::string& references) {
    return references.substr(0, references.find_first_of(",@"));
}

// The one that is shown: the first that isn't empty.
Place place_of(const json& c, const std::string& mine) {
    for (const auto& own : own_places)
        if (const std::string all = text_of(c, mine + own.field); !all.empty())
            return {mine + own.field, first_of(all), own.kind};
    const std::string all = text_of(c, mine + "sig_info"), sig = capitals(text_of(c, mine + "sig"));
    if (all.empty()) return {};
    std::string kind = sig.empty() ? kind_of_place(all) : "";
    for (const auto& a : awards)
        if (sig == a.sig) kind = a.kind;
    return {mine + "sig_info", first_of(all), kind};
}

// Only the one that is shown changes. Whatever else the contact has stays.
void set_reference(json& c, const json& given, const std::string& mine) {
    if (!given.contains(mine + "reference")) return;
    const std::string reference = capitals(plain_text(given[mine + "reference"], "The reference", 40));
    json &sig = c[mine + "sig"], &sig_info = c[mine + "sig_info"];
    if (const Place shown = place_of(c, mine); !shown.field.empty()) {
        const std::string all = c[shown.field];
        const size_t comma = all.find(',');
        c[shown.field] = comma == std::string::npos ? "" : all.substr(comma + 1);
        if (shown.field == mine + "sig_info" || first_of(sig_info) == shown.reference) sig = sig_info = "";
    }
    if (reference.empty()) return;
    // Whoever gives both knows best: a few shapes are used for two kinds of place.
    std::string kind = given.value(mine + "kind", "");
    if (kind.empty()) kind = kind_of_place(reference);
    for (const auto& own : own_places) {
        if (kind != own.kind) continue;
        json& field = c[mine + own.field];
        // A contact can be with two parks at once, and with one of the others.
        field = kind == "park" && field != "" ? reference + "," + field.get<std::string>() : reference;
    }
    // Not every program reads those for parks and nature, but these they all do.
    if (kind == "hill" || kind == "island" || sig_info != "") return;
    sig_info = reference;
    for (const auto& a : awards)
        if (kind == a.kind) sig = a.sig;
}

// ---- What is given, one part each

// How long it took, or nothing. An end without a date that's earlier than the start is the next day.
std::optional<int64_t> seconds_long(const json& c) {
    const std::string date = text_of(c, "qso_date"), date_off = text_of(c, "qso_date_off");
    if (c["time_on"] == "" || c["time_off"] == "") return {};
    const auto on = time_of(date, c["time_on"]),
               off = time_of(date_off.empty() ? date : date_off, c["time_off"]);
    if (!on || !off) return {};
    if (*off < *on && date_off.empty()) return *off + 86'400 - *on;
    return std::max<int64_t>(*off - *on, 0);
}

void set_end(json& c, int64_t at) {
    const Written off = written(at);
    c["qso_date_off"] = off.date;
    c["time_off"] = off.time;
}

void set_time(json& c, const json& given, bool is_new) {
    if (is_new || given.contains("at") || given.contains("qso_date") || given.contains("time_on")) {
        const auto was_long = seconds_long(c);
        const Written on = given_time(given, {c["qso_date"], c["time_on"]});
        c["qso_date"] = on.date;
        c["time_on"] = on.time;
        c["at"] = time_of(on.date, on.time).value_or(0);
        c["qso_date_off"] = c["time_off"] = "";
        if (was_long) set_end(c, c["at"].get<int64_t>() + *was_long);
    }
    if (given.contains("at_off"))
        set_end(c, std::max(given["at_off"].get<int64_t>(), c["at"].get<int64_t>()));
}

void set_frequency(json& c, const json& given, bool is_new) {
    const auto now = given_frequency(given, true);
    if (is_new && !given.contains("call")) throw Refused("Add their callsign first.");
    if (!now) return;
    // With another band only, the old frequency would be wrong.
    if (now->hz || now->band != log_band(hertz(c["freq"]))) c["freq"] = now->hz ? megahertz(now->hz) : "";
    c["band"] = now->band;
}

// On the CB band a name will do. It goes to no site.
void set_call(json& c, const json& given, bool was_in_cb) {
    const bool cb = in_cb(hertz(c["freq"]));
    if (!given.contains("call") && (cb || !was_in_cb)) return;
    const std::string name = check_name(given.value("call", c["call"]));
    if (name.empty()) throw Refused("Add their callsign first.");
    c["call"] = cb ? name : check_call(name);
}

void set_mode(json& c, const json& given) {
    if (!given.contains("mode")) return;
    const AdifMode m = given_mode(given["mode"]);
    c["mode"] = m.mode;
    c["submode"] = m.submode;
}

void set_power(json& c, const json& given) {
    if (!given.contains("tx_pwr")) return;
    const json& power = given["tx_pwr"];
    const std::string said = power.is_number() ? power.dump() : plain_text(power, "The power", 20);
    char* end = nullptr;
    const double watts = std::strtod(said.c_str(), &end);
    if (*end || !(watts >= 0 && watts <= 10'000)) throw Refused("That power isn't right.");
    char text[32] = "";
    if (watts > 0) std::snprintf(text, sizeof text, "%g", watts);
    c["tx_pwr"] = text;
}

// "59 001": what is given in a contest has a field of its own, for a number or for anything else.
void set_report(json& c, const json& given, const char* report, const std::string& contest) {
    if (!given.contains(report)) return;
    const std::string said = plain_text(given[report], "The report", 12);
    const size_t space = std::min(said.find(' '), said.size());
    c[report] = plain_text(said.substr(0, space), "The report", 10);
    c[c[contest] != "" ? contest : contest + "_string"] = "";  // the one that was shown
    const std::string more = plain_text(said.substr(space), "The report", 12);
    if (!more.empty()) c[is_figures(more) ? contest : contest + "_string"] = more;
}

// Whether a paper card was sent or came, and when.
void set_card(json& c, const json& given, const char* mark, const char* day) {
    if (given.contains(mark)) {
        c[mark] = plain_text(given[mark], "That mark", 8);
        if (!fits(c[mark], "[YNRQI]?")) throw Refused("A log can't keep that mark.");
    }
    if (given.contains(day)) {
        c[day] = plain_text(given[day], "The date", 40);
        if (c[day] != "" && !time_of(c[day], ""))
            throw Refused("There's no such date. Type it like 2019-05-03.");
    }
}

void set_texts(json& c, const json& given) {
    for (const auto& t : texts)
        if (given.contains(t.name)) c[t.name] = plain_text(given[t.name], "That", t.longest);
    for (const char* name : {"gridsquare", "my_gridsquare"})
        if (given.contains(name)) c[name] = check_grid(given[name]);
    if (given.contains("station_callsign"))
        c["station_callsign"] = capitals(plain_text(given["station_callsign"], "Your callsign", 31));
}

// What was filled in for the wrong callsign goes with it, and what its log said about them.
void forget_them(json& c) {
    for (const std::string name : c["filled"]) c[name] = "";
    c["filled"] = json::array();
    c["country"] = c["dxcc"] = "";
    for (const char* name : about_them) c["fields"].erase(name);
}

void set_filled(json& c, const json& given) {
    json left = json::array();  // what is typed was no longer filled in
    for (const auto& name : c["filled"])
        if (!given.contains(name)) left.push_back(name);
    for (const auto& name : only_filled(given.value("filled", json::array()))) left.push_back(name);
    c["filled"] = left;
}

// ---- Reading a log

// V stands for a card that counted for an award, and is only for reading: ADIF asks for Y and the credit.
void read_credit(json& c, const char* mark, const std::string& credits) {
    if (c[mark] != "V") return;
    c[mark] = "Y";
    json& all = c["fields"]["CREDIT_GRANTED"];
    all = all.is_string() && all != "" ? all.get<std::string>() + "," + credits : credits;
}
}  // namespace

const std::vector<std::string>& contact_fields() {
    static const std::vector<std::string> names{
        "call", "qso_date", "time_on", "qso_date_off", "time_off", "band", "freq", "mode", "submode",
        "rst_sent", "rst_rcvd", "stx", "stx_string", "srx", "srx_string", "tx_pwr", "name", "qth",
        "gridsquare", "comment", "notes", "country", "dxcc", "sota_ref", "pota_ref", "wwff_ref", "iota",
        "sig", "sig_info", "my_sota_ref", "my_pota_ref", "my_wwff_ref", "my_iota", "my_sig", "my_sig_info",
        "station_callsign", "my_gridsquare", "qsl_sent", "qslsdate", "qsl_rcvd", "qslrdate",
        // How it stands at the online logbooks. ADIF has nothing for Club Log's matches.
        "lotw_qsl_sent", "lotw_qslsdate", "lotw_qsl_rcvd", "lotw_qslrdate", "eqsl_qsl_sent", "eqsl_qslsdate",
        "eqsl_qsl_rcvd", "eqsl_qslrdate", "qrzcom_qso_upload_status", "qrzcom_qso_upload_date",
        "qrzcom_qso_download_status", "qrzcom_qso_download_date", "clublog_qso_upload_status",
        "clublog_qso_upload_date", "app_ox62_clublog_match_date"};
    return names;
}

const json& empty_contact() {
    static const json empty = [] {
        json c = {{"at", 0}, {"fields", json::object()}, {"filled", json::array()}};
        for (const auto& name : contact_fields()) c[name] = "";
        return c;
    }();
    return empty;
}

json check_contact(const json& given, const json& old) {
    if (!given.is_object()) throw Refused("That isn't a contact.");
    json c = old;
    const bool is_new = old["call"] == "", was_in_cb = in_cb(hertz(old["freq"]));
    set_frequency(c, given, is_new);
    set_call(c, given, was_in_cb);
    if (!is_new && c["call"] != old["call"]) forget_them(c);
    set_filled(c, given);
    set_time(c, given, is_new);
    if (c["freq"] == "" && c["band"] == "" && (is_new || old["freq"] != "" || old["band"] != ""))
        throw Refused("Add the frequency first.");
    set_mode(c, given);
    if (is_new && c["mode"] == "") throw Refused("Add the mode first.");
    set_report(c, given, "rst_sent", "stx");
    set_report(c, given, "rst_rcvd", "srx");
    set_texts(c, given);
    set_power(c, given);
    set_reference(c, given, "");
    set_reference(c, given, "my_");
    set_card(c, given, "qsl_sent", "qslsdate");
    set_card(c, given, "qsl_rcvd", "qslrdate");
    return c;
}

json contact_from_log(const std::map<std::string, std::string>& log) {
    json c = empty_contact();
    for (const auto& [name, value] : log) {
        const std::string ours = small(name);
        const bool known =
            std::find(contact_fields().begin(), contact_fields().end(), ours) != contact_fields().end();
        std::string line = value;
        // Of our fields only the notes may have more than one line in ADIF.
        if (ours != "notes")
            std::replace_if(line.begin(), line.end(), [](char x) { return x == '\r' || x == '\n'; }, ' ');
        if (known && letters(line) <= 2000)
            c[ours] = line;
        else if (known && ours != "notes")
            throw Refused("No screen could show " + name + ".");
        else
            c["fields"][name] = value;
    }

    c["call"] = capitals(text_of(c, "call"));
    if (c["call"] == "" || letters(c["call"]) > 30) throw Refused("No callsign.");
    // A time that isn't one is no reason to lose the contact, but a date is.
    const std::string date = c["qso_date"];
    if (!time_of(date, "") || date < "1900") throw Refused("No date.");
    if (!time_of(date, c["time_on"])) c["time_on"] = "";
    c["at"] = time_of(date, c["time_on"]).value_or(0);
    if (!time_of(c["qso_date_off"], "")) c["qso_date_off"] = "";
    if (!time_of(date, c["time_off"])) c["time_off"] = "";

    std::string band = small(c["band"]), mhz = c["freq"];
    std::replace(mhz.begin(), mhz.end(), ',', '.');  // some programs write it as in their country
    int64_t hz = hertz(mhz);
    c["freq"] = hz ? mhz : "";
    if (hz && !band.empty() && log_band(hz) != band && log_band(hz / 1000) == band)
        c["freq"] = megahertz(hz /= 1000);  // some programs write kHz
    c["band"] = band.empty() ? log_band(hz) : band;

    const AdifMode m = adif_mode(c["mode"]);
    c["mode"] = m.mode;
    c["submode"] = c["submode"] == "" ? m.submode : capitals(c["submode"]);

    read_credit(c, "qsl_rcvd", "DXCC:card,DXCC_BAND:card,DXCC_MODE:card");
    read_credit(c, "lotw_qsl_rcvd", "DXCC:lotw,DXCC_BAND:lotw,DXCC_MODE:lotw");
    read_credit(c, "eqsl_qsl_rcvd", "CQWAZ:eqsl,CQWAZ_BAND:eqsl,CQWAZ_MODE:eqsl");
    return c;
}

json only_filled(const json& names) {
    json all = json::array();
    for (const auto& name : names)
        if (name == "name" || name == "qth" || name == "gridsquare") all.push_back(name);
    return all;
}

void add_shown(json& c) {
    c["hz"] = hertz(c.at("freq"));
    c["mode_name"] = mode_name(c.at("mode"), c.at("submode"));
    for (const auto& [report, contest] : {std::pair{"rst_sent", "stx"}, std::pair{"rst_rcvd", "srx"}}) {
        std::string more = c.at(contest);
        if (more.empty()) more = c.at(contest + std::string("_string"));
        if (!more.empty()) c[report] = text_of(c, report) + " " + more;
    }
    std::string notes = c.at("notes");
    std::replace_if(notes.begin(), notes.end(), [](char x) { return x == '\r' || x == '\n'; }, ' ');
    c["notes"] = notes;
    for (const std::string mine : {"", "my_"}) {
        const Place place = place_of(c, mine);
        c[mine + "reference"] = place.reference;
        c[mine + "kind"] = place.kind;
    }
}
}  // namespace ox
