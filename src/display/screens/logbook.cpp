#include "logbook.hpp"

#include <algorithm>

#include "../frame.hpp"
#include "../list.hpp"
#include "../moment.hpp"
#include "../words.hpp"
#include "screens.hpp"

namespace ox {
namespace logbook {
constexpr const char* kept_name = "display.logbook";
constexpr const char* page_names[] = {"contacts", "heard", "recordings", "pictures"};

const std::array<Site, 4> sites{
    {{"lotw", "LoTW"}, {"qrz", "QRZ"}, {"eqsl", "eQSL"}, {"clublog", "Club Log"}}};

bool is_on(const Display& display, const Site& site) {
    return display.services.setting(std::string("logbook.") + site.id + ".on", false);
}

// ---- what is remembered

static json kept = nullptr;  // nothing yet; an object as soon as Settings has answered
static std::array<Place, 4> places;
static json before_;
static int open_screens = 0;

LogbookScreen::LogbookScreen(Display& d, Around around) : Screen(d, {"logbook", around}) {
    ++open_screens;
}
LogbookScreen::~LogbookScreen() {
    if (--open_screens == 0) before_ = json::object();
}
json& before() {
    if (!before_.is_object()) before_ = json::object();
    return before_;
}
Place& place_in(Page page) {
    return places[size_t(page)];
}

const json& remembered(const char* what) {
    return field(kept, what);
}
void remember(Display& display, const char* what, const json& value) {
    if (!kept.is_object()) kept = json::object();
    if (field(kept, what) == value) return;
    if (value.is_null())
        kept.erase(what);
    else
        kept[what] = value;
    display.services.change("Settings", "keep", {{"name", kept_name}, {"value", kept}});
}

// ---- the pages

std::unique_ptr<Screen> make_page(Display& display, Page page) {
    switch (page) {
        case Page::contacts:
            return make_contacts(display);
        case Page::heard:
            return make_heard(display);
        case Page::recordings:
            return make_recordings(display);
        case Page::pictures:
            return make_pictures(display);
    }
    return nullptr;
}

static void open_instead(Display& display, Page page) {
    display.back();
    display.open(make_page(display, page));
}

Button list_button(Display& display, Page now) {
    static constexpr const char* words[] = {"Contacts", "Heard", "Recordings", "Pictures"};
    return Button(tr("List"), tr(words[size_t(now)]), [&display, now](const Press&) {
        const auto next = Page((size_t(now) + 1) % std::size(page_names));
        remember(display, "page", page_names[size_t(next)]);
        open_instead(display, next);
    });
}

static Page last_page(const Display& display) {
    const json& name = remembered("page");
    for (size_t i = 0; i < std::size(page_names); ++i)
        if (name == page_names[i]) return Page(i);
    // Without a callsign of your own you can't have had a contact yet.
    return display.services.setting("me.call", "").empty() ? Page::heard : Page::contacts;
}

// The first time after Display has started it isn't known yet what was remembered. The answer comes from the
// same program that has the contacts, so there's no more to wait for than there is anyway.
class Opening : public LogbookScreen {
public:
    Opening(Display& d, std::function<void()> then)
        : LogbookScreen(d), then_(std::move(then)), frame_(root), list_(root, {}, app_box()) {}
    void update() override {
        list_.empty(tr("Starting Logbook..."), "");
        list_.show(0, {});
        frame_.show({.title = tr("Logbook")});
    }

private:
    void take() {
        if (!kept_.known() || kept.is_object()) return;
        kept = (*kept_).is_object() ? *kept_ : json::object();
        display.back();
        then_();  // this screen stays until the next picture
    }

