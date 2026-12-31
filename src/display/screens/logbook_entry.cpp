// The forms: New contact, a saved contact, New in Heard, an entry in Heard, and the name and note of a file.
#include <algorithm>
#include <utility>

#include "../contact_form.hpp"
#include "../frame.hpp"
#include "../moment.hpp"
#include "../moving_line.hpp"
#include "../words.hpp"
#include "keyboard.hpp"
#include "logbook.hpp"

namespace ox::logbook {
namespace {
const std::vector<Fact> contact_facts{Fact::call,    Fact::rst_sent,  Fact::rst_rcvd,  Fact::name,
                                      Fact::place,   Fact::grid,      Fact::reference, Fact::my_reference,
                                      Fact::note,    Fact::frequency, Fact::mode,      Fact::power,
                                      Fact::my_call, Fact::my_grid,   Fact::date,      Fact::time};
const std::vector<Fact> cards{Fact::card_sent, Fact::card_rcvd};
constexpr Fact last_card = Fact::card_rcvd;
const std::vector<Fact> heard_facts{Fact::call,      Fact::signal, Fact::name, Fact::grid, Fact::note,
                                    Fact::frequency, Fact::mode,   Fact::date, Fact::time};

// Where the draft of a form is remembered.
const char* draft_name(Page page, bool saved) {
    if (page == Page::contacts) return saved ? "contact_change" : "contact";
    return saved ? "heard_change" : "heard_new";
}

// The mode the radio needs for it: "FT8" is heard on "usb-d". Without one it stays as it is.
json radio_mode(const std::string& mode) {
    if (mode.empty() || mode == "SSB") return nullptr;
    for (const char* name : {"usb", "lsb", "cw", "am", "fm"})
        if (capitals(name) == mode) return name;
    return "usb-d";
}

// Which row a refusal is about. The words are Logbook's, the same as on the web page.
std::optional<Fact> about_row(const std::string& refusal) {
    static constexpr std::pair<const char*, Fact> words[] = {
        {"callsign", Fact::call},  {"time", Fact::time},           {"date", Fact::date},
        {"1930", Fact::date},      {"grid square", Fact::grid},    {"power", Fact::power},
        {"band", Fact::frequency}, {"frequency", Fact::frequency}, {"mode", Fact::mode},
    };
    for (const auto& [word, fact] : words)
        if (refusal.find(word) != refusal.npos) return fact;
    return std::nullopt;
}

class EntryPage : public LogbookScreen {
public:
    EntryPage(Display& d, Page page, int64_t id, ContactForm::Wish wish, bool type_the_call = false)
        : LogbookScreen(d), page_(page), id_(id), type_the_call_(type_the_call), frame_(root), second_(root) {
        wish.heard = page == Page::heard;
        if (!id || wish.heard)
            begin(std::move(wish));
        else
            contact_.emplace(d.services, "Logbook", "contact", [this] { take_contact(); }, json{{"id", id}});
    }
    ~EntryPage() override {
        if (!done_) keep_draft();
    }
    void opened() override {
        if (type_the_call_ && form_ && form_->value(Fact::call).empty()) form_->type(Fact::call);
    }

    void update() override {
        FrameLook look;
        look.title = tr("Logbook");
        look.right = clock_now();
        look.two_lines = true;
        look.status_colour = Colour::text;
        if (form_) {
            const bool read_by_the_radio =
                id_ && page_ == Page::heard && field(saved_, "source", "") != "you";
            form_->only.clear();
            if (locked()) form_->only = cards;
            if (read_by_the_radio) form_->only = {Fact::call, Fact::name, Fact::note};
            form_->why_not = locked() ? on_a_site() : tr("The radio measured this.");
            form_->show();
            look.part = title();
            look.status =
                locked() ? tr("It's on {1}, so only the paper card can be marked.", {list_words(gone_to_)})
                         : form_->status();
            look.count = form_->count();
            if (!turning_) keep_draft();
            const bool no_call = page_ == Page::contacts && form_->value(Fact::my_call).empty();
            second_.show(no_call ? tr("Your callsign is empty. Add it here, or for good in Settings, System.")
                                 : until(),
                         no_call ? Colour::warn : Colour::text_dim);
        }
        if (display.known.sending()) before() = json::object();
        frame_.show(std::move(look));
    }

