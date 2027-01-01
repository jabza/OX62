// What strangers wrote, and what is kept of it.
#include "../hostile.hpp"

#include <sys/stat.h>

#include <fstream>
#include <limits>

#include "../store.hpp"
#include "world.hpp"

using namespace ox::online;

namespace {
void json_is_read() {
    CHECK(read_json("[1, 2]").has_value());
    for (const char* bad : {"", "[1,", "[1] 2", "{'a': 1}", "NaN", "[1e999]", "\xff"}) CHECK(!read_json(bad));
    CHECK(read_json(std::string(10, '[') + std::string(10, ']')).has_value());
    CHECK(!read_json(std::string(50, '[') + std::string(50, ']')));
    CHECK(!read_json(std::string(4'000'000, '[')));  // without using up the stack
    CHECK_EQ(read_json(R"(["[[[[[[[[[[[[[[\"[[", "\\", []])").value_or(nullptr).size(), 3u);
    // Each one less than nothing, and together they took hours.
    std::string many = "[{}";
    for (int i = 0; i < 200'000; ++i) many += ",{}";
    const auto begun = std::chrono::steady_clock::now();
    CHECK_EQ(read_json(many + "]").value_or(nullptr).size(), 200'001u);
    CHECK(std::chrono::steady_clock::now() - begun < std::chrono::seconds(3));
}

void fields() {
    const json j{{"text", "Hi"}, {"number", 5}, {"yes", true}, {"list", {1}}, {"nothing", nullptr}};
    CHECK_EQ(text_of(j, "text", 9), "Hi");
    CHECK_EQ(text_of(j, "number", 9), "");
    CHECK_EQ(text_of(j, "missing", 9), "");
    CHECK_EQ(text_of(json::array(), "text", 9), "");
    CHECK_EQ(number_of(j, "number").value_or(0), 5);
    CHECK(!number_of(j, "text"));
    CHECK(!number_of(j, "yes"));
    CHECK(!number_of(j, "nothing"));
    CHECK(!number_of({{"n", std::numeric_limits<double>::infinity()}}, "n"));
    CHECK(!number_of(nullptr, "number"));
    CHECK(is_true(j, "yes"));
    CHECK(!is_true(j, "number"));
    CHECK_EQ(list_of(j, "list").size(), 1u);
    CHECK_EQ(list_of(j, "text").size(), 0u);
    CHECK_EQ(list_of(7, "list").size(), 0u);
}

void text_is_cleaned() {
    CHECK_EQ(clean("  CQ \t\r\n  POTA\x1b[31m ", 50), "CQ POTA [31m");
    CHECK_EQ(clean("Zürich, Łódź, Αθήνα, Москва", 50), "Zürich, Łódź, Αθήνα, Москва");
    CHECK_EQ(clean("a\xe2\x80\xae"
                   "b \xf0\x9f\x98\x80 c",
                   50),
             "a b c");  // turned round, and a picture
    CHECK_EQ(clean("a\xff\xc3", 50), "a");
    CHECK_EQ(clean("\xc0\xaf\xe0\x80\xaf", 50), "//");  // a "/" in more bytes than it has can't hide
    CHECK_EQ(clean("abcdef", 3), "abc");
    CHECK_EQ(clean("äöü", 2), "äö");  // letters, not bytes
    CHECK_EQ(clean("abc def", 4), "abc");
    CHECK_EQ(clean(std::string(1'000'000, 'x'), 5), "xxxxx");
}

void callsigns_and_times() {
    for (const char* good : {"1Q0ABC", "N0CALL/P", "4U1UN", "VP8/1Q0ABC"}) CHECK(is_callsign(good));
    for (const char* bad :
         {"", "AB", "ABCD", "12345", "1q0abc", "1Q0 ABC", "1Q0ABC/P/QRPPP", "1Q0AB<", "../etc"})
        CHECK(!is_callsign(bad));
    CHECK_EQ(utc_of("2026-12-31T20:00:00Z").value_or(0), new_years_eve);
    CHECK_EQ(utc_of("2026-12-31T20:00:00.123").value_or(0), new_years_eve);
    for (const char* bad : {"", "2026-02-30T00:00:00Z", "2026-13-01T00:00:00Z", "2026-12-31",
                            "2026-12-31T25:00:00Z", "2026-12-31T20:61:00Z", "soon", "2026-12-31T20:00"})
        CHECK(!utc_of(bad));
}

void kept_things() {
    Folder folder;
    const Store store(folder.path + "/new");
    CHECK(!store.read("a"));
    CHECK(store.write("a", {12.5, {{"x", 1}}}));
    CHECK_EQ(store.read("a")->time, 12.5);
    CHECK_EQ(store.read("a")->value, (json{{"x", 1}}));
    CHECK(store.write("a", {13, "b\xff"}));  // a site's answer may be anything
    CHECK_EQ(store.read("a")->time, 13);

    struct stat s {};
    CHECK_EQ(stat((folder.path + "/new/a.json").c_str(), &s), 0);
    CHECK_EQ(s.st_mode & 0777, 0600u);

    // The card was full, or the power went.
    const auto put = [&](const std::string& text) {
        std::ofstream(folder.path + "/new/b.json") << text;
        return store.read("b").has_value();
    };
    CHECK(!put(""));
    CHECK(!put("{\"time\": 5, \"val"));
    CHECK(!put("[]"));
    CHECK(!put("{\"value\": 1}"));
    CHECK(!put("{\"time\": \"5\", \"value\": 1}"));
    CHECK(put("{\"time\": 5, \"value\": 1}"));
    store.forget("b");
    CHECK(!store.read("b"));

    // Where nothing can be written, what is there stays, and no half a file is left.
    const Store nowhere("/proc/nowhere");
    CHECK(!nowhere.write("a", {1, 1}));
    fs::create_directories(folder.path + "/new/a.json.new");
    CHECK(!store.write("a", {14, 1}));
    CHECK_EQ(store.read("a")->time, 13);
}

void the_clock() {
    FastTime fast(new_years_eve, 100);
    const Clock clock = fast.clock();
    CHECK(clock.is_set());
    CHECK_EQ(clock.lasting(10).count(), 100);
    CHECK_EQ(clock.until(0).count(), 0);  // never in the past
    CHECK(!Clock([] { return 3600.0; }).is_set());
    CHECK(Clock().now() > 1.7e9);
}
}  // namespace

int main() {
    json_is_read();
    fields();
    text_is_cleaned();
    callsigns_and_times();
    kept_things();
    the_clock();
    return checks_failed();
}
