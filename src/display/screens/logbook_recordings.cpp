#include <algorithm>

#include "../frame.hpp"
#include "../list.hpp"
#include "../moment.hpp"
#include "../words.hpp"
#include "logbook.hpp"

namespace ox::logbook {
namespace {
std::string length(double seconds) {
    const auto all = int64_t(std::clamp(seconds, 0., 1e6));
    char text[32];
    if (all >= 3600)
        snprintf(text, sizeof text, "%d:%02d:%02d", int(all / 3600), int(all / 60 % 60), int(all % 60));
    else
        snprintf(text, sizeof text, "%d:%02d", int(all / 60), int(all % 60));
    return text;
}

class Recordings : public LogbookScreen {
public:
    explicit Recordings(Display& d) : LogbookScreen(d), frame_(root), list_(root, columns(), app_box()) {}
    // Leaving ends both: what plays is only heard here, and nobody would find the button to stop the other.
    ~Recordings() override {
        if (!playing().empty()) display.services.listen("Sound", "play_stop");
        if (mine_.empty() || recording() != mine_) return;
        display.services.listen("Sound", "record_stop", {{"file", mine_}});
        display.say(tr("Recording saved in Logbook."));
    }

    void update() override {
        FrameLook look;
        look.title = tr("Logbook");
        look.part = tr("Recordings");
        look.right = card_free(card_);
        look.status_colour = Colour::text;
        if (recordings_.rows())
            look.headings = {{tr("Your time"), 28},
                             {tr("Frequency"), 298, Side::right},
                             {tr("Mode"), 318},
                             {tr("Length"), 448, Side::right},
                             {tr("What it was"), 468}};
        if (recordings_.known())
            list_.empty(tr("Nothing recorded yet."), tr("Record starts one."));
        else
            list_.empty(tr("Starting Logbook..."), "");
        list_.show(recordings_.rows(), [this](int i) { return row(recordings_.row(i)); });
        const json& one = chosen();
        if (one.is_object()) {
            if (is_playing(one))
                look.status = tr("Playing, {1} of {2}. Turn the inner ring to go back or forward.",
                                 {length(at_s()), length(field(sound()["playing"], "of_s", 0.))});
            else
                look.status = status(one);
            look.count = tr("{1} of {2}", {thousands(list_.chosen() + 1), thousands(recordings_.rows())});
        }
        frame_.show(std::move(look));
    }

    Buttons buttons() override {
        const json& one = chosen();
        const bool named = !own_name(one).empty() || !field(one, "note", "").empty();
        Button name(named ? tr("Correct") : tr("Add"), tr("Name, note"),
                    [this](const Press&) { open_name(); });
        Button erase(tr("Delete"), "", [this](const Press&) { ask_to_delete(); });
        if (!one.is_object()) {
            name.cannot(tr("There are no recordings yet."));
            erase.cannot(tr("There's nothing here to delete."));
        }
        return {list_button(display, Page::recordings), std::move(name), Button(), std::move(erase),
                record_button()};
    }

    std::optional<Button> choice() override {
        const json& one = chosen();
        if (is_playing(one))
            return Button(tr("Stop"), "", [this](const Press&) { listen("Sound", "play_stop"); });
        Button play(tr("Play"), "", [this](const Press&) {
            if (chosen().is_object()) play_from(0);
        });
        if (!one.is_object()) play.cannot(tr("There are no recordings yet."));
        if (!recording().empty()) play.cannot(tr("Stop the recording first."));
        return play;
    }

    bool turn(const Turn& turn) override {
        changed();
        if (turn.knob == Knob::outer) return list_.turn(turn), true;
        if (turn.knob != Knob::inner) return false;
        if (is_playing(chosen())) play_from(std::max(at_s() + turn.clicks * 5, 0.));
        return true;
    }

private:
    static std::vector<Column> columns() {
        using enum Column::Kind;
        return {{28, left, 130, Colour::text_dim},
                {298, right, 130, Colour::accent},
                {318, left, 60, Colour::text_dim},
                {448, right, 70, Colour::text},
                {468, left, 297, Colour::text_dim}};
    }
    const json& chosen() const { return recordings_.row(list_.chosen()); }
    const Look& sound() const { return display.known.sound; }
    std::string playing() const { return field(sound()["playing"], "file", ""); }
    std::string recording() const { return field(sound()["recording"], "file", ""); }
    bool is_playing(const json& one) const { return one.is_object() && field(one, "file", "") == playing(); }
    double at_s() const { return field(sound()["playing"], "at_s", 0.); }