    Buttons buttons() override {
        Buttons out;
        out[0] = Button(id_ ? tr("Back") : tr("Cancel"), "", [this](const Press&) { leave(); });
        if (!form_) return out;
        const auto save = [this](const Press&) { this->save(); };
        out[1] = page_ == Page::contacts ? Button(tr("Save QSO"), "", save) : Button(tr("Save"), "", save);
        if (const std::string why = why_not_now(); !why.empty()) out[1].cannot(why);
        if (id_ && page_ == Page::contacts)
            out[4] = Button(tr("Delete"), "", [this](const Press&) { ask_to_delete(); });
        if (id_ && page_ == Page::heard) {
            const double hz = field(saved_, "hz", 0.);
            out[3] = Button(tr("Listen to"), hz > 0 ? mhz(hz) : field(saved_, "band", ""),
                            [this, hz](const Press&) {
                                json wish{{"hz", hz}};
                                if (const json mode = radio_mode(field(saved_, "mode", "")); !mode.is_null())
                                    wish["mode"] = mode;
                                listen("Radio", "tune", wish);
                            });
            if (hz <= 0) out[3].cannot(tr("Only its band is known."));
        }
        return out;
    }
    std::optional<Button> choice() override { return form_ ? form_->choice() : Button(); }

    bool turn(const Turn& turn) override {
        if (!form_) return false;
        saving_ = 0;
        turning_ = turn.knob == Knob::inner;
        return form_->turn(turn);
    }
    bool press(const Press& press) override {
        if (press.key != Key::escape) return false;
        leave();
        return true;
    }
    void covered() override { turning_ = false; }
    bool moves() const override { return second_.moves(); }

private:
    void begin(ContactForm::Wish wish) {
        if (page_ == Page::contacts)
            wish.facts = contact_facts;
        else
            wish.facts = heard_facts;
        if (id_ && page_ == Page::contacts) wish.facts.insert(wish.facts.end(), cards.begin(), cards.end());
        saved_ = wish.saved;
        gone_to_ = page_ == Page::contacts && id_ ? online(saved_).gone_to : std::vector<std::string>();
        form_.emplace(display, root, app_box(true), std::move(wish), [this] {
            saving_ = 0;
            changed();
        });
        const json& draft = remembered(draft_name(page_, id_ != 0));
        if (draft.is_object() && field(draft, "id", int64_t(0)) == id_) form_->go_on_with(draft);
        if (locked()) form_->choose(last_card);  // the rest is in the list already
        changed();
    }
    void take_contact() {
        if (!contact_->known()) return changed();
        const json& now = **contact_;
        if (!now.is_object()) {
            if (!done_ && !deleting_)
                display.say(tr("That entry isn't there any more."), MessageLook::Kind::warn);
            return give_up();
        }
        if (!form_) return begin({.saved = now});
        saved_ = now;
        gone_to_ = online(now).gone_to;  // it may be on its way to a site by now
        form_->saved(now);
        changed();
    }

    bool locked() const { return !gone_to_.empty(); }
    std::string on_a_site() const {
        return tr("It's on {1}, so it can't be changed here.", {list_words(gone_to_)});
    }

    std::string title() const {
        const std::string call = form_->value(Fact::call);
        const auto when = form_->moment();
        if (page_ == Page::heard)
            return id_ ? tr("Heard, {1}", {field(saved_, "call", "")}) : tr("New in Heard");
        if (id_)
            return tr("Contact with {1}, {2}", {field(saved_, "call", ""), when ? date_words(*when) : ""});
        return form_->today() ? tr("New contact") : tr("New contact, {1}", {form_->day()});
    }

