// A log that is too long to go over D-Bus at once goes out and comes in a part at a time.
#include <chrono>
#include <random>

#include "adif.hpp"
#include "help_test.hpp"
#include "logbook.hpp"

using namespace ox;

namespace {
constexpr size_t part_size = 64 * 1024;
const std::string missing = "A part of that file is missing. Start again.";

Logbook open(const std::string& name) {
    std::string trouble;
    return Logbook(
        open_or_repair(test_folder(name) + "logbook.db", logbook_layout, "Your Logbook was", trouble));
}

std::string tag(const std::string& name, const std::string& value) {
    return "<" + name + ":" + std::to_string(value.size()) + ">" + value;
}

std::string two(int n) {
    return (n < 10 ? "0" : "") + std::to_string(n);
}

// Each with a note that looks like ADIF itself, now and then a long one, letters of two bytes, and spaces
// after it. more: how many letters longer each note is.
std::string long_log(int contacts, int more = 0) {
    std::string file = "\xef\xbb\xbfMy log <USERDEF1:6:S>MY_KEY <EOH>\n";
    for (int i = 0; i < contacts; ++i) {
        const std::string call =
            "N" + std::to_string(i % 10) + "A" + char('A' + i / 26 % 26) + char('A' + i % 26);
        file += tag("CALL", call) + tag("QSO_DATE", "202512" + two(1 + i / 1440 % 28)) +
                tag("TIME_ON", two(i / 60 % 24) + two(i % 60)) + tag("BAND", i / 40320 % 2 ? "40m" : "20m") +
                tag("MODE", "SSB") + tag("NAME", i % 3 ? "J\xc3\xbcrgen" : "Anna") + tag("MY_KEY", "UP") +
                tag("NOTES", std::string(size_t(more + (i % 97 == 0 ? 9000 : i % 50)), 'x') +
                                 " <EOR> <CALL:5>K1ABC <EOH>") +
                "<EOR>\r\n";
    }
    return file;
}

// As the web server does it. wanted: how long each part is.
json bring_in(Logbook& book, const std::string& file, bool only_count,
              const std::function<size_t()>& wanted) {
    size_t from = 0;
    for (;;) {
        const size_t n = std::min(wanted(), file.size() - from);
        json answer = book.import_part(file.substr(from, n), from, file.size() - from - n, only_count);
        if (answer["next"].is_null()) {
            answer.erase("next");
            return answer;
        }
        if (!CHECK(answer["next"] > from && answer["next"] <= from + n)) return {};
        from = answer["next"];
    }
}

std::string take_out(Logbook& book, int* parts = nullptr) {
    std::string file;
    json which = json::object();
    for (;;) {
        const json part = book.export_adif(which);
        file += part["text"].get<std::string>();
        if (parts) ++*parts;
        if (part["next"].is_null()) return file;
        which["from"] = part["next"];
    }
}

std::string after_the_top(const std::string& file) {
    return file.substr(file.find("<EOH>"));
}

// However it's cut, it's the same log.
void test_any_cut() {
    const std::string file = long_log(1200);
    Logbook whole = open("whole");
    const json want = {{"added", 1200}, {"already", 0}, {"heard", 0}, {"unreadable", 0}};
    CHECK_EQ(whole.import_adif(file), want);
    const std::string out = take_out(whole);
    std::mt19937 random(62);
    for (int round = 0; round < 3; ++round) {
        Logbook book = open("cut-" + std::to_string(round));
        const auto wanted = [&] { return part_size + random() % 5000; };
        CHECK_EQ(bring_in(book, file, true, wanted), want);
        CHECK_EQ(book.contacts(json::object())["total"], json(0));  // only counted
        CHECK_EQ(bring_in(book, file, false, wanted), want);
        CHECK(after_the_top(take_out(book)) == after_the_top(out));
        CHECK_EQ(bring_in(book, file, false, wanted),
                 json({{"added", 0}, {"already", 1200}, {"heard", 0}, {"unreadable", 0}}));
    }
}

void test_over_4_mb() {
    const std::string file = long_log(6500, 800);
    CHECK(file.size() > 6'000'000);
    Logbook book = open("long"), other = open("long-2");
    CHECK_EQ(refusal([&] { book.import_adif(file); }), "That file is too big. Split it up first.");
    CHECK_EQ(bring_in(book, file, false, [] { return size_t{256} * 1024; })["added"], json(6500));
    int parts = 0;
    const std::string out = take_out(book, &parts);
    CHECK_EQ(parts, 7);
    CHECK_EQ(book.export_adif(json::object())["contacts"], json(6500));
    CHECK_EQ(bring_in(other, out, false, [] { return size_t{1} << 20; })["added"], json(6500));
    CHECK(after_the_top(take_out(other)) == after_the_top(out));
    CHECK(out.find("<USERDEF1:6:S>MY_KEY") != std::string::npos);
    CHECK_EQ(out.find("PROGRAMID"), out.rfind("PROGRAMID"));  // only once, at the top
}

// A hundred contacts with a note like a book: still no part that is too long for D-Bus.
void test_long_notes() {
    Logbook book = open("notes"), other = open("notes-2");
    CHECK_EQ(bring_in(book, long_log(100, 60'000), false, [] { return size_t{1} << 20; })["added"],
             json(100));
    int parts = 0;
    const std::string out = take_out(book, &parts);
    CHECK(parts == 3 && out.size() > 6'000'000);
    CHECK_EQ(bring_in(other, out, false, [] { return size_t{1} << 20; })["added"], json(100));
}

// The page is closed halfway. What came is there, and the same file again brings the rest.
void test_broken_off() {
    Logbook book = open("off");
    const std::string file = long_log(2000);
    const json first = book.import_part(file.substr(0, part_size), 0, file.size() - part_size, false);
    const int there = first["added"];
    CHECK(there > 100 && there < 2000);
    CHECK_EQ(book.contacts(json::object())["total"], json(there));
    const size_t next = first["next"];
    const std::string rest = file.substr(next);
    // In the wrong order, twice the same, counting in the middle of it, or after a restart of Settings.
    CHECK_EQ(refusal([&] { book.import_part(rest, next + 1, 0, false); }), missing);
    CHECK_EQ(refusal([&] { book.import_part(rest, next, 0, true); }), missing);
    CHECK_EQ(refusal([&] { open("off-2").import_part(rest, next, 0, false); }), missing);
    CHECK_EQ(book.import_part(rest, next, 0, false)["added"], json(2000));
    CHECK_EQ(refusal([&] { book.import_part(rest, next, 0, false); }), missing);
    CHECK_EQ(book.import_part(file, 0, 0, false)["already"], json(2000));
}

void test_hostile() {
    Logbook book = open("hostile");
    const auto long_part = [](const std::string& begin) {
        return begin + std::string(part_size + 10 - begin.size(), 'x');
    };
    CHECK_EQ(refusal([&] { book.import_part("<CALL:5>K1ABC", 0, 1'000'000, false); }),
             "That part of the file is too short.");
    // A contact that never ends, a field as long as the file, a name that doesn't end: it goes on all the
    // same, and what comes after them is read.
    for (const std::string begin : {"<CALL:5>K1ABC<NOTES:900000>", "<NOTES:99999999999>", "<", "", "<CALL",
                                    "<CALL:5>K1ABC<NOTES:5>", "\xff\xfe<EOH"}) {
        Logbook one = open("hostile-" + std::to_string(begin.size()));
        const std::string file = long_part(begin) + long_part("<EOR>") + long_log(50);
        int rounds = 0;
        const json result = bring_in(one, file, false, [&] {
            CHECK(++rounds < 50);
            return part_size;
        });
        check_equal(result.value("added", 0), 50, begin.c_str(), __FILE__, __LINE__);
    }
    // No contacts in it at all.
    const std::string diary = long_part("Dear") + long_part(" diary");
    CHECK_EQ(refusal([&] { bring_in(book, diary, false, [] { return part_size; }); }),
             "There are no contacts in that file.");
    CHECK_EQ(refusal([&] { book.export_adif({{"from", {{"at", "x"}, {"id", "'"}}}}); }), "");
}

// Made to keep the radio busy: Settings has only one thread, and is ended after 20 seconds without a sign.
void test_made_to_take_long() {
    const auto begun = std::chrono::steady_clock::now();
    const auto took = [&] { return std::chrono::steady_clock::now() - begun; };
    const std::string good = "<CALL:5>K1ABC<QSO_DATE:8>20251231<TIME_ON:4>1200<BAND:3>20m<MODE:2>CW";
    CHECK_EQ(read_adif(std::string(600'000, '<') + good + "<EOR>").contacts.size(), size_t{1});
    CHECK(took() < std::chrono::seconds(2));

    Logbook book = open("long-ago");
    std::string names, fields;
    for (int i = 0; i < 20'000; ++i) {
        const std::string name = "F" + std::to_string(i);
        names += tag("USERDEF" + std::to_string(i), name);
        fields += tag(name, "x");
    }
    CHECK_EQ(book.import_adif(names + "<EOH>" + good + fields + "<EOR>")["added"], json(1));
    CHECK(took() < std::chrono::seconds(4));
    const std::string out = take_out(book);
    CHECK(out.find("<CALL:5>K1ABC") != std::string::npos && out.size() < 1'000'000);
    CHECK(took() < std::chrono::seconds(6));
}

// What isn't a letter in UTF-8 can't be saved as one.
void test_no_letters() {
    for (const std::string odd : {"\xe0\x80\x80", "\xed\xa0\x80", "\xf4\x90\x80\x80", "\xf0\x80\x80\x80"}) {
        Logbook book = open("letters-" + std::to_string(static_cast<unsigned char>(odd[0])) +
                            std::to_string(odd.size()));
        const json got =
            book.import_adif("<CALL:5>K1ABC<QSO_DATE:8>20251231<TIME_ON:4>1200<BAND:3>20m<MODE:2>CW" +
                             tag("NAME", odd) + tag("APP_X_Y", odd) + "<EOR>");
        CHECK_EQ(got["added"], json(1));
        book.contacts(json::object()).dump();  // throws when it isn't text
    }
}

// Contacts of the same second don't get lost where one part ends and the next begins.
void test_same_second() {
    Logbook book = open("second"), other = open("second-2");
    std::string file;
    for (int i = 0; i < 2500; ++i)
        file += tag("CALL",
                    "N0" + std::string{char('A' + i / 676), char('A' + i / 26 % 26), char('A' + i % 26)}) +
                "<QSO_DATE:8>20251231<TIME_ON:4>1200<BAND:3>20m<MODE:2>CW<EOR>";
    CHECK_EQ(book.import_adif(file)["added"], json(2500));
    int parts = 0;
    CHECK_EQ(other.import_adif(take_out(book, &parts))["added"], json(2500));
    CHECK_EQ(parts, 3);
}
}  // namespace

int main() {
    test_any_cut();
    test_over_4_mb();
    test_long_notes();
    test_broken_off();
    test_hostile();
    test_same_second();
    test_made_to_take_long();
    test_no_letters();
    return checks_failed();
}
