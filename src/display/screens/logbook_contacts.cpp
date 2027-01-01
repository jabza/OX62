#include <algorithm>

#include "../contact_form.hpp"
#include "../words.hpp"
#include "logbook_entries.hpp"

namespace ox::logbook {
namespace {
// "Park DE-0123"
std::string with_kind(const std::string& kind, const std::string& reference) {
    static constexpr std::pair<const char*, const char*> words[] = {
        {"hill", "Hill {1}"},
        {"park", "Park {1}"},
        {"island", "Island {1}"},
        {"nature", "Nature {1}"},
        {"bunker", "Bunker {1}"},
        {"lake", "Lake {1}"},
        {"history", "History {1}"},
        {"tower", "Tower {1}"},
        {"castle", "Castle {1}"},
        {"mill", "Mill {1}"},
        {"lighthouse", "Lighthouse {1}"},
    };
    for (const auto& [name, word] : words)
        if (kind == name) return tr(word, {reference});
    return reference;
}

std::string first_word(const std::string& text) {
    return text.substr(0, text.find(' '));
}

class Contacts : public Entries {
public:
    explicit Contacts(Display& d)
        : Entries(d, Page::contacts,
                  {"Contacts", "contacts", "contacts_map", "contacts_show", "contacts_zoom"}, columns()) {}

    Buttons buttons() override {
        return {list_button(display, Page::contacts), view_button(), Button(),
                Button(tr("Sites"), "", [this](const Press&) { display.open(make_sites(display)); }),
                on_map() ? zoom_button()
                         : Button(tr("New"), "", [this](const Press&) { open_new_contact(display); })};
    }
    std::optional<Button> choice() override {
        const auto id = field(chosen(), "id", int64_t(0));
        Button open(tr("Open"), "", [this, id](const Press&) { open_contact(display, id); });
        if (!id) open.cannot(tr("There are no contacts here yet."));
        return open;
    }

private:
    static std::vector<Column> columns() {
        using enum Column::Kind;
        return {{28, left, 126, Colour::text_dim},
                {158, left, 122, Colour::text},
                {287, left, 47, Colour::accent},
                {341, left, 66, Colour::text_dim},
                {413, left, 38, Colour::text},
                {454, left, 34, Colour::text},
                {494, flag},
                {520, left, 145, Colour::text_dim},
                {675, left, 90, Colour::text_dim},
                {675, left, 90, Colour::accent},
                {675, left, 90, Colour::warn}};
    }

    void fill(FrameLook& look) const override {
        look.right =
            tr(total() == 1 ? "{1} contact, {2}" : "{1} contacts, {2}", {thousands(total()), clock_now()});
        look.headings = {{tr("UTC"), 28},      {tr("Callsign"), 158}, {tr("Band"), 287},  {tr("Mode"), 341},
                         {tr("Reports"), 413}, {tr("Country"), 494},  {tr("Online"), 675}};
    }

    // Waiting and Sent, Confirmed, and Refused, each in its own colour.
    static size_t column_of(const std::string& word) {
        return word == tr("Confirmed") ? 9 : word == tr("Refused") ? 10 : 8;
    }

    Row row(const json& one) const override {
        const std::string word = online(one).word;
        Row out{{time_and_date(field(one, "at", int64_t(0))), field(one, "call", ""), field(one, "band", ""),
                 field(one, "mode_name", ""), first_word(field(one, "rst_sent", "")),
                 first_word(field(one, "rst_rcvd", "")), flag_of(one), field(one, "country", ""), "", "",
                 ""}};
        out.cells[column_of(word)] = word;
        return out;
    }

    // "DL0CALL, Anna, Berlin, JO62. 14.285 MHz, 5 W. Park DE-0123"
    std::string status(const json& one) const override {
        std::string who, what;
        const auto add = [](std::string& to, const std::string& more, const char* between) {
            if (!more.empty()) to += (to.empty() ? "" : between) + more;
        };
        for (const char* key : {"call", "name", "qth", "gridsquare"}) add(who, field(one, key, ""), ", ");
        const double hz = field(one, "hz", 0.);
        add(what, hz > 0 ? tr("{1} MHz", {mhz(hz)}) : field(one, "band", ""), ", ");
        const std::string watts = field(one, "tx_pwr", "");
        add(what, watts.empty() ? "" : tr("{1} W", {watts}), ", ");
        add(who, what, ". ");
        add(who, with_kind(field(one, "kind", ""), field(one, "reference", "")), ". ");
        add(who, other_places(one, false), ", ");
        return who;
    }

