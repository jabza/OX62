// Sites: where contacts are sent to, how that is going, and setting each of them up.
#include <algorithm>

#include "../frame.hpp"
#include "../list.hpp"
#include "../moment.hpp"
#include "../moving_line.hpp"
#include "../words.hpp"
#include "keyboard.hpp"
#include "logbook.hpp"

namespace ox::logbook {
namespace {
// What one site needs, in the order of the rows.
struct Need {
    enum Kind { on, text, secret, certificate, confirmations, older, test } kind;
    const char *key, *label, *help = "";  // key: the last part of its setting's name
    int most = 0;
};
const std::vector<Need> lotw{{Need::on, "on", "Send contacts"},
                             {Need::certificate, "certificate", "Certificate"},
                             {Need::text, "user", "Username", "The one you log in with at LoTW", 40},
                             {Need::secret, "password", "Password", "Only for fetching confirmations", 80},
                             {Need::confirmations, "confirmations", "Get confirmations"},
                             {Need::older, "", "Older contacts"},
                             {Need::test, "", "Test"}};
const std::vector<Need> qrz{{Need::on, "on", "Send contacts"},
                            {Need::secret, "key", "API key", "In your logbook on QRZ, under Settings", 80},
                            {Need::confirmations, "confirmations", "Get confirmations"},
                            {Need::older, "", "Older contacts"},
                            {Need::test, "", "Test"}};
const std::vector<Need> eqsl{
    {Need::on, "on", "Send contacts"},
    {Need::text, "user", "Username", "Your callsign, as you log in at eQSL", 40},
    {Need::secret, "password", "Password", "The one you log in with at eQSL", 80},
    {Need::text, "place", "Name of your place", "Its QTH nickname at eQSL, if you have more", 40},
    {Need::confirmations, "confirmations", "Get confirmations"},
    {Need::older, "", "Older contacts"},
    {Need::test, "", "Test"}};
const std::vector<Need> clublog{
    {Need::on, "on", "Send contacts"},
    {Need::secret, "token", "Token", "Made in Club Log, under Settings, API", 200},
    {Need::confirmations, "confirmations", "Get confirmations"},
    {Need::older, "", "Older contacts"},
    {Need::test, "", "Test"}};
const std::vector<Need>& needs_of(const Site& site) {
    const std::string_view id = site.id;
    return id == "lotw" ? lotw : id == "qrz" ? qrz : id == "eqsl" ? eqsl : clublog;
}

const json& row_of(const json& all, const char* site) {
    static const json none = json::object();
    if (all.is_array())
        for (const json& one : all)
            if (field(one, "site", "") == site) return one;
    return none;
}

// "QRZ: working. Confirmations fetched today at 00:02 UTC." in the list, and on the site's own page without
// its name.
std::string how_it_goes(const Site& site, const json& online, bool in_the_list) {
    const std::string state = field(online, "state", ""), message = field(online, "message", "");
    const auto at = field(online, "fetched", int64_t(0));
    const auto is = [&](const char* with_name, const char* alone) {
        return in_the_list ? tr(with_name, {site.name}) : tr(alone);
    };
    std::string out = state == "working" ? is("{1}: working.", "Working.")
                      : state == "off"   ? is("{1}: off.", "Off.")
                                         : "";
    if (!message.empty()) out = in_the_list ? tr("{1}: {2}", {site.name, message}) : message;
    if (!at || (in_the_list && !message.empty())) return out;  // the line is full
    const std::string when = at / 86400 == utc_now() / 86400
                                 ? tr("today at {1} UTC", {clock_words(at)})
                                 : tr("on {1} at {2} UTC", {date_words(at, false), clock_words(at)});
    return out + (out.empty() ? "" : " ") + tr("Confirmations fetched {1}.", {when});
}

// ---- one site

class SitePage : public LogbookScreen {
public:
    SitePage(Display& d, const Site& site)
        : LogbookScreen(d),
          site_(site),
          needs_(needs_of(site)),
          frame_(root),
          list_(root, columns(), app_box()) {}

    void update() override {
        list_.show(int(needs_.size()), [this](int i) { return row(needs_[size_t(i)]); });
        FrameLook look;
        look.title = tr("Logbook");
        look.part = tr("Sites, {1}", {site_.name});
        look.right = clock_now();
        look.status_colour = Colour::text;
        look.status = how_it_goes(site_, online(), false);
        if (look.status.empty())
            look.status = tr("Only contacts you save from now on are sent by themselves.");
        look.count = tr("{1} of {2}", {std::to_string(list_.chosen() + 1), std::to_string(needs_.size())});
        frame_.show(std::move(look));
    }

    Buttons buttons() override {
        Button forget(tr("Forget login"), "", [this](const Press&) { ask_to_forget(); });
        if (!has_login()) forget.cannot(tr("There's no login to forget."));
        return {Button(tr("Back"), "", [this](const Press&) { display.back(); }), std::move(forget), Button(),
                chosen().kind == Need::test ? Button() : test_button(), Button()};
    }

