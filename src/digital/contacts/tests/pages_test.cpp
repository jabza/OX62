// The page for who you talk to: whose is open, when it can be saved, and what is a new contact.
#include "digital/contacts/pages.hpp"

#include "check.hpp"

using namespace ox::digital::contacts;
using ox::json;

namespace {
struct Table {
    Pages pages;
    double now = 1'000'000;
    int64_t message = 0;
    std::string mode = "PSK31";
    std::vector<json> logbook;

    Table() { pages.usual_report("599"); }
    Place at() { return {now += 10, 14'071'500, "20m", mode}; }
    void hears(const std::string& from, bool to_us, const std::string& report = "", bool goodbye = false) {
        pages.heard({++message, from, to_us, report, "", "", goodbye, ""}, at(), true);
    }
    void sends(const std::string& report = "", bool goodbye = false) {
        CHECK(pages.open());
        if (pages.open()) pages.sent(pages.open()->id, report, goodbye, at());
    }
    std::string who() const { return pages.open() ? pages.open()->call : ""; }
    const Page& page() const {
        static const Page none;
        return pages.open() ? *pages.open() : none;
    }
    bool lit() const { return pages.open() && !Pages::why_not_save(*pages.open()); }
    // Pressed, and the Logbook answers at once.
    bool save() {
        const auto contact = pages.save(at());
        if (!contact) return false;
        logbook.push_back(contact->second);
        pages.saved(contact->first, static_cast<int64_t>(logbook.size()));
        return true;
    }
    void correct_logbook() {
        for (const json& c : pages.take_corrections()) logbook.at(c.at("id").get<size_t>() - 1).update(c);
    }
    std::string why_not(const json& fields) {
        try {
            pages.correct(fields);
        } catch (const ox::Refused& e) {
            return e.what();
        }
        return "";
    }
};

std::string refused(const std::function<void()>& what) {
    try {
        what();
    } catch (const ox::Refused& e) {
        return e.what();
    }
    return "";
}

void a_whole_contact() {
    Table t;
    CHECK_EQ(refused([&] { t.save(); }), "Add their callsign first.");
    t.hears("Q9XYZ", false);  // his CQ
    CHECK_EQ(t.who(), "Q9XYZ");
    t.sends();
    CHECK_EQ(*Pages::why_not_save(t.page()), "You can save it once they've sent you a report.");
    CHECK_EQ(refused([&] { t.save(); }), "You can save it once they've sent you a report.");
    const double began = t.page().began;
    t.hears("Q9XYZ", true, "589");
    CHECK(t.lit());
    CHECK(t.save());
    CHECK(!t.lit());
    CHECK_EQ(refused([&] { t.save(); }), "That contact is saved already.");
    CHECK_EQ(t.logbook.size(), 1u);
    CHECK_EQ(t.logbook[0]["call"], "Q9XYZ");
    CHECK_EQ(t.logbook[0]["rst_sent"], "599");
    CHECK_EQ(t.logbook[0]["rst_rcvd"], "589");
    CHECK_EQ(t.logbook[0]["at"], static_cast<int64_t>(began));
    CHECK_EQ(t.logbook[0]["mode"], "PSK31");
}

// A second press while the Logbook hasn't answered yet.
void pressed_twice() {
    Table t;
    t.hears("Q9XYZ", true, "589");
    const auto first = t.pages.save(t.at());
    CHECK(first.has_value());
    CHECK(!t.lit());
    CHECK(!t.pages.save(t.at()));
    // What changes meanwhile isn't lost.
    CHECK_EQ(t.why_not({{"name", "Karl"}, {"received", "579"}}), "");
    CHECK(t.pages.take_corrections().empty());
    CHECK_EQ(t.pages.to_keep().size(), 1u);  // it isn't in the Logbook yet
    t.pages.saved(first->first, 7);
    const auto changes = t.pages.take_corrections();
    CHECK_EQ(changes.size(), 2u);
    for (const json& c : changes)
        CHECK(c == json({{"id", 7}, {"name", "Karl"}}) || c == json({{"id", 7}, {"rst_rcvd", "579"}}));
    CHECK(t.pages.to_keep().empty());
    // Refused by the Logbook: it can be pressed again.
    t.hears("Q7DEF", true, "449");
    t.pages.talk_to("Q7DEF");
    const auto other = t.pages.save(t.at());
    t.pages.not_saved(other->first);
    CHECK(t.lit());
}

// Decision 29: Hans is saved, and somebody else answers.
void the_next_one() {
    Table t;
    t.hears("Q9XYZ", false);
    t.sends();
    t.hears("Q9XYZ", true, "589");
    t.save();
    t.hears("Q7DEF", true, "449");  // in the middle of it, as nobody has said goodbye
    CHECK_EQ(t.who(), "Q9XYZ");
    t.sends("599", true);
    t.hears("Q7DEF", true);
    CHECK_EQ(t.who(), "Q7DEF");
    CHECK_EQ(t.page().name, "");
    CHECK_EQ(t.logbook.size(), 1u);
    CHECK_EQ(t.logbook[0]["call"], "Q9XYZ");
    // Turned away and back: nothing is lost.
    t.pages.correct({{"name", "Eva"}});
    t.pages.talk_to("Q9XYZ");
    CHECK_EQ(t.page().received, "589");
    t.pages.talk_to("Q7DEF");
    CHECK_EQ(t.page().name, "Eva");
    CHECK_EQ(t.page().received, "449");
}

void never_in_the_middle() {
    Table t;
    t.hears("Q9XYZ", false);
    t.sends();
    t.hears("Q7DEF", true, "599");
    t.hears("Q5GHI", false);
    CHECK_EQ(t.who(), "Q9XYZ");
    // Not begun: whoever answers comes first, but not over somebody that the person has chosen.
    Table u;
    u.pages.talk_to("q9xyz");
    u.hears("Q5GHI", false);
    CHECK_EQ(u.who(), "Q9XYZ");
    u.hears("Q7DEF", true);
    CHECK_EQ(u.who(), "Q7DEF");
    // Over, but it isn't saved: only somebody who calls us takes its place.
    Table v;
    v.hears("Q9XYZ", true, "589");
    v.sends("599", true);
    v.hears("Q5GHI", false);
    CHECK_EQ(v.who(), "Q9XYZ");
    v.save();
    v.hears("Q5GHI", false);
    CHECK_EQ(v.who(), "Q5GHI");
}

void typed_wrong() {
    Table t;
    t.hears("Q9XYA", false);
    t.sends();
    t.hears("Q9XYA", true, "589");
    t.save();
    t.pages.correct({{"call", "q9xyz"}});
    t.correct_logbook();
    CHECK_EQ(t.logbook.size(), 1u);
    CHECK_EQ(t.logbook[0]["call"], "Q9XYZ");
    CHECK_EQ(t.pages.calls().size(), 1u);
    // He was heard right as well, in between.
    Table u;
    u.hears("Q9XYA", false);
    u.sends();
    u.hears("Q9XYZ", true, "589");
    CHECK_EQ(u.who(), "Q9XYA");
    CHECK_EQ(u.why_not({{"call", "Q9XYZ"}}),
             "There is a page for Q9XYZ already, with a contact that isn't saved.");
    CHECK_EQ(u.who(), "Q9XYA");
    // Saved and over: a page of its own.
    Table v;
    v.hears("Q9XYZ", true, "589");
    v.save();
    v.sends("", true);
    v.pages.correct({{"call", "Q7DEF"}});
    v.correct_logbook();
    CHECK_EQ(v.logbook[0]["call"], "Q9XYZ");
    CHECK_EQ(v.who(), "Q7DEF");
    CHECK_EQ(v.pages.calls().size(), 2u);
}

// "When it's a new contact with the same person"
void the_same_person_again() {
    Table t;
    t.hears("Q9XYZ", false);
    t.sends();
    t.hears("Q9XYZ", true, "589");
    t.save();
    t.sends("599");
    t.hears("Q9XYZ", true, "579");  // again, as we missed it
    t.correct_logbook();
    CHECK(!t.lit());
    CHECK_EQ(t.logbook[0]["rst_rcvd"], "579");
    t.sends("599", true);
    t.hears("Q9XYZ", true, "", true);  // his 73
    CHECK(!t.lit());
    t.now += 3600;
    t.hears("Q9XYZ", true);  // a word without a report
    CHECK(!t.lit());
    t.sends();  // answered afresh
    const double again = t.now;
    t.hears("Q9XYZ", true, "569");
    CHECK(t.lit());
    CHECK_EQ(t.page().began, again);
    t.save();
    t.correct_logbook();
    CHECK_EQ(t.logbook.size(), 2u);
    CHECK_EQ(t.logbook[0]["rst_rcvd"], "579");
    CHECK_EQ(t.logbook[1]["rst_rcvd"], "569");
    t.hears("Q9XYZ", true, "569");
    CHECK(!t.lit());
}

void ten_seconds_after_the_goodbye() {
    Table t;
    t.hears("Q9XYZ", true, "589");
    t.pages.correct({{"name", "Karl"}});
    t.save();
    t.sends("599", true);
    t.hears("Q9XYZ", true, "599");
    CHECK(t.lit());
    t.save();
    CHECK_EQ(t.logbook.size(), 2u);
    CHECK_EQ(t.logbook[1]["name"], "Karl");
    // The same message, which goes on: still the same contact.
    t.pages.heard({t.message, "Q9XYZ", true, "599", "", "", false, ""}, t.at(), true);
    CHECK(!t.lit());
    // "tnx for the 599, 73" is a goodbye.
    t.sends("", true);
    t.hears("Q9XYZ", true, "599", true);
    CHECK(!t.lit());
}

void unsaved_stays_one() {
    Table t;
    t.hears("Q9XYZ", true, "589");
    t.sends("", true);
    t.hears("Q9XYZ", true, "569");
    t.save();
    CHECK_EQ(t.logbook.size(), 1u);
    CHECK_EQ(t.logbook[0]["rst_rcvd"], "569");
    t.hears("Q9XYZ", true, "569");  // he repeats it, and nothing was said between
    CHECK(!t.lit());
}

void typed_by_hand() {
    Table t;
    t.pages.correct({{"received", "589"}});  // before there's a callsign
    CHECK_EQ(*Pages::why_not_save(t.page()), "Add their callsign first.");
    CHECK_EQ(t.why_not({{"call", "smoke"}}), "That isn't a callsign.");
    CHECK_EQ(t.why_not({{"call", ""}}), "Add their callsign first.");
    CHECK_EQ(t.why_not({{"received", "very good"}}), "A report looks like 599, or in JS8 like -12.");
    CHECK_EQ(t.why_not({{"grid", "HOME"}}), "That isn't a grid square. It looks like IO91WM.");
    // All or nothing.
    CHECK(t.why_not({{"name", "Karl"}, {"grid", "HOME"}}) != "");
    CHECK_EQ(t.page().name, "");
    t.pages.correct({{"call", "q9xyz"}, {"grid", "jo31"}, {"sent", "579"}});
    CHECK(t.lit());
    CHECK(t.save());
    CHECK(t.logbook[0]["at"].get<int64_t>() > 1'000'000);
    CHECK_EQ(t.logbook[0]["hz"], 14'071'500);
    CHECK_EQ(t.logbook[0]["mode"], "PSK31");
    CHECK_EQ(t.logbook[0]["rst_sent"], "579");
    CHECK_EQ(t.logbook[0]["gridsquare"], "JO31");
    // What was typed stays, whatever is heard.
    t.hears("Q9XYZ", true, "339");
    CHECK_EQ(t.page().received, "589");
    t.pages.correct({{"received", "-7"}});
    CHECK_EQ(t.page().received, "-07");
}

void six_pages() {
    Table t;
    t.hears("Q9XYZ", true, "589");  // not saved
    t.sends("", true);
    for (const char* call : {"Q1AAA", "Q1AAB", "Q1AAC", "Q1AAD", "Q1AAE", "Q1AAF"}) t.hears(call, false);
    CHECK_EQ(t.pages.calls().size(), 6u);
    CHECK_EQ(t.pages.calls().back(), "Q9XYZ");
    CHECK_EQ(t.pages.calls().front(), "Q1AAF");
    CHECK(t.pages.take_lost().empty());
    // All unsaved: the oldest goes, and is told.
    Table u;
    for (const char* call : {"Q1AAA", "Q1AAB", "Q1AAC", "Q1AAD", "Q1AAE", "Q1AAF", "Q1AAG"})
        u.hears(call, true, "599");
    CHECK_EQ(u.who(), "Q1AAA");
    CHECK_EQ(u.pages.calls().size(), 6u);
    CHECK(u.pages.take_lost() == std::vector<std::string>{"Q1AAB"});
    CHECK(u.pages.take_lost().empty());
}

void until_the_next_time() {
    Table t;
    t.hears("Q7DEF", false);
    t.sends();  // he never answered
    t.pages.talk_to("Q9XYZ");
    t.sends();
    t.hears("Q9XYZ", true, "589");
    CHECK(t.pages.unsaved() == std::vector<std::string>{"Q9XYZ"});
    const json kept = json::parse(t.pages.to_keep().dump());
    CHECK_EQ(kept.size(), 1u);
    Table later;
    later.pages.from_kept(kept);
    CHECK_EQ(later.who(), "Q9XYZ");
    CHECK(later.lit());
    CHECK_EQ(later.page().began, t.page().began);
    // It doesn't keep anybody else from having the page.
    later.hears("Q5GHI", false);
    CHECK_EQ(later.who(), "Q5GHI");
    later.pages.talk_to("Q9XYZ");
    CHECK(later.save());
    // Rubbish in the settings.
    Table other;
    other.pages.from_kept(json::array({1, nullptr, json::object(), "x"}));
    CHECK(other.pages.unsaved().empty());
}

void another_mode() {
    Table t;
    t.hears("Q9XYZ", true, "589");
    t.pages.went_away();
    t.pages.usual_report("");
    t.mode = "JS8";
    t.hears("Q9XYZ", true, "-12");
    CHECK_EQ(t.page().received, "589");
    CHECK_EQ(t.page().mode, "PSK31");
    t.save();
    t.sends("-08");
    t.hears("Q9XYZ", true, "-11");
    CHECK(t.lit());
    t.save();
    CHECK_EQ(t.logbook[1]["mode"], "JS8");
    CHECK_EQ(t.logbook[1]["rst_sent"], "-08");
    CHECK_EQ(t.logbook[1]["rst_rcvd"], "-11");
    // Who was only heard isn't here any more.
    Table u;
    u.hears("Q9XYZ", false);
    u.pages.went_away();
    CHECK(!u.pages.open());
    CHECK(u.pages.calls().empty());
}

void after_our_own_cq() {
    Table t;
    t.hears("Q9XYZ", true, "589");
    t.sends("599");
    t.save();
    t.pages.called_cq();
    t.hears("Q7DEF", true);
    CHECK_EQ(t.who(), "Q7DEF");
    t.sends("599");
    t.hears("Q7DEF", true, "579");
    CHECK(t.lit());
}

// His callsign didn't come through, and it's clear who it is.
void without_a_callsign() {
    Table t;
    t.hears("", true, "589");
    CHECK(!t.pages.open());
    t.hears("Q9XYZ", false);
    t.hears("", true, "589");
    CHECK(!t.lit());  // we haven't sent him anything
    t.sends();
    t.hears("", false, "589");
    CHECK(!t.lit());
    t.hears("", true, "589");
    CHECK(t.lit());
}
}  // namespace

int main() {
    a_whole_contact();
    pressed_twice();
    the_next_one();
    never_in_the_middle();
    typed_wrong();
    the_same_person_again();
    ten_seconds_after_the_goodbye();
    unsaved_stays_one();
    typed_by_hand();
    six_pages();
    until_the_next_time();
    another_mode();
    after_our_own_cq();
    without_a_callsign();
    return checks_failed();
}