    // What the radio called it: "20m". Your own name stands in its place.
    static std::string was(const json& one) { return field(one, "was", field(one, "name", "")); }
    static std::string own_name(const json& one) {
        const std::string name = field(one, "name", "");
        return name == was(one) ? "" : name;
    }

    Row row(const json& one) const {
        const double hz = field(one, "hz", 0.), of = field(sound()["playing"], "of_s", 0.);
        Row out{{your_time_and_date(field(one, "time", int64_t(0))), hz > 0 ? tr("{1} MHz", {mhz(hz)}) : "",
                 mode_words(field(one, "mode", "")), length(field(one, "seconds", 0.)),
                 field(one, "name", "")}};
        if (is_playing(one) && of > 0) out.progress = int(std::clamp(at_s() / of, 0., 1.) * 1000);
        return out;
    }
    std::string status(const json& one) const {
        const std::string note = field(one, "note", ""), before = own_name(one).empty() ? "" : was(one);
        return before.empty() || note.empty() ? before + note : tr("{1}. {2}", {before, note});
    }

    void play_from(double seconds) {
        listen("Sound", "play", {{"file", field(chosen(), "file", "")}, {"from_s", seconds}});
    }

    Button record_button() {
        const std::string file = recording();
        if (file.empty())
            return Button(tr("Record"), "", [this](const Press&) {
                listen("Sound", "record", json::object(),
                       [this](const json& answer) { mine_ = field(answer, "file", ""); });
            });
        const auto since = field(sound()["recording"], "since", double(utc_now()));
        return Button(tr("Stop"), length(double(utc_now()) - since), [this, file](const Press&) {
            listen("Sound", "record_stop", {{"file", file}}, [this](const json&) {
                mine_.clear();
                list_.choose(0);  // where it is now
                display.say(tr("Recording saved in Logbook."));
            });
        });
    }

    void open_name() {
        const json& one = chosen();
        if (!one.is_object()) return;
        const std::string at = where(
                              json{{"hz", field(one, "hz")}, {"mode", mode_words(field(one, "mode", ""))}},
                              "mode"),
                          long_ = length(field(one, "seconds", 0.));
        open_name_and_note(
            display, {.service = "Sound",
                      .action = "recording_change",
                      .file = field(one, "file", ""),
                      .name = own_name(one),
                      .note = field(one, "note", ""),
                      .title = tr("Recording, {1}", {your_time_and_date(field(one, "time", int64_t(0)))}),
                      .right = at.empty() ? long_ : tr("{1}, {2}", {at, long_}),
                      .was = was(one)});
    }

    void ask_to_delete() {
        const json& one = chosen();
        if (!one.is_object()) return;
        const std::string name = field(one, "name", "");
        Card card;
        card.look.title = tr("Delete this recording?");
        card.look.lines = {tr("{1}, {2}. You can't bring it back.",
                              {name.empty() ? your_time_and_date(field(one, "time", int64_t(0))) : name,
                               length(field(one, "seconds", 0.))})};
        card.deed = tr("Delete");
        card.then = [this, file = field(one, "file", "")](const Press&) {
            change("Sound", "recording_delete", {{"file", file}});
        };
        display.ask(std::move(card));
    }

    AppFrame frame_;
    List list_;
    Look recordings_{display.services, "Sound", "recordings", [this] { changed(); }};
    Look card_{display.services, "System", "card", [this] { changed(); }};
    std::string mine_;  // the one that was begun here
};
}  // namespace

std::unique_ptr<Screen> make_recordings(Display& display) {
    return std::make_unique<Recordings>(display);
}
}  // namespace ox::logbook