    std::optional<Button> choice() override {
        const Need& need = chosen();
        switch (need.kind) {
            case Need::on:
            case Need::confirmations:
                return Button(tr("Change"), tr(need.label),
                              [this, need](const Press&) { set(need, !is_set(need)); });
            case Need::text:
            case Need::secret:
                return Button(tr("Type"), tr(need.label), [this, need](const Press&) { ask_for(need); });
            case Need::certificate:
                return Button();
            case Need::older: {
                Button send(tr("Send"), tr("Older contacts"), [this](const Press&) { ask_to_send(); });
                if (!is_on(display, site_))
                    send.cannot(tr("Turn on Send contacts first."));
                else if (older() == 0)
                    send.cannot(tr("There are no older ones."));
                return send;
            }
            case Need::test:
                return test_button();
        }
        return Button();
    }

    bool turn(const Turn& turn) override {
        changed();
        if (turn.knob == Knob::outer) return list_.turn(turn.clicks), true;
        const Need& need = chosen();
        if (turn.knob != Knob::inner || (need.kind != Need::on && need.kind != Need::confirmations))
            return false;
        if (is_set(need) != (turn.clicks > 0)) set(need, turn.clicks > 0);
        return true;
    }

private:
    static std::vector<Column> columns() {
        return {{28, Column::left, 200, Colour::text},
                {238, Column::left, 170, Colour::accent},
                {418, Column::left, 347, Colour::text_dim}};
    }
    const Need& chosen() const { return needs_[size_t(std::max(list_.chosen(), 0))]; }
    const json& online() const { return row_of(online_["sites"], site_.id); }
    int older() const { return field(row_of(*counts_, site_.id), "older", 0); }
    std::string name_of(const Need& need) const {
        return std::string("logbook.") + site_.id + "." + need.key;
    }

    bool is_set(const Need& need) const {
        const std::string name = name_of(need);
        if (need.kind == Need::on) return display.services.setting(name, false);
        if (need.kind == Need::confirmations) return display.services.setting(name, true);
        if (need.kind == Need::text) return !display.services.setting(name, "").empty();
        return secrets_.get(name.c_str(), false);
    }
    bool has_login() const {
        return std::any_of(needs_.begin(), needs_.end(), [this](const Need& need) {
            return (need.kind == Need::secret || need.kind == Need::certificate || need.kind == Need::text) &&
                   is_set(need);
        });
    }
    void set(const Need& need, bool on) { display.services.set(name_of(need), on); }

    Row row(const Need& need) const {
        const std::string label = tr(need.label), yes = tr("On"), no = tr("Off");
        switch (need.kind) {
            case Need::on:
            case Need::confirmations:
                return {{label, is_set(need) ? yes : no, ""}};
            case Need::text:
                return {{label, display.services.setting(name_of(need), ""), ""}};
            case Need::secret:
                return {{label, is_set(need) ? tr("On the radio") : "", ""}};
            case Need::certificate: {
                if (is_set(need)) return {{label, tr("On the radio"), ""}};
                Row out{{label, tr("Add it on the web page, {1}", {display.known.address()})}};
                out.columns = {columns()[0], {238, Column::left, 527, Colour::text_dim}};
                return out;
            }
            case Need::older:
                return {{label, thousands(older()), older() ? tr("Never sent to {1}", {site_.name}) : ""}};
            case Need::test:
                return {{label, field(online(), "testing", false) ? tr("Testing...") : "", ""}};
        }
        return {};
    }

    void ask_for(const Need& need) {
        TextWish wish;
        wish.title = tr("{1} for {2}", {tr(need.label), site_.name});
        wish.help = tr(need.help);
        wish.most = need.most;
        if (need.kind == Need::secret) {
            wish.secret = true;
            wish.done = [this, name = name_of(need)](const std::string& text, const Press&) {
                change("Settings", "set_secret", {{"name", name}, {"value", text}});
            };
        } else {
            wish.least = 0;
            wish.text = display.services.setting(name_of(need), "");
            wish.done = [this, name = name_of(need)](const std::string& text, const Press&) {
                display.services.set(name, text);
            };
        }
        ask_text(display, std::move(wish));
    }

    Button test_button() {
        Button out(tr("Test"), "", [this](const Press&) {
            display.say(tr("Testing {1}...", {site_.name}), MessageLook::Kind::info);
            change("Online", "site_test", {{"site", site_.id}}, [this](const json& answer) {
                const std::string message = field(answer, "message", "");
                display.say(message.empty() ? tr("{1} works.", {site_.name}) : message);
            });
        });
        if (!has_login()) out.cannot(tr("Add your login first."));
        return out;
    }

