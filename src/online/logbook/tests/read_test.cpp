// The files that the sites send, and what goes into one for them.
#include <chrono>

#include "../callbook.hpp"
#include "../site.hpp"
#include "online/tests/hurt.hpp"
#include "pretend.hpp"

using namespace ox::online;
using namespace ox::online::logbook;

namespace {
void files() {
    AdifFile with_top(
        "A list <PROGRAMID:4>LoTW <APP_LoTW_NUMREC:1>2\n<eoh>\n<CALL:5>K1ABC<BAND:3:S>20M "
        "<eor>\n<Call:5>M0ABC <EOR>");
    CHECK(with_top.has_top());
    CHECK_EQ(with_top.top().at("app_lotw_numrec"), "2");
    CHECK_EQ(with_top.next()->at("band"), "20M");
    CHECK_EQ(with_top.next()->at("call"), "M0ABC");
    CHECK(!with_top.next());
    CHECK(!with_top.next());

    AdifFile without("<CALL:5>K1ABC <eor> <CALL:5>M0ABC");  // the second one was cut off
    CHECK(!without.has_top());
    CHECK_EQ(without.next()->at("call"), "K1ABC");
    CHECK(!without.next());

    // Lengths that lead anywhere, and tags that are none.
    AdifFile odd(
        "<eoh><CALL:5>K1ABC<x><:><NAME:-1>a<QTH:99999999999>b<NOTES:3><e><COMMENT:5>a<eor<MODE:0><eor>"
        "<CALL:900>K1ABC<eor>");
    const auto f = odd.next();
    CHECK(f && f->at("call") == "K1ABC" && f->at("notes") == "<e>" && f->at("comment") == "a<eor");
    CHECK(!odd.next());

    const auto all = [](const std::string& text) {
        AdifFile file(text);
        int n = 0;
        while (const auto fields = file.next()) {
            if (const auto c = confirmed_from(*fields, {"qslrdate"})) to_json(*c).dump();
            ++n;
        }
        CHECK(n <= static_cast<int>(text.size() / 5 + 1));
    };
    hurt(
        "Top<APP_LoTW_NUMREC:1>1<eoh><CALL:5>K1ABC<BAND:3>20M<QSO_DATE:8>20261231<TIME_ON:6>201530<QSLRDATE:"
        "8>20261231<eor>",
        all);
}

// Made to keep Online busy: nothing else in it goes on meanwhile, and it's ended after 10 seconds.
void made_to_take_long() {
    const auto begun = std::chrono::steady_clock::now();
    AdifFile beginnings(std::string(600'000, '<') + ">");
    CHECK(!beginnings.next());
    CHECK(std::chrono::steady_clock::now() - begun < std::chrono::seconds(2));
    std::string top;
    for (int i = 0; i < 20'000; ++i) top += "<F" + std::to_string(i) + ":1>x";
    CHECK(AdifFile(top + "<EOH>").top().size() <= 1000);
}

void confirmations() {
    Fields f{{"call", "k1abc"},          {"band", "20M"},       {"mode", "FT8"},
             {"qso_date", "2026-12-31"}, {"time_on", "201530"}, {"qslrdate", "20270101"}};
    CHECK_EQ(to_json(*confirmed_from(f, {"missing", "qslrdate"})), json({{"call", "K1ABC"},
                                                                         {"band", "20m"},
                                                                         {"mode", "FT8"},
                                                                         {"submode", ""},
                                                                         {"qso_date", "20261231"},
                                                                         {"time_on", "2015"},
                                                                         {"date", "20270101"}}));
    const auto without = [&](const char* field, const char* value) {
        Fields other = f;
        other[field] = value;
        return !confirmed_from(other, {});
    };
    CHECK(without("call", "") && without("call", "K1<b>") && without("band", "") &&
          without("qso_date", "20261331"));
    CHECK(without("qso_date", "") && without("time_on", "2460") && without("time_on", "20"));
    CHECK_EQ(adif_day("2026-12-31 20:00:00"), "20261231");
    for (const char* odd : {"", "31.12.2026", "2026-02-30", "20261301", "abcdefgh"})
        CHECK_EQ(adif_day(odd), "");
}

void what_goes() {
    Contact c = contact_from({{"id", 7},
                              {"at", 1798747200},
                              {"told", 5},
                              {"reason", "Why"},
                              {"state", "refused"},
                              {"call", "K1ABC"},
                              {"band", "20m"},
                              {"name", "J\xc3\xb6rg"},
                              {"qth", "Paris <b>"},
                              {"comment", "private"},
                              {"notes", "private"},
                              {"freq", ""},
                              {"app_ox62_heard", "private"},
                              {"tx_pwr", 5}});
    CHECK_EQ(c.id, 7);
    CHECK_EQ(c.reason, "Why");
    CHECK_EQ(adif_record(c), "<CALL:5>K1ABC <BAND:3>20m <QTH:9>Paris <b> <EOR>\n");
    CHECK_EQ(form({{"a", "1&2=3"}, {"b", "\xc3\xb6 +"}}), "a=1%262%3D3&b=%C3%B6%20%2B");
    const Upload u = upload({{"user", "N0CALL"}}, "file", "ox62.adi", "--abc\r\n");
    CHECK(u.type.starts_with("multipart/form-data; boundary="));
    CHECK_EQ(file_in(u.body), "--abc\r\n");
    CHECK_EQ(words_of("<html><!-- no --><p>Result: 1\r\n out <b>of</b> 1</p><script>x</script>"),
             "Result: 1 out of 1 x");
}

void people() {
    const std::string answer =
        R"({"callsign":"k1abc","nick":"Anna","name":"Anna Example","qth":"Boston","location":{"grid":"FN42aa",
"latitude":42.3},"email":"anna@example.com","address":"1 Main Street"})";
    const auto p = read_person(answer, "K1ABC");
    CHECK_EQ(p.name + "," + p.qth + "," + p.grid, "Anna,Boston,FN42aa");
    CHECK_EQ(read_person(answer, "M0ABC").name, "");  // that was about somebody else
    const auto live = [](const std::string& body) {
        const auto q = read_person(body, "K1ABC");
        CHECK(q.name.size() <= 40 && q.qth.size() <= 60 && q.grid.size() <= 8);
    };
    hurt(answer, live);
    hurt_values(json::parse(answer), live);
}
}  // namespace

int main() {
    files();
    made_to_take_long();
    confirmations();
    what_goes();
    people();
    return checks_failed();
}