    // How long it can still be corrected.
    std::string until() const {
        if (locked()) return tr("Something wrong? Delete it and add it again with New.");
        if (!id_ || page_ != Page::contacts || !online(saved_).waits) return "";
        if (!display.services.setting("logbook.auto_sync", true))
            return tr("Can be corrected until you press Sync now.");
        const auto at = field(saved_, "send_after", int64_t(0));
        if (at <= utc_now()) return "";
        return tr("Can be corrected until {1} UTC.",
                  {at / 86400 == utc_now() / 86400 ? clock_words(at) : time_and_date(at)});
    }

    std::string why_not_now() const {
        if (id_ && !form_->touched()) return gone_to_.empty() ? tr("Nothing has changed.") : on_a_site();
        if (!form_->value(Fact::call).empty()) return "";
        return page_ == Page::contacts ? tr("Add their callsign first.")
                                       : tr("Add a callsign or a name first.");
    }

    // ---- saving it, or not

    void save() {
        // A second press while the first is on its way would save it twice.
        if (saving_ && (now_ms() | 1) - saving_ < 3000) return;
        saving_ = now_ms() | 1;
        json given = form_->given();
        if (id_) given["id"] = id_;
        const auto done = [this](const json& answer) { saved(field(answer, "id", id_)); };
        if (page_ == Page::contacts) return ask(id_ ? "contact_change" : "contact_add", given, done);
        if (id_) return ask("heard_change", given, done);
        ask("heard_write", {{"entries", json::array({given})}}, [this](const json& answer) {
            const json line = answer.is_array() && !answer.empty() ? answer[0] : json();
            const std::string why = field(line, "why", "");
            if (why.empty())
                saved(field(line, "id", field(line, "already", int64_t(0))));
            else
                refused(why);
        });
    }
    // The form has to know of a refusal as well.
    void ask(const std::string& action, const json& args, std::function<void(const json&)> done) {
        logbook_.change(action, args, [this, done = std::move(done)](const Answer& answer) {
            if (answer.ok)
                done(answer.value);
            else
                refused(answer.error);
        });
    }
    // It stays, and the ring goes to the row that is wrong.
    void refused(const std::string& why) {
        saving_ = 0;
        deleting_ = false;
        display.services.refused(why);
        if (const auto row = about_row(why)) form_->choose(*row);
    }

    void saved(int64_t id) {
        done_ = true;
        remember(display, draft_name(page_, id_ != 0), nullptr);
        if (page_ == Page::contacts && !id_) before() = form_->carry();
        // The list opens on it, whichever band it's on.
        Place& place = place_in(page_);
        place.id = id;
        place.call = form_->value(Fact::call);
        place.go_there = id != 0;
        if (!place.band.empty() && place.band != form_->band()) place.band.clear();
        if (page_ == Page::heard && id_ && field(saved_, "source", "") != "you") place.yours = false;
        display.say(page_ == Page::contacts ? saved_words() : tr("Saved to Heard."));
        display.back();
    }
    std::string saved_words() const {
        std::vector<std::string> on;
        for (const Site& site : sites)
            if (is_on(display, site)) on.emplace_back(site.name);
        // What isn't on a ham band goes to no site.
        if (id_ || on.empty() || form_->band().empty()) return tr("Saved to Contacts.");
        return tr(display.services.setting("logbook.auto_sync", true)
                      ? "Saved. It goes to {1} in an hour."
                      : "Saved. It goes to {1} with Sync now.",
                  {list_words(on)});
    }