    void ask_to_forget() {
        Card card;
        card.look.title = tr("Forget your login for {1}?", {site_.name});
        card.look.lines = {tr("Nothing more is sent there until you add it again. Your contacts stay.")};
        card.deed = tr("Forget");
        card.then = [this](const Press&) {
            for (const Need& need : needs_) {
                if (!is_set(need)) continue;
                if (need.kind == Need::text)
                    display.services.set(name_of(need), "");
                else if (need.kind == Need::secret || need.kind == Need::certificate)
                    change("Settings", "set_secret", {{"name", name_of(need)}, {"value", ""}});
            }
        };
        display.ask(std::move(card));
    }

    void ask_to_send() {
        Card card;
        card.look.title = older() == 1
                              ? tr("Send 1 older contact to {1}?", {site_.name})
                              : tr("Send {1} older contacts to {2}?", {thousands(older()), site_.name});
        card.look.lines = {tr("Once they are there, they can't be changed here any more.")};
        card.danger = false;
        card.deed = tr("Send");
        card.then = [this](const Press&) { change("Logbook", "send_older", {{"site", site_.id}}); };
        display.ask(std::move(card));
    }

    const Site site_;
    const std::vector<Need>& needs_;
    AppFrame frame_;
    List list_;
    Look counts_{display.services, "Logbook", "sites", [this] { changed(); }};
    Look online_{display.services, "Online", "sites", [this] { changed(); }};
    Look secrets_{display.services, "Settings", "secrets", [this] { changed(); }};
};

// ---- all of them

class Sites : public LogbookScreen {
public:
    explicit Sites(Display& d)
        : LogbookScreen(d), frame_(root), list_(root, columns(), app_box(true)), second_(root) {}

    void update() override {
        list_.show(int(sites.size()), [this](int i) { return row(sites[size_t(i)]); });
        FrameLook look;
        look.title = tr("Logbook");
        look.part = tr("Sites");
        look.two_lines = true;
        const auto synced = online_.get("synced", int64_t(0));
        const bool today = synced / 86400 == utc_now() / 86400;
        look.right = !synced ? clock_now()
                             : tr("Synced {1} UTC", {today ? clock_words(synced) : time_and_date(synced)});
        look.headings = {{tr("Site"), 28},
                         {tr("Sending"), 238},
                         {tr("Sent"), 398, Side::right},
                         {tr("Waiting"), 508, Side::right},
                         {tr("Confirmed"), 638, Side::right}};
        const Site& site = chosen();
        look.status_colour = Colour::text;
        look.status = how_it_goes(site, row_of(online_["sites"], site.id), true);
        look.count = tr("{1} of {2}", {std::to_string(list_.chosen() + 1), std::to_string(sites.size())});
        second_.show(display.services.setting("logbook.auto_sync", true)
                         ? tr("Each one is off until you turn it on.")
                         : tr("Auto sync is off. Sync now sends what's waiting."));
        frame_.show(std::move(look));
    }

    Buttons buttons() override {
        Button sync(tr("Sync now"), "", [this](const Press&) {
            change("Online", "sync", json::object(), [this](const json&) {
                display.say(tr("Sending what waits, and fetching confirmations."), MessageLook::Kind::info);
            });
        });
        if (std::none_of(sites.begin(), sites.end(), [this](const Site& one) { return is_on(display, one); }))
            sync.cannot(tr("Turn on a site first."));
        else if (online_.get("syncing", false))
            sync.cannot(tr("It's syncing now."));
        return {Button(tr("Back"), "", [this](const Press&) { display.back(); }), std::move(sync), Button(),
                Button(), Button()};
    }
    std::optional<Button> choice() override {
        return Button(tr("Open"), "",
                      [this](const Press&) { display.open(std::make_unique<SitePage>(display, chosen())); });
    }
    bool turn(const Turn& turn) override {
        if (turn.knob != Knob::outer) return false;
        list_.turn(turn.clicks);
        return true;
    }

private:
    static std::vector<Column> columns() {
        using enum Column::Kind;
        return {{28, left, 200, Colour::text},     {238, left, 60, Colour::accent},
                {238, left, 60, Colour::text_dim}, {398, right, 90, Colour::text},
                {508, right, 90, Colour::text},    {638, right, 90, Colour::accent}};
    }
    const Site& chosen() const { return sites[size_t(std::max(list_.chosen(), 0))]; }

    Row row(const Site& site) const {
        const json& counts = row_of(*counts_, site.id);
        const auto count = [&](const char* key) {
            return field(counts, key).is_number() ? thousands(field(counts, key, int64_t(0))) : "";
        };
        const bool on = is_on(display, site);
        return {{site.name, on ? tr("On") : "", on ? "" : tr("Off"), count("sent"), count("waiting"),
                 count("confirmed")}};
    }

    AppFrame frame_;
    List list_;
    MovingLine second_;
    Look counts_{display.services, "Logbook", "sites", [this] { changed(); }};
    Look online_{display.services, "Online", "sites", [this] { changed(); }};
};
}  // namespace

std::unique_ptr<Screen> make_sites(Display& display) {
    return std::make_unique<Sites>(display);
}
}  // namespace ox::logbook