    Second second(const json& one) const override {
        const Online how = online(one);
        if (!how.trouble.empty()) return {how.trouble, how.refused ? Colour::warn : Colour::text_dim};
        const std::string own = field(one, "notes", ""), note = own.empty() ? field(one, "comment", "") : own,
                          mine = field(one, "my_reference", ""), also = other_places(one, true),
                          kind = field(one, "my_kind", ""), day = field(one, "qslrdate", "");
        std::string out;
        if (!mine.empty())
            out = tr(kind == "hill"   ? "Your hill: {1}"
                     : kind == "park" ? "Your park: {1}"
                                      : "Your place: {1}",
                     {also.empty() ? mine : tr("{1}, {2}", {mine, also})});
        if (field(one, "qsl_rcvd", "") == "Y" && day.size() == 8) {
            std::tm t{};
            t.tm_year = std::atoi(day.substr(0, 4).c_str()) - 1900;
            t.tm_mon = std::atoi(day.substr(4, 2).c_str()) - 1;
            t.tm_mday = std::atoi(day.substr(6).c_str());
            out += (out.empty() ? "" : ". ") + tr("Paper card came {1}", {date_words(timegm(&t))});
        }
        if (!note.empty()) out += (out.empty() ? "" : ". ") + note;
        return {out};
    }

    Nothing nothing() const override {
        if (display.services.setting("me.call", "").empty())
            return {tr("Contacts are people you've talked to."),
                    tr("What you've heard is under List, Heard.")};
        return {tr("No contacts yet."), new_adds(tr("New adds one, and Digital modes adds its own."))};
    }
    Nothing nothing_on_the_map() const override {
        return {tr("None of them has a place."), tr("Correct one to add its grid square.")};
    }

    // Filled when at least one contact with them is confirmed. When no site is on and nothing is confirmed
    // there's nothing to tell apart.
    void look_over(const Look& all) override {
        tells_apart_ = std::any_of(sites.begin(), sites.end(),
                                   [this](const Site& one) { return is_on(display, one); }) ||
                       std::any_of((*all).begin(), (*all).end(),
                                   [](const json& one) { return field(one, "confirmed", false); });
    }
    bool filled(const json& one) const override { return field(one, "confirmed", false) || !tells_apart_; }

    BesideLook beside(const json& one) const override {
        BesideLook out;
        const int times = field(one, "times", 1);
        const std::string call = field(one, "call", "");
        const auto line = [&](const std::string& text, Colour with) {
            if (!text.empty()) out.lines.push_back({text, with});
        };
        line(times > 1 ? tr("{1}, {2} contacts", {call, thousands(times)}) : call, Colour::text_value);
        line(place_words(one), Colour::text);
        line(far_away(one), Colour::text);
        line(where(one, one.contains("mode_name") ? "mode_name" : "mode"), Colour::accent);
        const std::string sent = field(one, "rst_sent", ""), received = field(one, "rst_rcvd", "");
        line(!sent.empty() && !received.empty() ? tr("Sent {1}, received {2}", {sent, received})
             : !sent.empty()                    ? tr("Sent {1}", {sent})
             : !received.empty()                ? tr("Received {1}", {received})
                                                : "",
             Colour::text);
        const auto at = field(one, "last", field(one, "at", int64_t(0)));
        line(tr("{1}, {2} UTC", {date_words(at), clock_words(at)}), Colour::text_dim);
        const Online how = online(one);
        if (!how.confirmed_by.empty())
            line(tr("Confirmed on {1}", {list_words(how.confirmed_by)}), Colour::accent);
        else if (field(one, "confirmed", false))
            line(tr("Confirmed"), Colour::accent);
        else
            line(how.word, how.word == tr("Refused") ? Colour::warn : Colour::text_dim);
        if (tells_apart_) out.filled = tr("Confirmed"), out.ring = tr("Not yet");
        return out;
    }

    bool tells_apart_ = false;
};
}  // namespace

std::unique_ptr<Screen> make_contacts(Display& display) {
    return std::make_unique<Contacts>(display);
}
}  // namespace ox::logbook