    void ask_to_delete() {
        const std::string at = where(saved_, "mode_name"), when = in_full(field(saved_, "at", int64_t(0)));
        Card card;
        card.look.title = tr("Delete the contact with {1}?", {field(saved_, "call", "")});
        card.look.lines = {
            (at.empty() ? when : when + ", " + at) + ".",
            gone_to_.empty() ? tr("You can't bring it back.")
                             : tr("It stays on {1}. You can't bring it back here.", {list_words(gone_to_)})};
        card.deed = tr("Delete");
        card.then = [this](const Press&) {
            deleting_ = true;
            ask("contact_delete", {{"id", id_}}, [this](const json&) { give_up(); });
        };
        display.ask(std::move(card));
    }

    void give_up() {
        if (std::exchange(done_, true)) return;
        remember(display, draft_name(page_, id_ != 0), nullptr);
        display.back();
    }

    bool worth_keeping() const { return form_ && form_->touched() && !form_->value(Fact::call).empty(); }
    // Leaving with APP or GEN, or switching off, isn't giving it up: it's there the next time.
    void keep_draft() {
        const char* name = draft_name(page_, id_ != 0);
        if (!worth_keeping()) {
            if (field(remembered(name), "id", int64_t(0)) == id_) remember(display, name, nullptr);
            return;
        }
        json draft = form_->draft();
        draft["id"] = id_;
        draft["call"] = form_->value(Fact::call);
        draft["given"] = form_->given();
        draft["given"].erase("at_off");  // that is when it's saved
        remember(display, name, draft);
    }

    void leave() {
        if (!worth_keeping()) return give_up();
        const std::string call = form_->value(Fact::call);
        Card card;
        card.look.title = page_ == Page::heard ? tr("Save {1} to Heard?", {call})
                          : id_                ? tr("Save the changes to {1}?", {call})
                                               : tr("Save the contact with {1}?", {call});
        card.danger = false;
        card.safe = tr("Keep editing");
        card.deed = page_ == Page::contacts ? tr("Save QSO") : tr("Save");
        card.then = [this](const Press&) { save(); };
        card.other = tr("Don't save");
        card.other_then = [this](const Press&) { give_up(); };
        display.ask(std::move(card));
    }

    const Page page_;
    const int64_t id_;  // of a saved one, or 0
    const bool type_the_call_;
    AppFrame frame_;
    MovingLine second_;
    std::optional<ContactForm> form_;  // once it's known what is in it
    std::optional<Look> contact_;
    json saved_;
    std::vector<std::string> gone_to_;
    bool done_ = false, turning_ = false, deleting_ = false;
    uint32_t saving_ = 0;  // when Save was pressed, until something is different
    Client logbook_{display.services.bus, "Logbook"};
};

// ---- the name and the note of a recording or a picture

class NamePage : public LogbookScreen {
public:
    NamePage(Display& d, NamedFile file)
        : LogbookScreen(d), file_(std::move(file)), frame_(root), list_(root, columns(), app_box()) {}

    void update() override {
        list_.show(2, [this](int i) {
            return Row{{i == 0 ? tr("Name") : tr("Note"), i == 0 ? file_.name : file_.note}};
        });
        FrameLook look;
        look.title = tr("Logbook");
        look.part = file_.title;
        look.right = file_.right;
        look.status_colour = Colour::text;
        look.status = on_name() && !file_.name.empty() && !file_.was.empty()
                          ? tr("Empty the name and it says {1} again.", {file_.was})
                          : tr("Both go along when you download it.");
        look.count = tr("{1} of {2}", {std::to_string(list_.chosen() + 1), "2"});
        frame_.show(std::move(look));
    }
    Buttons buttons() override {
        return {Button(tr("Back"), "", [this](const Press&) { display.back(); }), Button(), Button(),
                Button(), Button()};
    }
    std::optional<Button> choice() override {
        return Button(chosen().empty() ? tr("Add") : tr("Correct"), on_name() ? tr("Name") : tr("Note"),
                      [this](const Press&) { ask(); });
    }
    bool turn(const Turn& turn) override {
        if (turn.knob != Knob::outer) return false;
        list_.choose((std::max(list_.chosen(), 0) + std::abs(turn.clicks)) % 2);
        changed();
        return true;
    }

private:
    static std::vector<Column> columns() {
        return {{28, Column::left, 200, Colour::text}, {238, Column::left, 527, Colour::accent}};
    }
    bool on_name() const { return list_.chosen() <= 0; }
    std::string& chosen() { return on_name() ? file_.name : file_.note; }

