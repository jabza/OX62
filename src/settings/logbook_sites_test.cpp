// What Online asks of the Logbook for the sites: what may go, what became of it, and who has confirmed.
#include <ctime>

#include "contact.hpp"
#include "help_test.hpp"
#include "log_words.hpp"
#include "logbook.hpp"

using namespace ox;

namespace {
constexpr int64_t noon = 1767182400;  // 2025-12-31 12:00

Logbook open(const std::string& name) {
    std::string trouble;
    return Logbook(
        open_or_repair(test_folder(name) + "logbook.db", logbook_layout, "Your Logbook was", trouble));
}

json contact(const std::string& call, int64_t at, int64_t hz = 14'285'000, const std::string& mode = "SSB") {
    return {{"call", call}, {"at", at}, {"hz", hz}, {"mode", mode}};
}

std::string state_at(Logbook& book, int64_t id, const std::string& site) {
    for (const auto& one : json(book.contact(id)["sites"]))
        if (one["site"] == site) return one["state"];
    return "";
}

void test_many_at_once() {
    Logbook book = open("many");
    std::vector<int64_t> ids;
    for (int i = 0; i < 4; ++i)
        ids.push_back(book.add(contact("DL" + std::to_string(i) + "CALL", noon), {"lotw"}));
    book.remove(ids[1]);
    const auto all = [&](const char* state) {
        json reports = json::array();
        for (const int64_t id : ids) reports.push_back({{"id", id}, {"state", state}, {"reason", "No."}});
        return book.uploads.done_all("lotw", reports);
    };
    const json going = all("sending");
    CHECK_EQ(going.size(), size_t{3});  // without the one that was deleted meanwhile
    CHECK_EQ(going[0]["call"], json("DL0CALL"));
    CHECK_EQ(going[0].contains("fields"), false);
    CHECK_EQ(all("sending").size(), size_t{0});  // nobody else may send them too
    CHECK_EQ(all("unknown").size(), size_t{0});
    const json lost = book.uploads.waiting({{"site", "lotw"}, {"state", "unknown"}});
    CHECK_EQ(lost.size(), size_t{3});
    CHECK_EQ(lost[0]["reason"], json("No."));
    CHECK(std::time(nullptr) - lost[0]["told"].get<int64_t>() < 60);
    CHECK_EQ(book.uploads.waiting({{"site", "lotw"}, {"now", true}}).size(), size_t{0});
    // One that turned out not to be there goes again.
    book.uploads.done_all("lotw", json::array({json{{"id", ids[0]}, {"state", "waiting"}},
                                               json{{"id", ids[2]}, {"state", "sent"}}}));
    CHECK_EQ(book.uploads.waiting({{"site", "lotw"}, {"now", true}}).size(), size_t{1});
    CHECK_EQ(state_at(book, ids[2], "lotw"), "sent");
    CHECK(!refusal([&] {
               book.uploads.done_all("nobody", json::array({json{{"id", ids[0]}, {"state", "sent"}}}));
           }).empty() ||
          state_at(book, ids[0], "lotw") == "waiting");
}

// A log that came from elsewhere says more than we have a place for. A site has to know which satellite it
// was, and nobody has to know the rest.
void test_what_goes_along() {
    Logbook book = open("along");
    book.import_adif(
        "<CALL:7>DL0CALL<QSO_DATE:8>20190503<TIME_ON:4>1400<BAND:2>2m<MODE:3>SSB<PROP_MODE:3>SAT<SAT_NAME:5>"
        "RS-44<BAND_RX:4>70cm<FREQ_RX:7>435.640<COMMENT:6>Secret<NOTES:6>Secret<EMAIL:6>Secret<EOR>");
    book.uploads.send_older("lotw");
    const json goes = book.uploads.waiting({{"site", "lotw"}});
    CHECK_EQ(goes.size(), size_t{1});
    CHECK_EQ(goes[0]["prop_mode"], json("SAT"));
    CHECK_EQ(goes[0]["sat_name"], json("RS-44"));
    CHECK_EQ(goes[0]["band_rx"], json("70cm"));
    CHECK_EQ(goes[0]["freq_rx"], json("435.640"));
    CHECK(goes.dump().find("Secret") == std::string::npos);
    const json going =
        book.uploads.done_all("lotw", json::array({json{{"id", goes[0]["id"]}, {"state", "sending"}}}));
    CHECK_EQ(going[0]["sat_name"], json("RS-44"));
    CHECK(going.dump().find("Secret") == std::string::npos);
}

json theirs(const std::string& call, const char* band, const char* mode, const char* date, const char* time) {
    return {{"call", call},     {"band", band},    {"mode", mode},
            {"qso_date", date}, {"time_on", time}, {"date", "20260102"}};
}

void test_confirmed() {
    Logbook book = open("confirmed");
    const int64_t a = book.add(contact("DL0CALL", noon), {"lotw"}),
                  b = book.add(contact("DL0CALL", noon + 600, 14'074'000, "FT8")),
                  c = book.add(contact("DL0CALL", noon, 7'074'000, "FT8"));
    const auto lotw = [&](const json& one) { return book.mark_confirmed("lotw", json::array({one})); };
    // Not with them, not on that band, more than a quarter of an hour away, in another mode, no such day.
    CHECK_EQ(lotw(theirs("DL1CALL", "20m", "SSB", "20251231", "1200")), 0);
    CHECK_EQ(lotw(theirs("DL0CALL", "80m", "SSB", "20251231", "1200")), 0);
    CHECK_EQ(lotw(theirs("DL0CALL", "20m", "SSB", "20251231", "1230")), 0);
    CHECK_EQ(lotw(theirs("DL0CALL", "20m", "CW", "20251231", "1200")), 0);
    CHECK_EQ(lotw(theirs("DL0CALL", "20m", "SSB", "20259931", "1200")), 0);
    CHECK_EQ(lotw(theirs("DL0CALL", "20m", "SSB", "", "")), 0);
    CHECK_EQ(state_at(book, a, "lotw"), "waiting");

    // The mode decides between two, even when the other is nearer.
    CHECK_EQ(lotw(theirs("DL0CALL", "20m", "FT8", "20251231", "120100")), 1);
    CHECK_EQ(state_at(book, b, "lotw"), "confirmed");
    CHECK_EQ(state_at(book, a, "lotw"), "waiting");
    CHECK_EQ(state_at(book, c, "lotw"), "");
    // Their clock is off, and they call it USB. What still waited doesn't have to go any more.
    CHECK_EQ(lotw(theirs("DL0CALL", "20m", "USB", "20251231", "1149")), 1);
    CHECK_EQ(state_at(book, a, "lotw"), "confirmed");
    CHECK_EQ(book.uploads.waiting({{"site", "lotw"}, {"now", true}}).size(), size_t{0});
    CHECK_EQ(book.contact(a)["lotw_qslrdate"], json("20260102"));
    // Some sites only say what kind of mode it was.
    CHECK_EQ(book.mark_confirmed("qrz", json::array({theirs("DL0CALL", "40m", "DATA", "20251231", "1200")})),
             1);
    CHECK_EQ(state_at(book, c, "qrz"), "confirmed");
    // Across midnight.
    const int64_t late = book.add(contact("EA0CALL", noon + 43'190));  // 23:59:50
    CHECK_EQ(lotw(theirs("EA0CALL", "20m", "SSB", "20260101", "0005")), 1);
    CHECK_EQ(state_at(book, late, "lotw"), "confirmed");
    // Nothing else about it changes, whatever a site says.
    CHECK_EQ(book.contact(a)["call"], json("DL0CALL"));
    CHECK_EQ(book.contact(a)["mode"], json("SSB"));
    CHECK_EQ(book.contacts(json::object())["total"], json(4));
    // The same again is the same.
    CHECK_EQ(lotw(theirs("EA0CALL", "20m", "SSB", "20260101", "0005")), 1);
    // Club Log has only the day of the match.
    CHECK_EQ(
        book.mark_confirmed("clublog", json::array({theirs("EA0CALL", "20m", "SSB", "20251231", "2359")})),
        1);
    CHECK_EQ(state_at(book, late, "clublog"), "confirmed");
}
}  // namespace

int main() {
    test_many_at_once();
    test_what_goes_along();
    test_confirmed();
    return checks_failed();
}