    std::function<void()> then_;
    AppFrame frame_;
    List list_;
    Look kept_{display.services, "Settings", "kept", [this] { take(); }, {{"name", kept_name}}};
};

void when_remembered(Display& display, std::function<void()> then) {
    if (kept.is_object()) return then();
    display.open(std::make_unique<Opening>(display, std::move(then)));
}

// ---- the words

static int year_of(std::time_t time) {
    std::tm t{};
    return gmtime_r(&time, &t) ? t.tm_year : 0;
}
static std::string time_and_date(std::time_t time, std::time_t now) {
    if (year_of(time) != year_of(now)) return date_words(time);
    return date_words(time, false) + " " + clock_words(time);
}
std::string time_and_date(std::time_t utc) {
    return time_and_date(utc, utc_now());
}
std::string your_time_and_date(std::time_t utc) {
    return time_and_date(local(utc), local(utc_now()));
}
// "31 December 14:31 UTC", to be sure it's the right one.
std::string in_full(std::time_t utc) {
    static constexpr const char* months[] = {"January",   "February", "March",    "April",
                                             "May",       "June",     "July",     "August",
                                             "September", "October",  "November", "December"};
    std::tm t{};
    gmtime_r(&utc, &t);
    const std::string day = std::to_string(t.tm_mday), month = tr(months[size_t(t.tm_mon)]);
    if (t.tm_year == year_of(utc_now())) return tr("{1} {2} {3} UTC", {day, month, clock_words(utc)});
    return tr("{1} {2} {3}, {4} UTC", {day, month, std::to_string(t.tm_year + 1900), clock_words(utc)});
}
std::string clock_now() {
    return tr("{1} UTC", {clock_words(utc_now())});
}
std::string card_free(const Look& card) {
    if (!card["free_bytes"].is_number()) return "";
    const double bytes = card.get("free_bytes", 0.);
    const std::string size = bytes >= 10e9  ? tr("{1} GB", {number(bytes / 1e9)})
                             : bytes >= 1e9 ? tr("{1} GB", {number(bytes / 1e9, 1)})
                                            : tr("{1} MB", {number(bytes / 1e6)});
    return tr("{1} free", {size});
}
std::string flag_of(const json& entry) {
    std::string flag = field(entry, "flag", "");
    for (char& c : flag)
        if (c >= 'A' && c <= 'Z') c = char(c + 'a' - 'A');
    return flag;
}
std::string where(const json& entry, const char* mode_field) {
    const double hz = field(entry, "hz", 0.);
    const std::string at = hz > 0 ? tr("{1} MHz", {mhz(hz)}) : field(entry, "band", ""),
                      mode = field(entry, mode_field, "");
    return at.empty() || mode.empty() ? at + mode : at + " " + mode;
}

std::string list_words(const std::vector<std::string>& names) {
    std::string out;
    for (size_t i = 0; i < names.size(); ++i)
        out = i == 0                  ? names[i]
              : i + 1 == names.size() ? tr("{1} and {2}", {out, names[i]})
                                      : tr("{1}, {2}", {out, names[i]});
    return out;
}

// Two things say how a contact stands: ADIF's own fields, which come along with a log from another program,
// and Logbook's queue, which knows what waits, why, and what was refused.
Online online(const json& contact) {
    Online out;
    const auto is = [&](const char* name, const char* value) { return field(contact, name, "") == value; };
    const auto uploaded = [&](const char* name) { return is(name, "Y") || is(name, "M"); };
    const std::pair<bool, bool> by_fields[] = {
        {is("lotw_qsl_sent", "Y"), is("lotw_qsl_rcvd", "Y")},
        {uploaded("qrzcom_qso_upload_status"), is("qrzcom_qso_download_status", "Y")},
        {is("eqsl_qsl_sent", "Y"), is("eqsl_qsl_rcvd", "Y")},
        {uploaded("clublog_qso_upload_status"), !field(contact, "app_ox62_clublog_match_date", "").empty()},
    };
    std::string refusal, reason, check;
    bool can_go = false;  // waits, and nothing is in the way
    const json& queue = field(contact, "sites");
    for (size_t i = 0; i < sites.size(); ++i) {
        std::string state, why;
        if (queue.is_array())
            for (const json& row : queue)
                if (field(row, "site", "") == sites[i].id)
                    state = field(row, "state", ""), why = field(row, "reason", "");
        const bool confirmed = state == "confirmed" || by_fields[i].second;
        if (confirmed) out.confirmed_by.emplace_back(sites[i].name);
        if (confirmed || by_fields[i].first || state == "sending" || state == "sent" || state == "unknown")
            out.gone_to.emplace_back(sites[i].name);
        out.waits |= state == "waiting";
        can_go |= state == "waiting" && why.empty();
        if (state == "waiting" && !why.empty()) reason = why;
        if (state == "refused")
            refusal = why.empty() ? tr("{1} refused it.", {sites[i].name})
                                  : tr("{1} refused it: {2}", {sites[i].name, why});
        if (state == "unknown") check = tr("Sent, not confirmed by {1}. Check there.", {sites[i].name});
    }
    if (is("qsl_rcvd", "Y") || is("qsl_rcvd", "V")) out.confirmed_by.push_back(tr("a paper card"));
    out.word = !refusal.empty()            ? tr("Refused")
               : can_go                    ? tr("Waiting")
               : !out.confirmed_by.empty() ? tr("Confirmed")
               : !out.gone_to.empty()      ? tr("Sent")
               : out.waits                 ? tr("Waiting")
                                           : "";
    out.refused = !refusal.empty();
    out.trouble = !refusal.empty() ? refusal : !reason.empty() ? reason : check;
    if (out.refused && !out.gone_to.empty())
        out.trouble += " " + tr("It's on {1}, so it can't be changed here.", {list_words(out.gone_to)});
    return out;
}
}  // namespace logbook

std::unique_ptr<Screen> make_logbook(Display& display, const std::string& at) {
    using namespace logbook;
    if (at == "new") {
        if (kept.is_object()) return make_contact_now(display);
        return std::make_unique<Opening>(display, [&display] { display.open(make_contact_now(display)); });
    }
    std::optional<Page> page;
    for (size_t i = 0; i < std::size(page_names); ++i)
        if (at == page_names[i]) page = Page(i);
    if (kept.is_object()) return make_page(display, page.value_or(last_page(display)));
    return std::make_unique<Opening>(
        display, [&display, page] { display.open(make_page(display, page.value_or(last_page(display)))); });
}
}  // namespace ox