    void ask() {
        TextWish wish;
        wish.title = on_name() ? tr("Name") : tr("Note");
        wish.most = on_name() ? 31 : 63;
        wish.help = tr("Up to {1} letters", {std::to_string(wish.most)});
        wish.least = 0;
        wish.letters = Letters::name;
        wish.text = chosen();
        wish.button = tr("Save");
        wish.done = [this, &text = chosen()](const std::string& typed, const Press&) {
            if (typed == text) return;
            json now{{"file", file_.file}, {"name", file_.name}, {"note", file_.note}};
            now[&text == &file_.name ? "name" : "note"] = typed;
            change(file_.service, file_.action, now, [this, &text, typed](const json&) {
                text = typed;
                display.say(tr("Saved."));
                changed();
            });
        };
        ask_text(display, std::move(wish));
    }

    NamedFile file_;
    AppFrame frame_;
    List list_;
};
}  // namespace

void open_new_contact(Display& display) {
    display.open(
        std::make_unique<EntryPage>(display, Page::contacts, 0, ContactForm::Wish{.before = before()}));
}
std::unique_ptr<Screen> make_contact_now(Display& display) {
    return std::make_unique<EntryPage>(display, Page::contacts, 0, ContactForm::Wish{}, true);
}
void open_contact(Display& display, int64_t id) {
    display.open(std::make_unique<EntryPage>(display, Page::contacts, id, ContactForm::Wish{}));
}
void open_new_heard(Display& display, const json& filled) {
    display.open(std::make_unique<EntryPage>(display, Page::heard, 0, ContactForm::Wish{.filled = filled}));
}
void open_heard(Display& display, const json& entry) {
    display.open(std::make_unique<EntryPage>(display, Page::heard, field(entry, "id", int64_t(0)),
                                             ContactForm::Wish{.saved = entry}));
}
void open_name_and_note(Display& display, NamedFile file) {
    display.open(std::make_unique<NamePage>(display, std::move(file)));
}

// Another contact is still open from before: what about that one?
static void ask_about(Display& display, const json& draft, std::function<void()> then) {
    Card card;
    card.look.title = tr("Save the contact with {1}?", {field(draft, "call", "")});
    card.look.lines = {tr("It isn't saved yet.")};
    card.danger = false;
    card.deed = tr("Save QSO");
    card.then = [&display, given = field(draft, "given"), then](const Press&) {
        display.services.change("Logbook", "contact_add", given, [&display, then](const json&) {
            remember(display, "contact", nullptr);
            display.say(tr("Saved to Contacts."));
            then();
        });
    };
    card.other = tr("Don't save");
    card.other_then = [&display, then](const Press&) {
        remember(display, "contact", nullptr);
        then();
    };
    display.ask(std::move(card));
}
}  // namespace ox::logbook

namespace ox {
void open_new_contact(Display& display, const json& filled) {
    using namespace logbook;
    when_remembered(display, [&display, filled] {
        // Without a callsign of your own you can't have had a contact yet.
        if (display.services.setting("me.call", "").empty()) return open_new_heard(display, filled);
        const auto open = [&display, filled] {
            display.open(
                std::make_unique<EntryPage>(display, Page::contacts, 0, ContactForm::Wish{.filled = filled}));
        };
        const json& draft = remembered("contact");
        if (draft.is_object() && !field(draft, "call", "").empty())
            ask_about(display, draft, open);
        else
            open();
    });
}
}  // namespace ox
