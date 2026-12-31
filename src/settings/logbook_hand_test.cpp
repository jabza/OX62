// What a person types: contacts and what they heard, one at a time or a page from a paper log, and correcting
// it. And what may go to the online logbooks, because from then on nothing can be corrected.
#include <sqlite3.h>

#include <chrono>
#include <ctime>

#include "contact.hpp"
#include "help_test.hpp"
#include "log_words.hpp"
#include "logbook.hpp"

using namespace ox;

namespace {
const std::string saved_already = "That contact is saved already.";
const std::string gone = "That entry isn't there any more.";

Logbook open(const std::string& name) {
    std::string trouble;
    return Logbook(
        open_or_repair(test_folder(name) + "logbook.db", logbook_layout, "Your Logbook was", trouble));
}

int64_t now() {
    return std::time(nullptr);
}
json paper(const std::string& call, const std::string& date, const std::string& time, json more = {}) {
    json c = {{"call", call}, {"qso_date", date}, {"time_on", time}, {"freq", "20m"}, {"mode", "SSB"}};
    if (!more.is_null()) c.update(more);
    return c;
}
std::string calls(const json& list) {
    std::string all;
    for (const auto& c : list) all += c["call"].get<std::string>() + " ";
    return all;
}
std::string words_for(const json& change) {
    json c = paper("DL0CALL", "20190503", "1431");
    c.update(change);
    for (const auto& [name, value] : change.items())
        if (value.is_null()) c.erase(name);
    return refusal([&] { check_contact(c, empty_contact()); });
}

// The sentences are those in the specification, in the order in which a form is filled in.
void test_words() {
    CHECK_EQ(words_for(json::object()), "");
    CHECK_EQ(words_for({{"call", nullptr}}), "Add their callsign first.");
    CHECK_EQ(words_for({{"call", ""}}), "Add their callsign first.");
    for (const char* bad : {"AB", "CALL", "12345", "/N0CALL", "N0CALL/", "N0 CALL"})
        check_equal(words_for({{"call", bad}}), "That isn't a callsign.", bad, __FILE__, __LINE__);
    CHECK_EQ(words_for({{"time_on", nullptr}}), "Add the time first.");
    CHECK_EQ(words_for({{"time_on", nullptr}, {"qso_date", nullptr}}), "Add the date and time first.");
    CHECK_EQ(words_for({{"freq", nullptr}}), "Add the frequency first.");
    CHECK_EQ(words_for({{"mode", nullptr}}), "Add the mode first.");
    CHECK_EQ(words_for({{"qso_date", "20190231"}}), "There's no such date. Type it like 2019-05-03.");
    CHECK_EQ(words_for({{"time_on", "2510"}}), "There's no such time.");
    CHECK_EQ(words_for({{"qso_date", "19291231"}}), "The logbook goes back to 1930.");
    CHECK_EQ(words_for({{"qso_date", "20890101"}}), "That time is still to come.");
    CHECK_EQ(words_for({{"gridsquare", "ZZ99"}}), "A grid square looks like this: IO91WM.");
    CHECK_EQ(words_for({{"tx_pwr", "lots"}}), "That power isn't right.");
    CHECK_EQ(words_for({{"freq", "21m"}}), "That isn't a band.");
    CHECK_EQ(words_for({{"freq", "a lot"}}), "That isn't a frequency.");
    CHECK_EQ(words_for({{"mode", "SINGING"}}), "That isn't a mode.");
}

// As paper logs have it.
void test_frequency_or_band() {
    const auto read = [](const std::string& typed) {
        const json c =
            check_contact(paper("DL0CALL", "20190503", "1431", {{"freq", typed}}), empty_contact());
        return c["freq"].get<std::string>() + " " + c["band"].get<std::string>();
    };
    CHECK_EQ(read("14"), " 20m");
    CHECK_EQ(read("3.5"), " 80m");
    CHECK_EQ(read("40m"), " 40m");
    CHECK_EQ(read("40 M"), " 40m");
    CHECK_EQ(read("14.285"), "14.285000 20m");
    CHECK_EQ(read("14285"), "14.285000 20m");
    CHECK_EQ(read("14,285"), "14.285000 20m");
    CHECK_EQ(read("1240"), "1240.000000 23cm");
    CHECK_EQ(read("144"), " 2m");
}

void test_my_hill() {
    Logbook book = open("hill");
    const auto add = [&](const char* call, int64_t at, json more = {}) {
        json c = {{"call", call}, {"at", at}, {"hz", 7'030'000}, {"mode", "cw"}};
        if (!more.is_null()) c.update(more);
        return book.contact(book.add(c));
    };
    add("DL0CALL", now() - 3 * 3600, {{"my_reference", "G/AB-123"}});
    CHECK_EQ(add("DL1CALL", now() - 60)["my_reference"], json("G/AB-123"));
    // Emptied by hand, and that counts for the next one too.
    CHECK_EQ(add("DL2CALL", now() - 50, {{"my_reference", ""}})["my_reference"], json(""));
    CHECK_EQ(add("DL3CALL", now() - 40)["my_reference"], json(""));
    // Another day's contact says nothing about where you were then.
    add("DL4CALL", now() - 30, {{"my_reference", "DE-0123"}});
    CHECK_EQ(add("DL5CALL", now() - 30 * 3600)["my_reference"], json(""));

    Logbook later = open("hill-later");
    later.add({{"call", "DL0CALL"},
               {"at", now() - 7 * 3600},
               {"hz", 7'030'000},
               {"mode", "cw"},
               {"my_reference", "G/AB-123"}});
    const int64_t id = later.add({{"call", "DL1CALL"}, {"at", now()}, {"hz", 7'030'000}, {"mode", "cw"}});
    CHECK_EQ(later.contact(id)["my_reference"], json(""));  // more than six hours
}

void test_correcting() {
    Logbook book = open("correcting");
    book.import_adif(
        "<CALL:7>DL0CAIL<QSO_DATE:8>20190503<TIME_ON:4>2355<TIME_OFF:4>0100<BAND:3>20m<MODE:3>SSB<COUNTRY:7>"
        "Germany"
        "<DXCC:3>230<CQZ:2>14<QSL_VIA:6>N0CALL<STATE:2>BE<EQ_CALL:3>Joe<CONTEST_ID:3>ABC<POTA_REF:15>DE-0123,"
        "DE-0124"
        "<EOR>");
    const int64_t id = book.contacts(json::object())["contacts"][0]["id"];
    book.change({{"id", id}, {"name", "Anna"}, {"qth", "Berlin"}, {"filled", {"qth"}}});
    CHECK_EQ(book.contact(id)["filled"], json({"qth"}));
    const auto exported = [&] { return book.export_adif(json::object())["text"].get<std::string>(); };

    const auto lasts = [&] {
        const json c = book.contact(id);
        std::string date_off = c["qso_date_off"];
        int64_t off = *time_of(date_off.empty() ? c["qso_date"].get<std::string>() : date_off, c["time_off"]);
        if (off < c["at"]) off += 86'400;  // as in ADIF
        return (off - c["at"].get<int64_t>()) / 60;
    };
    CHECK_EQ(lasts(), int64_t{65});
    book.change({{"id", id}, {"qsl_rcvd", "Y"}, {"qslrdate", "20190601"}});
    CHECK_EQ(lasts(), int64_t{65});
    book.change({{"id", id}, {"qso_date", "20190506"}});
    CHECK_EQ(lasts(), int64_t{65});
    CHECK_EQ(book.contact(id)["qso_date_off"], json("20190507"));

    // The hill changes, and the second park is still there.
    book.change({{"id", id}, {"reference", "DE-0999"}});
    CHECK_EQ(book.contact(id)["reference"], json("DE-0999"));
    CHECK_EQ(book.contact(id)["pota_ref"], json("DE-0999,DE-0124"));

    // Another callsign: what was about the wrong one goes, and what you typed stays.
    book.change({{"id", id}, {"call", "DL0CALL"}});
    const json c = book.contact(id);
    CHECK_EQ(c["name"], json("Anna"));
    CHECK_EQ(c["qth"], json(""));
    CHECK_EQ(c["filled"], json::array());
    CHECK_EQ(c["dxcc"], json(""));
    for (const char* theirs : {"<COUNTRY", "<CQZ", "<QSL_VIA", "<STATE"})
        check_that(exported().find(theirs) == std::string::npos, theirs, __FILE__, __LINE__);
    CHECK(exported().find("<CONTEST_ID:3>ABC") != std::string::npos);

    // Refused, it stays as it was.
    const std::string before = exported();
    CHECK_EQ(refusal([&] { book.change({{"id", id}, {"name", "Eva"}, {"mode", "SINGING"}}); }),
             "That isn't a mode.");
    book.add(paper("EA0CALL", "20190506", "2355"));
    const int64_t other = book.contacts({{"search", "EA0CALL"}})["contacts"][0]["id"];
    CHECK_EQ(refusal([&] { book.change({{"id", other}, {"call", "DL0CALL"}}); }), saved_already);
    book.remove(other);
    CHECK_EQ(exported(), before);

    // An old log without a mode can still get a note.
    book.import_adif("<CALL:6>N0CALL<QSO_DATE:8>19650101<EOR>");
    const int64_t old = book.contacts({{"search", "N0CALL"}})["contacts"][0]["id"];
    CHECK_EQ(refusal([&] { book.change({{"id", old}, {"notes", "My first one"}}); }), "");

    // A number given in a contest has a field of its own.
    book.change({{"id", id}, {"rst_sent", "59 001"}, {"rst_rcvd", "59 NC"}});
    CHECK_EQ(book.contact(id)["rst_sent"], json("59 001"));
    CHECK(exported().find("<STX:3>001") != std::string::npos);
    CHECK(exported().find("<SRX_STRING:2>NC") != std::string::npos);
}

// ---- A page from a paper log

void test_many_lines() {
    Logbook book = open("lines");
    book.add(paper("F0CALL", "20190503", "1500"));
    book.set_countries(json::array({{{"call", "F0CALL"}, {"name", "France"}, {"iso", "FR"}}}));
    const json lines = {paper("DL0CALL", "20190503", "1431"), paper("F0CALL", "20190503", "1500"),
                        paper("F0CALL", "20190503", "1530"),  paper("EA0CALL", "20190503", "9999"),
                        paper("DL0CALL", "20190503", "1431"), 5};
    const json checked = book.add_lines(lines, {}, true);
    CHECK_EQ(book.contacts(json::object())["total"], json(1));
    CHECK_EQ(checked.size(), size_t{6});
    if (checked.size() != 6) return;
    CHECK_EQ(checked[0], json({{"country", ""}}));
    CHECK_EQ(checked[1]["why"], json(saved_already));
    CHECK(checked[1]["already"].is_number());
    CHECK_EQ(checked[2]["country"], json("France"));
    CHECK_EQ(checked[3]["why"], json("There's no such time."));
    CHECK_EQ(checked[4]["why"], json(saved_already));  // twice in the same page
    CHECK(checked[5].contains("why"));

    const json saved = book.add_lines(lines, {"lotw"}, false);
    CHECK(saved[0]["id"].is_number());
    CHECK_EQ(book.contacts(json::object())["total"], json(3));
    CHECK_EQ(book.contact(saved[0]["id"])["sites"][0]["state"], json("waiting"));

    json many = json::array();
    for (int i = 0; i < 500; ++i)
        many.push_back(paper("N0CALL", "20190504", std::to_string(1000 + i / 60 * 100 + i % 60),
                             {{"name", "Anna"}, {"notes", "Line " + std::to_string(i)}}));
    const auto begin = std::chrono::steady_clock::now();
    const json five_hundred = book.add_lines(many, {"lotw", "qrz"}, false);
    std::printf("500 typed lines: %.0f ms\n",
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count());
    CHECK_EQ(book.contacts(json::object())["total"], json(503));
    int already = 0;
    for (const auto& line : book.add_lines(many, {}, false)) already += line.contains("already");
    CHECK_EQ(already, 500);
    CHECK_EQ(book.contacts(json::object())["total"], json(503));
    many.push_back(many[0]);
    CHECK(!refusal([&] { book.add_lines(many, {}, false); }).empty());
}

// All of them, or none.
void test_a_full_card() {
    const std::string file = test_folder("full") + "logbook.db";
    std::string trouble;
    auto db = open_or_repair(file, logbook_layout, "Your Logbook was", trouble);
    const int64_t pages = db->row("PRAGMA page_count")["page_count"];
    db->rows("PRAGMA max_page_count=" + std::to_string(pages + 4));
    Logbook book(std::move(db));
    json many = json::array();
    for (int i = 0; i < 300; ++i)
        many.push_back(paper("N0CALL", "20190504", std::to_string(1000 + i / 60 * 100 + i % 60)));
    CHECK_EQ(refusal([&] { book.add_lines(many, {}, false); }), "The card is full. Make some room first.");
    CHECK_EQ(book.contacts(json::object())["total"], json(0));
}

// ---- The online logbooks

std::string state_at(Logbook& book, int64_t id, const std::string& site) {
    const json sites = book.contact(id)["sites"];
    for (const auto& one : sites)
        if (one["site"] == site) return one["state"];
    return "";
}

void test_waiting_and_locked() {
    Logbook book = open("sites");
    json c = paper("DL0CALL", "20190503", "1431",
                   {{"notes", "Only for me"}, {"comment", "Nice"}, {"name", "Anna"}});
    const int64_t id = book.add(c, {"lotw", "qrz"});
    const auto waiting = [&](const char* site, bool at_once) {
        return book.uploads.waiting({{"site", site}, {"now", at_once}});
    };
    CHECK_EQ(state_at(book, id, "lotw"), "waiting");
    CHECK_EQ(waiting("lotw", false).size(), size_t{0});  // not before its hour is over
    CHECK_EQ(waiting("eqsl", true).size(), size_t{0});
    const json goes = waiting("lotw", true);
    CHECK_EQ(calls(goes), "DL0CALL ");
    CHECK_EQ(goes[0]["name"], json("Anna"));
    // What is only for you never leaves the radio.
    CHECK(goes.dump().find("Only for me") == std::string::npos &&
          goes.dump().find("Nice") == std::string::npos);
    book.change({{"id", id}, {"name", "Eva"}});

    // On its way: from here on nothing can be changed, and what goes is what it was at that very moment.
    CHECK_EQ(book.uploads.done({{"id", id}, {"site", "qrz"}, {"state", "sending"}})["name"], json("Eva"));
    const std::string locked = "It's on QRZ, so it can't be changed here.";
    const std::pair<const char*, json> details[] = {
        {"call", "DL1CALL"},         {"name", "Anna"}, {"rst_sent", "57"}, {"at", 1}, {"notes", "x"},
        {"my_reference", "DE-0123"}, {"freq", "40m"}};
    for (const auto& [name, value] : details)
        check_equal(refusal([&] { book.change({{"id", id}, {name, value}}); }), locked, name, __FILE__,
                    __LINE__);
    CHECK_EQ(waiting("qrz", true).size(), size_t{0});
    // It says so only once, so nothing is ever sent twice.
    CHECK(!refusal([&] { book.uploads.done({{"id", id}, {"site", "qrz"}, {"state", "sending"}}); }).empty());

    // Refused by one and taken by the other: Sync now tries it again.
    book.uploads.done(
        {{"id", id}, {"site", "qrz"}, {"state", "refused"}, {"reason", "That key isn't right."}});
    CHECK_EQ(refusal([&] { book.change({{"id", id}, {"name", "Anna"}}); }), "");
    book.uploads.done({{"id", id}, {"site", "lotw"}, {"state", "sending"}});
    book.uploads.done({{"id", id}, {"site", "lotw"}, {"state", "sent"}, {"date", "20260101"}});
    CHECK_EQ(state_at(book, id, "lotw"), "sent");
    CHECK_EQ(state_at(book, id, "qrz"), "refused");
    CHECK_EQ(waiting("qrz", false).size(), size_t{0});
    CHECK_EQ(waiting("qrz", true).size(), size_t{1});
    CHECK_EQ(refusal([&] { book.change({{"id", id}, {"name", "Eva"}}); }),
             "It's on LoTW, so it can't be changed here.");
    CHECK(book.export_adif(json::object())["text"].get<std::string>().find(
              "<LOTW_QSL_SENT:1>Y <LOTW_QSLSDATE:8>20260101") != std::string::npos);
    // A paper card isn't a detail of the contact, and marking one sends nothing.
    CHECK_EQ(refusal([&] { book.change({{"id", id}, {"qsl_rcvd", "Y"}, {"qslrdate", "20260301"}}); }), "");
    CHECK_EQ(waiting("lotw", true).size(), size_t{0});
    CHECK_EQ(book.contacts_map(json::object()).size(), size_t{0});  // it has no place

    // Cut off by a restart: nobody knows whether it arrived.
    book.uploads.done({{"id", id}, {"site", "qrz"}, {"state", "sending"}});
    book.after_start();
    CHECK_EQ(state_at(book, id, "qrz"), "unknown");
    CHECK_EQ(waiting("qrz", true).size(), size_t{0});

    // The way to put it right.
    book.remove(id);
    CHECK_EQ(book.contact(id), json());
    CHECK_EQ(refusal([&] { book.add(c, {"lotw"}); }), "");
    CHECK_EQ(refusal([&] { book.uploads.done({{"id", id}, {"site", "qrz"}, {"state", "sent"}}); }), gone);
}

void test_locked_by_its_marks() {
    Logbook book = open("marks");
    const std::pair<const char*, const char*> marks[] = {{"<LOTW_QSL_SENT:1>Y", "LoTW"},
                                                         {"<EQSL_QSL_SENT:1>Y", "eQSL"},
                                                         {"<LOTW_QSL_RCVD:1>V", "LoTW"},
                                                         {"<QRZCOM_QSO_UPLOAD_STATUS:1>M", "QRZ"},
                                                         {"<QRZCOM_QSO_DOWNLOAD_STATUS:1>Y", "QRZ"},
                                                         {"<CLUBLOG_QSO_UPLOAD_STATUS:1>Y", "Club Log"},
                                                         {"<LOTW_QSL_SENT:1>N<EQSL_QSL_SENT:1>R", ""}};
    int minute = 10;
    for (const auto& [mark, site] : marks) {
        book.import_adif("<CALL:6>N0CALL<QSO_DATE:8>20190503<TIME_ON:4>" + std::to_string(minute++) +
                         "00<BAND:3>20m<MODE:2>CW" + mark + "<EOR>");
        const json c = book.contacts({{"limit", 1}})["contacts"][0];
        const std::string want =
            *site ? "It's on " + std::string(site) + ", so it can't be changed here." : "";
        check_equal(refusal([&] { book.change({{"id", c["id"]}, {"name", "Anna"}}); }), want, mark, __FILE__,
                    __LINE__);
    }
    // Nothing that came in with a file goes anywhere by itself. When you ask, only what isn't there yet.
    CHECK_EQ(book.uploads.waiting({{"site", "lotw"}, {"now", true}}).size(), size_t{0});
    CHECK_EQ(book.uploads.send_older("lotw"), int64_t{5});
    CHECK_EQ(book.uploads.waiting({{"site", "lotw"}}).size(), size_t{5});
    for (const auto& row : book.uploads.counts())
        if (row["site"] == "lotw")
            CHECK_EQ(row,
                     json({{"site", "lotw"}, {"sent", 2}, {"waiting", 5}, {"confirmed", 1}, {"older", 0}}));
}

// A contact in Morse's Chat is saved before it's over.
void test_open() {
    Logbook book = open("open");
    const int64_t id = book.add(
        {{"call", "DL0CALL"}, {"at", now()}, {"hz", 7'030'000}, {"mode", "cw"}, {"open", true}}, {"lotw"});
    CHECK_EQ(book.contact(id)["send_after"], json());
    book.change({{"id", id}, {"name", "Anna"}});
    CHECK_EQ(book.contact(id)["send_after"], json());
    book.change({{"id", id}, {"open", false}});
    CHECK(book.contact(id)["send_after"] >= now() + 3590);
    const int64_t cb =
        book.add({{"call", "Silver Fox"}, {"at", now()}, {"hz", 27'205'000}, {"mode", "usb"}}, {"lotw"});
    CHECK_EQ(book.contact(cb)["sites"], json::array());
    // Corrected to a frequency that no site takes, it doesn't wait any longer.
    book.change({{"id", id}, {"freq", "27.205"}});
    CHECK_EQ(book.contact(id)["sites"], json::array());
}

// ---- Files

void test_the_nearest_in_time() {
    Logbook book = open("nearest");
    const auto line = [](const char* time) {
        return "<CALL:7>DL0CALL<QSO_DATE:8>20190503<TIME_ON:4>" + std::string(time) +
               "<BAND:3>20m<MODE:3>SSB<EOR>";
    };
    CHECK_EQ(book.import_adif(line("1400") + line("1410") + line("1410"))["added"], json(2));
    CHECK_EQ(book.import_adif(line("1400") + line("1410"))["already"], json(2));
    CHECK_EQ(book.import_adif(line("1404"))["already"], json(1));  // their clock is off
    // Each of the two that are here counts once.
    CHECK_EQ(book.import_adif(line("1359") + line("1401") + line("1409"))["added"], json(1));
}

void test_only_heard() {
    Logbook book = open("swl");
    const std::string file =
        "<CALL:7>JA0CALL<QSO_DATE:8>20190503<TIME_ON:4>1400<BAND:3>20m<MODE:3>SSB<RST_SENT:2>57<NAME:4>Yuki"
        "<NOTES:5>Clear<SWL:1>Y<EOR>"
        "<CALL:7>DL0CALL<QSO_DATE:8>20190503<TIME_ON:4>1410<BAND:3>20m<MODE:3>SSB<EOR>";
    const json want = {{"added", 1}, {"already", 0}, {"heard", 1}, {"unreadable", 0}};
    CHECK_EQ(book.import_adif(file, true), want);
    CHECK_EQ(book.heard.list(json::object(), "")["total"], json(0));
    CHECK_EQ(book.import_adif(file), want);
    CHECK_EQ(calls(book.contacts(json::object())["contacts"]), "DL0CALL ");
    const json row = book.heard.list(json::object(), "")["heard"][0];
    CHECK_EQ(row["source"], json("you"));
    CHECK_EQ(row["signal"], json("57"));
    CHECK_EQ(row["name"], json("Yuki"));
    CHECK_EQ(row["note"], json("Clear"));
    CHECK_EQ(book.import_adif(file)["already"], json(2));
}

// ---- Heard

json hearing(const std::string& call, int64_t at, int64_t hz, const std::string& mode, json more = {}) {
    json row = {{"call", call}, {"at", at}, {"hz", hz}, {"mode", mode}};
    if (!more.is_null()) row.update(more);
    return row;
}
void decoded(Logbook& book, const std::string& call, int64_t at) {
    book.heard.add({{{"call", call}, {"hz", 14'074'000}, {"mode", "FT8"}, {"snr", -14}, {"time", at}}},
                   "digital");
}
json heard_rows(Logbook& book, const std::string& search = "") {
    return book.heard.list({{"search", search}}, "")["heard"];
}

void test_heard_by_hand() {
    Logbook book = open("heard-hand");
    const int64_t year_ago = now() - 365 * 86'400;
    const json habana = hearing("Radio Habana Cuba", year_ago, 11'760'000, "AM", {{"signal", "45444"}});
    CHECK(book.heard.write(json::array({habana}), true)[0].contains("country"));
    CHECK_EQ(heard_rows(book).size(), size_t{0});
    const int64_t id = book.heard.write(json::array({habana}), false)[0]["id"];
    CHECK_EQ(book.heard.write(json::array({habana}), false)[0]["why"], json("That entry is saved already."));
    CHECK_EQ(book.heard.write(json::array({{{"mode", "AM"}}}), false)[0]["why"],
             json("Add a callsign or a name first."));
    json row = heard_rows(book)[0];
    CHECK_EQ(row["source"], json("you"));
    CHECK_EQ(row["signal"], json("45444"));
    CHECK_EQ(row["band"], json(""));

    // Beside what a decoder read, never one with it.
    book.heard.write(json::array({hearing("dl0call", year_ago, 14'074'000, "FT8")}), false);
    decoded(book, "DL0CALL", now());
    CHECK_EQ(heard_rows(book, "DL0CALL").size(), size_t{2});

    book.heard.change({{"id", id}, {"note", "News"}, {"hz", 11'950'000}});
    row = heard_rows(book, "habana")[0];
    CHECK_EQ(row["hz"], json(11'950'000));
    CHECK_EQ(row["note"], json("News"));
    CHECK_EQ(row["last"], json(year_ago));
    CHECK_EQ(refusal([&] { book.heard.change({{"id", id}, {"call", ""}}); }),
             "Add a callsign or a name first.");
    book.heard.remove(id);
    CHECK_EQ(refusal([&] { book.heard.remove(id); }), gone);
    CHECK_EQ(refusal([&] { book.heard.change({{"id", id}, {"note", "x"}}); }), gone);
}

void test_correcting_a_decoder() {
    Logbook book = open("heard-decoder");
    decoded(book, "DL0CAL", now() - 500);
    decoded(book, "DL0CALL", now() - 300);
    decoded(book, "DL0CALL", now() - 200);
    const int64_t id = heard_rows(book, "DL0CAL")[1]["id"];
    CHECK_EQ(heard_rows(book)[1]["call"], json("DL0CAL"));
    CHECK_EQ(refusal([&] { book.heard.change({{"id", id}, {"hz", 7'074'000}}); }),
             "The radio measured this.");
    book.heard.change({{"id", id}, {"note", "Loud"}});
    decoded(book, "DL0CAL", now() - 100);  // hearing it again leaves what you wrote
    CHECK_EQ(heard_rows(book)[0]["note"], json("Loud"));
    book.heard.change({{"id", id}, {"call", "DL0CALL"}});
    json rows = heard_rows(book);
    CHECK_EQ(rows.size(), size_t{1});
    CHECK_EQ(rows[0]["id"], json(id));
    CHECK_EQ(rows[0]["times"], json(4));
    CHECK_EQ(rows[0]["note"], json("Loud"));
    decoded(book, "DL0CALL", now());
    CHECK_EQ(heard_rows(book).size(), size_t{1});
    CHECK_EQ(heard_rows(book)[0]["times"], json(5));
}

// Clearing takes only what the radio read by itself.
void test_clearing() {
    Logbook book = open("heard-clear");
    for (const char* call : {"JA0CALL", "EA0CALL", "F0CALL", "DL0CAL"}) decoded(book, call, now() - 100);
    book.heard.change({{"id", heard_rows(book, "EA0")[0]["id"]}, {"name", "Eva"}});
    book.heard.change({{"id", heard_rows(book, "DL0")[0]["id"]}, {"call", "DL0CALL"}});
    book.heard.write(json::array({hearing("Silver Fox", now() - 50, 27'205'000, "USB")}), false);
    CHECK_EQ(book.heard.clear(true), json({{"deleted", 2}, {"stay", 3}}));
    CHECK_EQ(heard_rows(book).size(), size_t{5});
    book.heard.clear();
    CHECK_EQ(calls(heard_rows(book)), "Silver Fox DL0CALL EA0CALL ");

    // Nor do 11,000 decodes push yours out.
    for (int part = 0; part < 11; ++part) {
        json many = json::array();
        for (int i = 0; i < 1000; ++i)
            many.push_back({{"call", "K" + std::to_string(part) + "X" + std::to_string(i)},
                            {"hz", 7'074'000},
                            {"mode", "FT8"},
                            {"time", now()}});
        book.heard.add(many, "digital");
    }
    CHECK_EQ(book.heard.list(json::object(), "")["total"], json(10'003));
    CHECK_EQ(heard_rows(book, "Silver").size(), size_t{1});
    // The page of the list with that entry.
    const int64_t fox = heard_rows(book, "Silver")[0]["id"];
    const json page = book.heard.list({{"limit", 10}, {"around", fox}}, "");
    CHECK(calls(page["heard"]).find("Silver Fox") != std::string::npos);
    CHECK(page["offset"] >= 9'980);
}

void test_countries_of_names() {
    Logbook book = open("heard-names");
    book.heard.write(
        {hearing("Radio Habana Cuba", now(), 11'760'000, "AM"),
         hearing("SPEEDBIRD12", now(), 121'500'000, "AM"), hearing("DL0CALL", now(), 7'100'000, "LSB")},
        false);
    const auto unknown = book.heard.without_country();
    CHECK_EQ(unknown.calls, json({"DL0CALL"}));
    CHECK_EQ(unknown.names.size(), size_t{2});
    book.heard.set_country("Radio Habana Cuba", false, "Cuba", {{"iso", "CU"}});
    CHECK_EQ(heard_rows(book, "habana")[0]["country"], json("Cuba"));
    book.heard.set_country("SPEEDBIRD12", false, "", json::object());
    CHECK_EQ(book.heard.without_country().names, json::array());
}
}  // namespace

int main() {
    test_words();
    test_frequency_or_band();
    test_my_hill();
    test_correcting();
    test_many_lines();
    test_a_full_card();
    test_waiting_and_locked();
    test_locked_by_its_marks();
    test_open();
    test_the_nearest_in_time();
    test_only_heard();
    test_heard_by_hand();
    test_correcting_a_decoder();
    test_clearing();
    test_countries_of_names();
    return checks_failed();
}
