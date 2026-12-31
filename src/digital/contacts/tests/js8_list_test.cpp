// JS8's messages out of their parts, and who hears us.
#include "digital/contacts/js8_list.hpp"

#include "check.hpp"

using namespace ox::digital;
using namespace ox::digital::contacts;
using ox::json;

namespace {
const std::string me = "Q0ABC";

struct Listening {
    Js8List list;
    double now = 1'500'000'000;
    float hz = 1000;
    std::string speed = "normal";
    int number = 0;

    // Parts of one message, one in each turn.
    Js8Message hears(const std::vector<std::string>& parts, float snr = -12) {
        Js8Message m;
        for (size_t i = 0; i < parts.size(); ++i) m = part(parts[i], i == 0, i + 1 == parts.size(), snr);
        return m;
    }
    Js8Message part(const std::string& text, bool first, bool last, float snr = -12, bool sure = true) {
        Row r;
        r.time = now += 15;
        r.text = text;
        r.snr_db = snr;
        r.reads_low_db = 7.5F;
        r.hz = hz;
        r.speed = speed;
        r.first = first;
        r.last = last;
        r.sure = sure;
        return list.read(r, 15, me);
    }
    static std::optional<Known> nobody(const std::string&) { return {}; }
    json messages() const { return list.messages(nobody, me, "IO91WM"); }
    json stations() const { return list.stations(nobody, me, "IO91WM"); }
};

void what_it_says() {
    const Js8Said s = js8_said("Q9XYZ: Q0ABC SNR -12");
    CHECK_EQ(s.from, "Q9XYZ");
    CHECK_EQ(s.to, "Q0ABC");
    CHECK_EQ(s.report, "-12");
    CHECK_EQ(s.text, "Q0ABC SNR -12");
    const Js8Said hb = js8_said("Q9XYZ: @HB HEARTBEAT JO31");
    CHECK(hb.heartbeat && hb.to == "@HB" && hb.grid == "JO31");
    CHECK_EQ(hb.text, "HB JO31");
    const Js8Said cq = js8_said("Q9XYZ: @ALLCALL CQ CQ CQ JO31");
    CHECK(cq.cq && cq.grid == "JO31");
    CHECK_EQ(cq.text, "CQ CQ CQ JO31");
    CHECK(js8_said("Q9XYZ: Q0ABC HEARTBEAT SNR +03").heartbeat);
    CHECK_EQ(js8_said("Q9XYZ: Q0ABC HEARTBEAT SNR +03").report, "+03");
    CHECK_EQ(js8_said("Q9XYZ: Q0ABC GRID JO31AB").grid, "JO31AB");
    CHECK(js8_said("Q9XYZ: Q0ABC TNX 73").goodbye);
    CHECK_EQ(js8_said("Q9XYZ: Q0ABC SNR?").report, "");
    CHECK_EQ(js8_said("Q9XYZ: Q0ABC MY SNR IS BAD").report, "");
    for (const char* odd :
         {"", ":", ": ", "HELLO THERE", "SMOKE: Q0ABC SNR -12", ":::: SNR", "@@ -99 SNR SNR"}) {
        CHECK_EQ(js8_said(odd).from, "");
        CHECK_EQ(js8_said(odd).to, "");
    }
}

void joined() {
    Listening l;
    const Js8Message m = l.hears({"Q9XYZ: Q0ABC ", "HOW IS THE ", "ANT", "ENNA?"});
    CHECK_EQ(m.said.text, "Q0ABC HOW IS THE ANTENNA?");
    CHECK(m.whole && !m.growing);
    CHECK_EQ(l.messages().size(), 1u);
    const json row = l.messages()[0];
    CHECK_EQ(row["is"], "to_you");
    CHECK_EQ(row["complete"], true);
    CHECK_EQ(row["call"], "Q9XYZ");
    CHECK_EQ(row["to"], "Q0ABC");
    CHECK_EQ(row["snr_db"], -5);  // -12 as it's reported is stronger than it says
    CHECK_EQ(l.list.report_for("Q9XYZ").value_or(0), -12);
    // A callsign that needs a part of its own.
    CHECK_EQ(l.hears({"Q9XYZ/P: ", "Q0ABC SNR -12"}).said.report, "-12");
    CHECK_EQ(l.messages().back()["call"], "Q9XYZ/P");
}

void grows() {
    Listening l;
    l.part("Q9XYZ: Q0ABC ", true, false);
    CHECK_EQ(l.messages()[0]["complete"], false);
    CHECK_EQ(l.stations()[0]["text"], "Q0ABC");
    l.part("HELLO", false, true);
    CHECK_EQ(l.stations()[0]["text"], "Q0ABC HELLO");
    CHECK_EQ(l.messages()[0]["time"], 1'500'000'015.0);
    CHECK_EQ(l.stations()[0]["time"], 1'500'000'030.0);
}

void parts_missing() {
    Listening l;
    l.part("Q9XYZ: Q0ABC ", true, false);
    l.now += 15;  // one is lost
    const Js8Message m = l.part("73", false, true);
    CHECK(!m.whole);
    CHECK_EQ(m.said.text, "Q0ABC ... 73");
    // Its beginning is lost: nobody knows who that was.
    const Js8Message late = l.part("ENNA?", false, true);
    CHECK(!late.whole);
    CHECK_EQ(late.said.from, "");
    CHECK(l.messages().back()["call"].is_null());
    // Its end is lost, and the next one begins.
    l.part("Q9XYZ: Q0ABC ", true, false);
    CHECK_EQ(l.hears({"Q9XYZ: Q0ABC SNR -10"}).said.text, "Q0ABC SNR -10");
    CHECK_EQ(l.messages()[2]["complete"], false);
    // Much later, somebody else.
    l.part("Q9XYZ: Q0ABC ", true, false);
    l.now += 300;
    CHECK_EQ(l.part("HELLO", false, true).said.from, "");
}

void side_by_side() {
    Listening l;
    l.part("Q9XYZ: Q0ABC ", true, false);
    l.hz = 1050;
    l.part("Q7DEF: Q5GHI ", true, false);
    l.hz = 1003;
    CHECK_EQ(l.part("ONE", false, true).said.from, "Q9XYZ");
    l.hz = 1048;
    CHECK_EQ(l.part("TWO", false, true).said.from, "Q7DEF");
    l.speed = "slow";
    l.hz = 1000;
    CHECK_EQ(l.part("THREE", false, true).said.from, "");
    CHECK_EQ(l.stations().size(), 2u);
}

void who_hears_us() {
    Listening l;
    l.hears({"Q9XYZ: Q0ABC HEARTBEAT SNR -14"});
    json s = l.stations()[0];
    CHECK_EQ(s["hears_you_db"], -7);  // -6.5
    CHECK_EQ(s["hears_you_time"], l.now);
    l.hears({"Q9XYZ: Q7DEF SNR +05"});  // not for us
    CHECK_EQ(l.stations()[0]["hears_you_db"], -7);
    CHECK_EQ(l.stations().size(), 1u);
    l.hears({"Q7DEF: @HB HEARTBEAT JO31"});
    CHECK_EQ(l.stations()[0]["call"], "Q7DEF");  // the newest first
    CHECK_EQ(l.stations()[0]["grid"], "JO31");
    CHECK_EQ(l.stations()[0]["placed_by"], "grid");
    CHECK(l.stations()[0]["hears_you_db"].is_null());
    l.hears({"Q7DEF: Q9XYZ HELLO"});
    CHECK_EQ(l.stations()[0]["grid"], "JO31");  // the last one he sent
}

void in_doubt() {
    Listening l;
    CHECK_EQ(l.part("Q9XYZ: Q0ABC SNR -12", true, true, -20, false).said.from, "");
    CHECK(l.stations().empty());
    l.part("Q9XYZ: Q0ABC ", true, false);
    const Js8Message m = l.part("SNR -12", false, true, -20, false);
    CHECK_EQ(m.said.from, "Q9XYZ");
    CHECK(m.doubt);
    CHECK(l.stations()[0]["hears_you_db"].is_null());
    l.part("Q7DEF/P: ", true, false, -20, false);
    CHECK_EQ(l.part("Q0ABC SNR -12", false, true).said.from, "");  // and it stays unknown
}

void ours() {
    Listening l;
    l.list.add_ours("Q0ABC: Q9XYZ ", 1'500'000'000, 1500, "fast");
    l.list.add_ours("HELLO", 1'500'000'010, 1500, "fast");
    CHECK_EQ(l.messages()[0]["complete"], false);
    l.list.ours_ended(true);
    l.list.add_ours("Q0ABC: Q9XYZ 73", 1'500'000'020, 1500, "fast");
    l.list.ours_ended(false);
    CHECK_EQ(l.messages().size(), 2u);
    CHECK_EQ(l.messages()[0]["text"], "Q9XYZ HELLO");
    CHECK_EQ(l.messages()[0]["is"], "yours");
    CHECK_EQ(l.messages()[0]["yours"], true);
    CHECK_EQ(l.messages()[0]["complete"], true);
    CHECK_EQ(l.messages()[1]["complete"], false);
    CHECK(l.stations().empty());
    l.hears({"Q0ABC: Q9XYZ HELLO"});  // somebody uses our callsign
    CHECK(l.stations().empty());
}

void not_for_ever() {
    Listening l;
    l.hears({"Q9XYZ: @HB HEARTBEAT JO31"});
    l.list.drop_old(l.now + 3599);
    CHECK_EQ(l.stations().size(), 1u);
    l.list.drop_old(l.now + 3601);
    CHECK(l.stations().empty() && l.messages().empty());
    for (int i = 0; i < 600; ++i) l.hears({"Q9XYZ: Q0ABC " + std::to_string(i)});
    CHECK_EQ(l.messages().size(), 500u);
    CHECK_EQ(l.messages()[0]["text"], "Q0ABC 100");
    // Somebody who never ends.
    l.part("Q9XYZ: ", true, false);
    for (int i = 0; i < 1000; ++i) l.part("ABCDEFGHIJK ", false, false);
    CHECK(l.messages().back()["text"].get<std::string>().size() < 2100);
}
}  // namespace

int main() {
    what_it_says();
    joined();
    grows();
    parts_missing();
    side_by_side();
    who_hears_us();
    in_doubt();
    ours();
    not_for_ever();
    return checks_failed();
}
