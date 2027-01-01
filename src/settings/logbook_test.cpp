// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in December
// 2026.
//   tools/field/field_refs_test.c: names no author

// Contacts, Heard, and the files other logging programs read and write.
#include <sqlite3.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <ctime>
#include <thread>

#include "adif.hpp"
#include "common/references.hpp"
#include "contact.hpp"
#include "help_test.hpp"
#include "log_words.hpp"
#include "logbook.hpp"

using namespace ox;
namespace fs = std::filesystem;

namespace {
constexpr int64_t noon = 1'767'182'400;  // 31 December 2025, 12:00 UTC

Logbook open(const std::string& name) {
    std::string trouble;
    Logbook book(
        open_or_repair(test_folder(name) + "logbook.db", logbook_layout, "Your Logbook was", trouble));
    CHECK_EQ(trouble, "");
    return book;
}

json contact(const std::string& call, int64_t time, int64_t hz = 14'285'000,
             const std::string& mode = "USB") {
    return {{"call", call}, {"at", time}, {"hz", hz}, {"mode", mode}};
}

std::string calls(const json& list) {
    std::string all;
    for (const auto& c : list) all += c["call"].get<std::string>() + " ";
    return all;
}

json made(json change, const json& old = empty_contact()) {
    if (old["call"] == "" && !change.contains("call")) change.update(contact("N0CALL/P", noon));
    json c = check_contact(change, old);
    add_shown(c);
    return c;
}

void test_what_a_contact_may_be() {
    json given = contact("n0call/p", noon, 7'010'000, "cw-r");
    given.update(
        {{"gridsquare", "io91wm"}, {"reference", "g/ab-123"}, {"my_reference", "DE-0123"}, {"tx_pwr", 0.5}});
    const json c = made(given);
    CHECK_EQ(c["call"], json("N0CALL/P"));
    CHECK_EQ(c["qso_date"], json("20251231"));
    CHECK_EQ(c["time_on"], json("120000"));
    CHECK_EQ(c["time_off"], json(""));
    CHECK_EQ(c["band"], json("40m"));
    CHECK_EQ(c["freq"], json("7.010000"));
    CHECK_EQ(c["hz"], json(7'010'000));
    CHECK_EQ(c["mode"], json("CW"));
    CHECK_EQ(c["gridsquare"], json("IO91WM"));
    CHECK_EQ(c["tx_pwr"], json("0.5"));
    CHECK_EQ(c["sota_ref"], json("G/AB-123"));
    CHECK_EQ(c["kind"], json("hill"));
    CHECK_EQ(c["my_pota_ref"], json("DE-0123"));
    CHECK_EQ(c["my_sig"], json("POTA"));
    CHECK_EQ(c["my_reference"], json("DE-0123"));

    // Another reference takes the first one's place in all of the fields.
    const json moved = made({{"my_reference", "RO-H0390"}, {"reference", ""}}, c);
    CHECK_EQ(moved["my_pota_ref"], json(""));
    CHECK_EQ(moved["my_sig"], json("HOTA"));
    CHECK_EQ(moved["my_kind"], json("history"));
    CHECK_EQ(moved["reference"], json(""));
    CHECK_EQ(moved["call"], json("N0CALL/P"));
    // With another time the contact is as long as it was.
    const json later = made({{"at", noon + 600}}, made({{"at_off", noon + 60}}, c));
    CHECK_EQ(later["time_off"], json("121100"));

    const auto no = [&](const json& change) {
        json all = contact("N0CALL", noon);
        all.update(change);
        return refusal([&] { made(all); });
    };
    CHECK_EQ(no({{"call", ""}}), "Add their callsign first.");
    CHECK_EQ(no({{"at", 0}}), "Add the date and time first.");  // what a radio says whose clock nobody set
    json no_time = contact("N0CALL", noon);
    no_time.erase("at");
    CHECK_EQ(refusal([&] { made(no_time); }), "Add the date and time first.");
    for (const char* bad :
         {"AB", "ABCDEF", "123456", "N0 CALL", "N0CALL!", "N0CALLN0CALLN0CALL", "N0C\xc3\x84LL"})
        check_that(!no({{"call", bad}}).empty(), bad, __FILE__, __LINE__);
    const std::pair<const char*, json> bad[] = {{"at", 9e18},
                                                {"at", std::time(nullptr) + 200'000},
                                                {"at", "x"},
                                                {"hz", -1},
                                                {"hz", 1e18},
                                                {"tx_pwr", -5},
                                                {"gridsquare", "ZZ99"},
                                                {"comment", "two\nlines"},
                                                {"name", 5},
                                                {"qso_date", "20250230"},
                                                {"time_on", "2561"},
                                                {"time_on", "+1+1"},
                                                {"at_off", "x"},
                                                {"qsl_sent", "maybe"},
                                                {"qslsdate", "1"}};
    for (const auto& [name, value] : bad) {
        std::string refused;
        try {
            json all = contact("N0CALL", noon);
            all[name] = value;
            made(all);
        } catch (const std::exception& e) {
            refused = e.what();
        }
        check_that(!refused.empty(), name, __FILE__, __LINE__);
    }
    // With another band only, the old frequency would be wrong.
    const json only_band = made({{"band", "40m"}}, c);
    CHECK_EQ(only_band["freq"], json("7.010000"));
    const json other_band = made({{"band", "20m"}}, c);
    CHECK_EQ(other_band["band"], json("20m"));
    CHECK_EQ(other_band["freq"], json(""));

    json by_hand = {{"call", "N0CALL"},
                    {"qso_date", "19650101"},
                    {"time_on", "0905"},
                    {"freq", "14.0745"},
                    {"mode", "cw"}};
    CHECK_EQ(made(by_hand)["at"], json(-157'733'700));
    CHECK_EQ(made(by_hand)["hz"], json(14'074'500));
}

void test_modes() {
    const auto both = [](const char* name) {
        const AdifMode m = adif_mode(name);
        return m.mode + " " + m.submode + ", " + mode_name(m.mode, m.submode);
    };
    CHECK_EQ(both("usb-d"), "SSB USB, USB");
    CHECK_EQ(both("SSB"), "SSB , SSB");
    CHECK_EQ(both("FT8"), "FT8 , FT8");
    CHECK_EQ(both("ft4"), "MFSK FT4, FT4");
    CHECK_EQ(both("BPSK31"), "PSK PSK31, PSK31");
    CHECK_EQ(both("Olivia 8/250"), "OLIVIA OLIVIA 8/250, Olivia 8/250");
}

// The list in OpenX6X00's own test of these shapes, and what must not be taken for one.
void test_kinds_of_places() {
    const std::pair<const char*, const char*> all[] = {
        {"G/AB-123", "hill"},
        {"W7W/KG-001", "hill"},
        {"US-1234", "park"},
        {"FR-10234", "park"},
        {"DLFF-0123", "nature"},
        {"B/PA-0123", "bunker"},
        {"RO-H0390", "history"},
        {"LLPL-0001", "lake"},
        {"OKR-0150", "tower"},
        {"9MR-0101", "tower"},
        {"KR-1308", "park"},
        {"DL-01156", "castle"},
        {"I-14619", "castle"},
        {"3D2-00001", "castle"},
        {"X42018", "mill"},
        {"BEL 002", "lighthouse"},
        {"USA-1286", "lighthouse"},
        {"", ""},
        {"JO20ab", ""},
        {"HELLO", ""},
        {"A-1", ""},
        {"DE 0123", ""},
        {"EU-005", "island"},
        {"DE-12", ""},
    };
    for (const auto& [reference, kind] : all)
        check_equal(kind_of_place(reference), kind, reference, __FILE__, __LINE__);
}

void test_contacts() {
    Logbook book = open("contacts");
    json first = contact("DL0CALL", noon);
    first.update({{"name", "Anna"},
                  {"qth", "K\xc3\xb6ln"},
                  {"comment", "100% fine_day"},
                  {"my_gridsquare", "IO91WM"},
                  {"gridsquare", "JO62"}});
    const int64_t id = book.add(first);
    book.add(contact("JA0CALL", noon + 3600, 7'010'000, "cw"));
    book.add(contact("DL0CALL", noon + 7200, 14'074'000, "FT8"));

    CHECK_EQ(calls(book.contacts(json::object())["contacts"]), "DL0CALL JA0CALL DL0CALL ");
    CHECK_EQ(book.contact(id)["km"], json(904));  // IO91WM to JO62, middle to middle
    CHECK_EQ(calls(book.contacts({{"search", "anna"}})["contacts"]), "DL0CALL ");
    CHECK_EQ(calls(book.contacts({{"search", "ja0"}})["contacts"]), "JA0CALL ");
    // What means something to SQL means nothing special here.
    CHECK_EQ(book.contacts({{"search", "0%"}})["total"], json(1));
    CHECK_EQ(book.contacts({{"search", "e_d"}})["total"], json(1));
    CHECK_EQ(book.contacts({{"search", "%"}})["total"], json(1));
    CHECK_EQ(book.contacts({{"search", "' OR 1=1 --"}})["total"], json(0));
    CHECK_EQ(book.contacts({{"band", "20m"}})["total"], json(2));
    CHECK_EQ(book.contacts({{"mode", "SSB"}})["total"], json(1));
    CHECK_EQ(book.contacts({{"mode", "usb"}})["total"], json(1));
    CHECK_EQ(book.contacts({{"mode", "LSB"}})["total"], json(0));
    CHECK_EQ(book.contacts({{"since", noon + 3600}, {"until", noon + 7200}})["total"], json(1));
    const json page = book.contacts({{"limit", 1}, {"offset", 1}});
    CHECK_EQ(page["total"], json(3));
    CHECK_EQ(calls(page["contacts"]), "JA0CALL ");

    // A second press on Save, not a second contact.
    CHECK_EQ(refusal([&] { book.add(contact("DL0CALL", noon + 30, 14'250'000, "LSB")); }),
             "That contact is saved already.");
    CHECK_EQ(refusal([&] { book.add(contact("DL0CALL", noon + 60)); }), "");

    // Digital and Morse know when a new one begins, also in the same minute. One that is saved again because
    // its answer was lost is still the same.
    const auto again = [&](int64_t at) { book.add(contact("JA0CALL", at), {}, Logbook::Same::second); };
    const int64_t begins = noon + 7 * 3600;
    CHECK_EQ(refusal([&] { again(begins); }), "");
    CHECK_EQ(refusal([&] { again(begins + 10); }), "");
    CHECK_EQ(refusal([&] { again(begins + 10); }), "That contact is saved already.");
    json two = book.contacts({{"since", begins}, {"until", begins + 60}})["contacts"];
    CHECK_EQ(two.size(), size_t{2});
    for (const auto& one : two) book.remove(one["id"]);

    book.set_countries(json::array({{{"call", "DL0CALL"}, {"name", "Germany"}, {"iso", "DE"}}}));
    CHECK_EQ(book.contacts({{"country", "Germany"}})["total"], json(3));
    CHECK_EQ(book.without_country(), json({"JA0CALL"}));
    book.change({{"id", id}, {"my_reference", "EU-005"}});  // an island, which no site for parks may get
    CHECK_EQ(book.contact(id)["my_kind"], json("island"));
    CHECK_EQ(book.contact(id)["my_pota_ref"], json(""));
    book.change({{"id", id}, {"comment", "Changed"}, {"my_reference", "G/AB-123"}});
    CHECK_EQ(book.contact(id)["comment"], json("Changed"));
    CHECK_EQ(book.contact(id)["freq"], json("14.285000"));
    CHECK_EQ(book.contact(id)["name"], json("Anna"));
    CHECK_EQ(book.contact(id)["country"], json("Germany"));
    // One activation, for a file of its own.
    CHECK_EQ(book.contacts({{"my_reference", "G/AB-123"}})["total"], json(1));
    CHECK_EQ(book.summary({{"by", "my_reference"}})[1]["name"], json("G/AB-123"));
    book.change({{"id", id}, {"call", "SM0CALL"}});
    CHECK_EQ(book.contact(id)["country"], json(""));
    CHECK(!refusal([&] { book.change({{"id", id}, {"call", "?"}}); }).empty());
    CHECK_EQ(book.contact(id)["call"], json("SM0CALL"));
    book.remove(id);
    CHECK_EQ(book.contact(id), json());
    CHECK_EQ(refusal([&] { book.remove(id); }), "That entry isn't there any more.");
    CHECK_EQ(refusal([&] { book.change({{"id", id}, {"name", "Anna"}}); }),
             "That entry isn't there any more.");
}

void test_contacts_map() {
    Logbook book = open("map");
    book.import_adif(
        "<CALL:7>DL0CALL<QSO_DATE:8>20251231<TIME_ON:4>1200<BAND:3>20m<MODE:3>SSB<GRIDSQUARE:4>JO62"
        "<LOTW_QSL_RCVD:1>Y<EOR>");
    json near = contact("DL0CALL", noon + 600, 7'047'500, "ft4");
    near.update({{"gridsquare", "JO62"}, {"my_gridsquare", "IO91WM"}});
    book.add(near);
    book.add(contact("EA0CALL", noon + 60));
    book.add(contact("K0CALL", noon + 120));  // nobody knows where
    book.set_countries(
        json::array({{{"call", "DL0CALL"}, {"name", "Germany"}, {"iso", "DE"}, {"lat", 51.0}, {"lon", 10.0}},
                     {{"call", "EA0CALL"}, {"name", "Spain"}, {"iso", "ES"}, {"lat", 40.0}, {"lon", -4.0}},
                     {{"call", "K0CALL"}, {"name", ""}}}));
    const json map = book.contacts_map(json::object());
    CHECK_EQ(calls(map), "DL0CALL EA0CALL ");
    if (map.size() != 2) return;
    CHECK_EQ(map[0]["mode"], json("FT4"));  // the newest of the two
    CHECK_EQ(map[0]["hz"], json(7'047'500));
    CHECK_EQ(map[0]["times"], json(2));
    CHECK_EQ(map[0]["confirmed"], json(true));  // either will do
    CHECK_EQ(map[0]["placed"], json("grid"));
    CHECK_EQ(map[0]["km"], json(904));
    CHECK(map[0]["lat"] > 52.0);
    CHECK_EQ(map[1]["confirmed"], json(false));
    CHECK_EQ(map[1]["placed"], json("country"));
    CHECK_EQ(map[1]["lat"], json(40.0));
    CHECK_EQ(map[1]["country"], json("Spain"));
    CHECK_EQ(calls(book.contacts_map({{"band", "40m"}})), "DL0CALL ");
    // With another callsign it's no longer in Spain.
    book.change({{"id", map[1]["id"]}, {"call", "F0CALL"}});
    CHECK_EQ(calls(book.contacts_map(json::object())), "DL0CALL ");
}

void test_summary_and_worked() {
    Logbook book = open("summary");
    book.add(contact("DL0CALL", noon, 14'285'000, "USB"));
    book.add(contact("DL0CALL", noon + 86400, 3'760'000, "LSB"));
    book.add(contact("F0CALL", noon + 86400 * 40, 14'074'000, "FT8"));
    book.set_countries(
        {{{"call", "DL0CALL"}, {"name", "Germany"}}, {{"call", "F0CALL"}, {"name", "France"}}});
    CHECK_EQ(book.summary({{"by", "band"}}), json::parse(R"([
        {"name":"80m","contacts":1,"calls":1,"last":1767268800},
        {"name":"20m","contacts":2,"calls":2,"last":1770638400}])"));
    CHECK_EQ(book.summary({{"by", "country"}})[0],
             json({{"name", "Germany"}, {"contacts", 2}, {"calls", 1}, {"last", noon + 86400}}));
    const auto names = [&](const json& which) {
        std::string all;
        for (const auto& row : book.summary(which)) all += row["name"].get<std::string>() + " ";
        return all;
    };
    CHECK_EQ(names({{"by", "day"}}), "2026-02-09 2026-01-01 2025-12-31 ");
    CHECK_EQ(names({{"by", "month"}}), "2026-02 2026-01 2025-12 ");
    CHECK_EQ(names({{"by", "year"}}), "2026 2025 ");
    CHECK_EQ(names({{"by", "mode"}, {"band", "20m"}}), "FT8 USB ");
    CHECK(!refusal([&] { book.summary({{"by", "time; DROP TABLE contacts"}}); }).empty());
    CHECK_EQ(book.bands("contacts"), json({"80m", "20m"}));

    const json worked = book.worked({{"calls",
                                      {{{"call", "DL0CALL"}, {"country", "Germany"}},
                                       {{"call", "F1CALL"}, {"country", "France"}},
                                       {{"call", "EA0CALL"}, {"country", "Spain"}},
                                       {{"call", "N0CALL"}}}},
                                     {"band", "20m"},
                                     {"mode", "SSB"}});
    CHECK_EQ(worked["DL0CALL"], json({{"times", 2},
                                      {"last", noon + 86400},
                                      {"here", true},
                                      {"last_here", noon},
                                      {"new_country", false}}));
    CHECK_EQ(worked["F1CALL"]["times"], json(0));
    CHECK_EQ(worked["F1CALL"]["here"], json(false));
    CHECK_EQ(worked["F1CALL"]["last_here"], json());
    CHECK_EQ(worked["F1CALL"]["new_country"], json(false));
    CHECK_EQ(worked["EA0CALL"]["new_country"], json(true));
    CHECK_EQ(worked["N0CALL"]["new_country"], json(false));
}

void test_heard() {
    Logbook book = open("heard");
    const int64_t now = std::time(nullptr);
    const json one = {{"call", "JA0CALL"}, {"grid", "PM95"}, {"hz", 14'074'000},
                      {"mode", "FT8"},     {"snr", -14},     {"time", now - 100}};
    json again = one;
    again.update({{"time", now - 40}, {"snr", 3}, {"grid", ""}});
    CHECK_EQ(book.heard.add({one, again}, "digital"), 2);
    const json row = book.heard.list(json::object(), "IO91WM")["heard"][0];
    CHECK_EQ(row["times"], json(2));
    CHECK_EQ(row["first"], json(now - 100));
    CHECK_EQ(row["last"], json(now - 40));
    CHECK_EQ(row["strength"], json("+3 dB"));
    CHECK_EQ(row["grid"], json("PM95"));  // a message without one doesn't take it away
    CHECK_EQ(row["placed"], json("grid"));
    CHECK(row["km"] > 9000 && row["km"] < 10000);

    // Bad ones are left out, the good one among them stays.
    json good = one;
    good["call"] = "EA0CALL";
    good["mode"] = "JS8";
    good.erase("snr");
    good.erase("grid");
    good["dbm"] = -85;
    good["time"] = now + 5000;  // nobody is heard in the future
    CHECK_EQ(book.heard.add({json(5),
                             json::object(),
                             {{"call", "<...>"}, {"hz", 1}, {"mode", "FT8"}},
                             {{"call", "N0CALL"}, {"hz", "x"}, {"mode", "FT8"}},
                             {{"call", "N0CALL"}, {"hz", -5}, {"mode", "FT8"}},
                             good},
                            "digital"),
             1);
    const json js8 = book.heard.list({{"mode", "JS8"}}, "")["heard"];
    CHECK_EQ(calls(js8), "EA0CALL ");
    CHECK_EQ(js8[0]["strength"], json("S7"));
    CHECK(js8[0]["last"] <= std::time(nullptr));
    CHECK(!refusal([&] { book.heard.add(json(std::vector<int>(1001, 1)), "digital"); }).empty());
    json loud = good;
    loud.update({{"call", "OK0CALL"}, {"dbm", 1e300}});
    book.heard.add(json::array({loud}), "digital");
    CHECK_EQ(book.heard.list({{"search", "OK0"}}, "")["heard"][0]["strength"], json(""));

    // On the map by grid square, else in the middle of the country, else not at all.
    book.set_countries(
        json::array({{{"call", "EA0CALL"}, {"name", "Spain"}, {"iso", "ES"}, {"lat", 40.0}, {"lon", -4.0}}}));
    CHECK_EQ(calls(book.heard.map(json::object(), "")), "EA0CALL JA0CALL ");
    CHECK_EQ(book.heard.list({{"search", "spain"}}, "")["heard"][0]["placed"], json("country"));

    // Never more than 10,000 rows, and the oldest go.
    for (int part = 0; part < 11; ++part) {
        json many = json::array();
        for (int i = 0; i < 1000; ++i)
            many.push_back({{"call", "K" + std::to_string(part) + "X" + std::to_string(i)},
                            {"hz", 7'074'000},
                            {"mode", "FT8"},
                            {"time", now - 90'000 + part}});
        book.heard.add(many, "digital");
    }
    const json most = book.heard.list(json::object(), "");
    CHECK_EQ(most["total"], json(10'000));
    CHECK_EQ(calls({most["heard"][0], most["heard"][1]}), "OK0CALL EA0CALL ");  // the newer of two at once
    CHECK_EQ(book.heard.list({{"search", "K0X"}}, "")["total"], json(0));
    CHECK_EQ(book.heard.list({{"search", "K10X"}}, "")["total"], json(1000));
    CHECK_EQ(book.bands("heard"), json({"40m", "20m"}));
    CHECK_EQ(book.contacts(json::object())["total"], json(0));
    book.heard.clear();
    CHECK_EQ(book.heard.list(json::object(), "")["total"], json(0));
}

void test_writing_adif() {
    json c = contact("DL0CALL", noon + 61, 14'285'000, "USB");
    c.update({{"at_off", noon + 125},
              {"rst_sent", "59"},
              {"rst_rcvd", "57"},
              {"name", "J\xc3\xbcrgen"},
              {"qth",
               "\xc5\x81\xc3\xb3"
               "d\xc5\xba \xe6\x97\xa5"},
              {"tx_pwr", 5},
              {"reference", "DE-0123"},
              {"my_reference", "G/AB-123"},
              {"station_callsign", "N0CALL"},
              {"gridsquare", "JO62"},
              {"my_gridsquare", "IO91WM"}});
    const std::string text = adif_file(json::array({check_contact(c, empty_contact())}), {}, noon);
    const std::string want =
        "<CALL:7>DL0CALL <QSO_DATE:8>20251231 <TIME_ON:6>120101 <QSO_DATE_OFF:8>20251231 <TIME_OFF:6>120205 "
        "<BAND:3>20m <FREQ:9>14.285000 <MODE:3>SSB <SUBMODE:3>USB <RST_SENT:2>59 <RST_RCVD:2>57 "
        "<TX_PWR:1>5 "
        "<NAME:6>Jurgen <QTH:6>Lodz ? <GRIDSQUARE:4>JO62 <POTA_REF:7>DE-0123 <SIG:4>POTA <SIG_INFO:7>DE-0123 "
        "<MY_SOTA_REF:8>G/AB-123 <STATION_CALLSIGN:6>N0CALL <MY_GRIDSQUARE:6>IO91WM <EOR>\n";
    CHECK_EQ(text.substr(text.find("<EOH>") + 6), want);
    CHECK(text.front() != '<');
}

void test_reading_adif() {
    // No header, small letters, types, no spaces, minutes only, kHz, a comment between, Latin-1 and an odd
    // field.
    const AdifLog log = read_adif(
        "<call:7:S>dl0call<qso_date:8:d>20251231<time_on:4>1201<band:3>20M<freq:7>14285.0<mode:3>SSB"
        "<name:6>J\xfcrgen<iota:6>EU-005<cqz:2>14<eor>\n"
        "// not a tag < 5 and > 3\n"
        "<CALL:6>N0CALL <QSO_DATE:8>20250230 <EOR>"  // there's no 30 February
        "<CALL:7>EA0CALL <QSO_DATE:8>20251231 <TIME_ON:6>235959 <BAND:3>40m <MODE:4>MFSK <SUBMODE:3>JS8 "
        "<GRIDSQUARE:4>??11 <COMMENT:11>two\r\nlines <SOTA_REF:8>G/AB-123 <EOR>"
        "<CALL:6>N0CALL <QSO_DATE:8>20251231 <NAME:4000000000>x <EOR>"  // cut off
        "<CALL:6>N0CALL");
    CHECK_EQ(log.unreadable, 3);
    CHECK_EQ(calls(log.contacts), "DL0CALL EA0CALL ");
    if (log.contacts.size() != 2) return;
    const json &a = log.contacts[0], &b = log.contacts[1];
    CHECK_EQ(a["freq"], json("14.285000"));
    CHECK_EQ(a["band"], json("20m"));
    CHECK_EQ(a["at"], json(noon + 60));
    CHECK_EQ(a["time_on"], json("1201"));  // as it came
    CHECK_EQ(a["name"], json("J\xc3\xbcrgen"));
    CHECK_EQ(a["iota"], json("EU-005"));
    CHECK_EQ(a["fields"], json({{"CQZ", "14"}}));
    CHECK_EQ(b["freq"], json(""));
    CHECK_EQ(b["mode"], json("MFSK"));
    CHECK_EQ(b["submode"], json("JS8"));
    CHECK_EQ(b["comment"], json("two  lines"));
    CHECK_EQ(b["sota_ref"], json("G/AB-123"));

    // Nonsense in one field doesn't cost the whole contact.
    const std::string start = "<CALL:6>N0CALL <QSO_DATE:8>20251231 ";
    for (const char* odd : {"<FREQ:3>nan", "<FREQ:5>1e300", "<FREQ:3>-14", "<TX_PWR:3>nan", "<TX_PWR:3>inf",
                            "<TX_PWR:2>5W", "<TIME_OFF:4>9999", "<TIME_ON:4>9999", "<GRIDSQUARE:4>??11",
                            "<BAND:9>no such b", "<MODE:0>", "<SIG_INFO:1>,"})
        check_equal(read_adif(start + odd + "<EOR>").contacts.size(), size_t{1}, odd, __FILE__, __LINE__);

    // Some programs count letters, where ADIF says bytes, and write numbers as in their own country.
    const AdifLog counted = read_adif(
        "<CALL:7>DL0CALL <QSO_DATE:8>20251231 <NAME:6>J\xc3\xbcrgen <QTH:4>K\xc3\xb6ln <NOTES:2>\xc3\xa9\xc3"
        "\xa9<FREQ:6>14,285 <COMMENT:3>\xc3\xa4\xc3\xb6\xc3\xbc<EOR>"
        "<CALL:7>DL1CALL <QSO_DATE:8>20251231 <NAME:7>J\xc3\xbcrgen <COMMENT:2>\xc3\xa9<EOR>");
    CHECK_EQ(calls(counted.contacts), "DL0CALL DL1CALL ");
    if (counted.contacts.size() != 2) return;
    CHECK_EQ(counted.contacts[0]["name"], json("J\xc3\xbcrgen"));
    CHECK_EQ(counted.contacts[0]["qth"], json("K\xc3\xb6ln"));
    CHECK_EQ(counted.contacts[0]["notes"], json("\xc3\xa9\xc3\xa9"));
    CHECK_EQ(counted.contacts[0]["comment"], json("\xc3\xa4\xc3\xb6\xc3\xbc"));
    CHECK_EQ(counted.contacts[0]["freq"], json("14.285"));
    CHECK_EQ(counted.contacts[0]["band"], json("20m"));
    CHECK_EQ(counted.contacts[1]["name"], json("J\xc3\xbcrgen"));
    CHECK_EQ(counted.contacts[1]["comment"], json("\xc3\xa9"));

    // Nothing at all may upset it.
    const std::string whole = "A header <EOH> <CALL:6>N0CALL <QSO_DATE:8>20251231 <TIME_ON:4>1200 <EOR>";
    for (size_t n = 0; n < whole.size(); ++n) CHECK(read_adif(whole.substr(0, n)).contacts.empty());
    CHECK_EQ(read_adif(whole).contacts.size(), size_t{1});
    for (const char* odd : {"", "<", "<>", "<<<<", "<:>", "<CALL:>", "<CALL:-5>x<EOR>",
                            "<CALL:99999999999999999999>x", "<EOR><EOR>", "<EOH>", "\xff\xfe<EOR>"})
        CHECK(read_adif(odd).contacts.empty());
    uint32_t dice = 1;
    for (int i = 0; i < 300; ++i) {
        std::string broken = whole + whole;
        for (int k = 0; k < 4; ++k) {
            dice = dice * 1664525 + 1013904223;
            broken[dice % broken.size()] = static_cast<char>(dice >> 24);
        }
        read_adif(broken);
    }
}

void test_there_and_back() {
    Logbook here = open("here"), there = open("there");
    json c = contact("DL0CALL", noon, 14'285'123, "USB");
    c.update({{"name", "Anna"}, {"reference", "DLFF-0123"}, {"tx_pwr", 0.5}, {"comment", "a <b:5> c"}});
    here.add(c);
    here.add(contact("F0CALL/P", noon + 5, 7'074'000, "FT4"));
    here.add(contact("OK0CALL", noon + 9, 3'580'000, "Olivia 16/500"));
    here.import_adif(
        "<USERDEF1:20:E>MY_KEY,{UP,SIDEWAYS}<USERDEF2:6:S>UNUSED<EOH><CALL:6>N0CALL<QSO_DATE:8>19650101"
        "<BAND:3>80m<MODE:2>CW<my_key:2>UP<LOTW_QSL_RCVD:1>Y<APP_Other_Thing:1:N>5<NOTES:8>One\r\nTwo<"
        "COUNTRY:7>GERMANY"
        "<POTA_REF:15>US-0001,US-0002<EOR>");
    here.set_countries(json::array({{{"call", "N0CALL"}, {"name", "Germany"}, {"iso", "DE"}}}));
    CHECK_EQ(here.contacts({{"country", "Germany"}})["contacts"][0]["reference"], json("US-0001"));
    const json file = here.export_adif(json::object());
    CHECK_EQ(file["contacts"], json(4));
    CHECK(file["name"].get<std::string>().ends_with(".adi"));
    CHECK_EQ(there.import_adif(file["text"], true),
             json({{"added", 4}, {"already", 0}, {"heard", 0}, {"unreadable", 0}}));
    CHECK_EQ(there.contacts(json::object())["total"], json(0));
    CHECK_EQ(there.import_adif(file["text"]),
             json({{"added", 4}, {"already", 0}, {"heard", 0}, {"unreadable", 0}}));
    CHECK_EQ(there.import_adif(file["text"]),
             json({{"added", 0}, {"already", 4}, {"heard", 0}, {"unreadable", 0}}));
    const std::string back = there.export_adif(json::object())["text"], text = file["text"];
    CHECK_EQ(back.substr(back.find("<EOH>")), text.substr(text.find("<EOH>")));
    // What we don't know, and how it stands elsewhere, goes along as it came.
    for (const char* kept :
         {"<USERDEF1:20:E>MY_KEY,{UP,SIDEWAYS}", "<MY_KEY:2>UP", "<LOTW_QSL_RCVD:1>Y", "<APP_OTHER_THING:1>5",
          "<NOTES:8>One\r\nTwo", "<COUNTRY:7>GERMANY", "<POTA_REF:15>US-0001,US-0002 "})
        check_that(back.find(kept) != std::string::npos, kept, __FILE__, __LINE__);
    CHECK(back.find("UNUSED") == std::string::npos);
    CHECK_EQ(here.export_adif({{"band", "40m"}})["contacts"], json(1));
    // Another program's log of the same contact, whose clock was 14 minutes off. An hour later it's a new
    // one.
    const auto from_theirs = [&](const char* time) {
        return there.import_adif("<CALL:7>DL0CALL<QSO_DATE:8>20251231<TIME_ON:4>" + std::string(time) +
                                 "<BAND:3>20m<MODE:3>SSB<EOR>")["added"];
    };
    CHECK_EQ(from_theirs("1214"), json(0));
    CHECK_EQ(from_theirs("1300"), json(1));
    CHECK_EQ(refusal([&] { here.import_adif("Dear diary"); }), "There are no contacts in that file.");
}

void test_backup() {
    const std::string folder = test_folder("books"), file = folder + "b.db";
    Logbook old = open("old"), now = open("now");
    old.add(contact("DL0CALL", noon));
    old.import_adif("<CALL:6>F0CALL<QSO_DATE:8>20251231<IOTA:6>EU-005<EOR>");
    old.heard.add({{{"call", "JA0CALL"}, {"hz", 14'074'000}, {"mode", "FT8"}, {"snr", -14}, {"time", noon}}},
                  "digital");
    old.heard.write({{{"call", "Radio Habana Cuba"}, {"hz", 11'760'000}, {"at", noon}, {"mode", "AM"}},
                     {{"call", "DL0CALL"}, {"band", "80m"}, {"at", noon}, {"mode", "SSB"}, {"note", "Mine"}}},
                    false);
    old.export_to(file);
    now.add(contact("DL0CALL", noon));
    now.add(contact("EA0CALL", noon));
    CHECK_EQ(now.import_from(file), 1);
    CHECK_EQ(now.contacts(json::object())["total"], json(3));
    const json band_only = now.heard.list({{"band", "80m"}}, "")["heard"];
    CHECK_EQ(calls(band_only), "DL0CALL ");
    CHECK_EQ(band_only[0]["note"], json("Mine"));
    CHECK_EQ(band_only[0]["hz"], json(0));
    CHECK_EQ(now.heard.list({{"source", "you"}}, "")["total"], json(2));
    CHECK_EQ(now.heard.list({{"source", "digital"}}, "")["heard"][0]["times"], json(1));
    CHECK_EQ(now.import_from(file), 0);  // and nothing of it a second time
    CHECK_EQ(now.heard.list(json::object(), "")["total"], json(3));
    CHECK(now.export_adif(json::object())["text"].get<std::string>().find("<IOTA:6>EU-005") !=
          std::string::npos);
    std::ofstream(file, std::ios::trunc) << "no";
    CHECK_EQ(refusal([&] { now.import_from(file); }), "This file is damaged.");

    // Anybody can make such a file. What's in it goes out again as ADIF, where nothing may pass for a contact
    // that nobody had, and Heard is by time.
    old.export_to(file);
    sqlite3* theirs = nullptr;
    sqlite3_open(file.c_str(), &theirs);
    CHECK_EQ(sqlite3_exec(
                 theirs,
                 "UPDATE contacts SET fields='{\"X:1>y<EOR><CALL:6>N0FAKE<QSO_DATE:8>20251231<EOR><X\":\"y\","
                 "\"NAME_INTL\":\"a\\u0007b\"}' WHERE call='F0CALL';"
                 "INSERT INTO own_fields VALUES('Y:1>y<EOH>','S Y');"
                 "INSERT INTO heard(source,call,band,mode,hz,grid,first,last) VALUES"
                 "('digital','Q9XYZ','20m','FT8',14074000,'',1767182400,9000000000000000000),"
                 "('digital','Q0ABC','20m','FT8',14074000,'',-5,1767182400),"
                 "('satellite','Q0ABC','20m','FT4',14074000,'',1767182400,1767182400);"
                 "UPDATE heard SET mode=x'00ff' WHERE call='DL0CALL'",
                 nullptr, nullptr, nullptr),
             SQLITE_OK);
    sqlite3_close(theirs);
    Logbook fresh = open("fresh");
    CHECK_EQ(fresh.import_from(file), 2);
    const std::string text = fresh.export_adif(json::object())["text"];
    CHECK_EQ(calls(read_adif(text).contacts), "F0CALL DL0CALL ");
    CHECK(text.find("N0FAKE") == std::string::npos);
    CHECK(text.find("<NAME_INTL:3>a b") != std::string::npos);
    CHECK_EQ(calls(fresh.heard.list(json::object(), "")["heard"]), "JA0CALL Radio Habana Cuba ");
}

// The radio's processor is some 10 to 20 times slower than a computer's, and this is with memory checks on.
void test_a_big_log() {
    Logbook book = open("big");
    std::string file = "Big<EOH>";
    for (int i = 0; i < 20'000; ++i) {
        const std::string call = "N" + std::to_string(i % 10) + "A" +
                                 std::string(1, static_cast<char>('A' + i % 26)) + std::to_string(i);
        char time[32];
        std::snprintf(time, sizeof time, "%02d%02d%02d", i / 3600, i / 60 % 60, i % 60);
        file += "<CALL:" + std::to_string(call.size()) + ">" + call + "<QSO_DATE:8>20251231<TIME_ON:6>" +
                time + "<FREQ:6>14.285<MODE:3>SSB<EOR>\n";
    }
    const auto took = [](auto fn) {
        const auto begin = std::chrono::steady_clock::now();
        fn();
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
    };
    // On the radio that takes longer than systemd waits before it calls a program dead.
    const std::string path = "@ox62-logbook-test-" + std::to_string(getpid());
    const int alive = socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK, 0), room = 1 << 20;
    sockaddr_un address{.sun_family = AF_UNIX, .sun_path = {}};
    std::snprintf(address.sun_path, sizeof address.sun_path, "%s", path.c_str());
    address.sun_path[0] = 0;  // how the @ is written here
    const auto length = socklen_t(offsetof(sockaddr_un, sun_path) + path.size());
    CHECK_EQ(bind(alive, reinterpret_cast<const sockaddr*>(&address), length), 0);
    setsockopt(alive, SOL_SOCKET, SO_RCVBUF, &room, sizeof room);
    setenv("NOTIFY_SOCKET", path.c_str(), 1);
    // There's only room for a few in the socket.
    std::atomic<bool> done = false;
    int signs = 0;
    std::thread systemd([&] {
        char said[64];
        while (!done || recv(alive, said, sizeof said, MSG_PEEK) > 0)
            if (const auto n = recv(alive, said, sizeof said, 0); n > 0)
                signs += std::string_view(said, size_t(n)) == "WATCHDOG=1";
            else
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
    });
    const double import = took([&] { CHECK_EQ(book.import_adif(file)["added"], json(20'000)); });
    done = true;
    systemd.join();
    unsetenv("NOTIFY_SOCKET");
    close(alive);
    CHECK_EQ(signs, 100);
    const double find = took([&] { CHECK_EQ(book.contacts({{"search", "19999"}})["total"], json(1)); });
    const double page =
        took([&] { CHECK_EQ(book.contacts({{"offset", 100}})["contacts"].size(), size_t{100}); });
    const double count = took([&] { CHECK_EQ(book.summary({{"by", "day"}}).size(), size_t{1}); });
    std::printf("20,000 contacts: import %.0f ms, find %.0f ms, a page %.0f ms, count %.0f ms\n", import,
                find, page, count);
}

// A real log, or ADIF's own test file: logbook_test some.adi. In, out again and in once more, and nothing may
// be different. What went out is put beside it, to be compared.
int real_file(const char* name) {
    const std::string text = contents(name);
    Logbook first = open("real-1"), second = open("real-2");
    std::printf("in: %s\n", first.import_adif(text).dump().c_str());
    const std::string out = first.export_adif(json::object())["text"];
    std::printf("and in again: %s\n", second.import_adif(out).dump().c_str());
    const std::string back = second.export_adif(json::object())["text"];
    CHECK(back.substr(back.find("<EOH>")) == out.substr(out.find("<EOH>")));
    std::ofstream(name + std::string(".out"), std::ios::binary) << out;
    return checks_failed();
}
}  // namespace

int main(int argc, char** argv) {
    if (argc > 1) return real_file(argv[1]);
    test_modes();
    test_what_a_contact_may_be();
    test_kinds_of_places();
    test_contacts();
    test_contacts_map();
    test_summary_and_worked();
    test_heard();
    test_writing_adif();
    test_reading_adif();
    test_there_and_back();
    test_backup();
    test_a_big_log();
    return checks_failed();
}
