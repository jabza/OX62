#include "../moment.hpp"
#include "../words.hpp"
#include "logbook_entries.hpp"

namespace ox::logbook {
namespace {
constexpr struct {
    int hours;  // 0 for all of them
    const char *button, *nothing;
} times[] = {{1, "1 hour", "Nothing heard in the last hour."},
             {24, "24 hours", "Nothing heard in the last 24 hours."},
             {7 * 24, "7 days", "Nothing heard in the last 7 days."},
             {0, "All", "Nothing heard yet."}};

class Heard : public Entries {
public:
    explicit Heard(Display& d)
        : Entries(d, Page::heard, {"Heard", "heard", "heard_map", "heard_show", "heard_zoom"}, columns()) {}

    Buttons buttons() override {
        Buttons out{list_button(display, Page::heard), view_button(), Button(), Button(), Button()};
        if (on_map()) {
            out[3] = Button(tr("Time"), tr(times[time()].button), [this](const Press&) {
                remember(display, "heard_time", times[(time() + 1) % std::size(times)].hours);
            });
            out[4] = zoom_button();
            return out;
        }
        out[3] = Button(tr("Delete"), "", [this](const Press&) { ask_to_delete(); });
        if (!chosen().is_object()) out[3].cannot(tr("There's nothing here to delete."));
        out[4] = Button(tr("New"), "", [this](const Press&) { open_new_heard(display); });
        return out;
    }
    std::optional<Button> choice() override {
        Button open(tr("Open"), "", [this](const Press&) {
            if (chosen().is_object()) open_heard(display, chosen());
        });
        if (!chosen().is_object()) open.cannot(tr("There are no stations here yet."));
        return open;
    }

private:
    static std::vector<Column> columns() {
        using enum Column::Kind;
        return {{28, left, 126, Colour::text_dim},  {158, left, 122, Colour::text},
                {287, left, 47, Colour::accent},    {341, left, 66, Colour::text_dim},
                {484, right, 70, Colour::text},     {494, flag},
                {520, left, 145, Colour::text_dim}, {765, right, 90, Colour::text}};
    }

    void fill(FrameLook& look) const override {
        look.right =
            tr(total() == 1 ? "{1} station, {2}" : "{1} stations, {2}", {thousands(total()), clock_now()});
        look.headings = {{tr("UTC"), 28},
                         {tr("Station"), 158},
                         {tr("Band"), 287},
                         {tr("Mode"), 341},
                         {tr("Signal"), 484, Side::right},
                         {tr("Country"), 494},
                         {tr("Distance"), 765, Side::right}};
    }

    static bool yours(const json& one) { return field(one, "source", "") == "you"; }

    static std::string signal(const json& one) {
        const std::string own = field(one, "signal", "");
        return own.empty() ? field(one, "strength", "") : own;
    }

    Row row(const json& one) const override {
        const auto last = field(one, "last", int64_t(0));
        const std::string band = field(one, "band", "");
        const bool today = last / 86400 == utc_now() / 86400;
        Row out{{today ? clock_words(last) : time_and_date(last), field(one, "call", ""), band,
                 field(one, "mode", ""), signal(one), flag_of(one), field(one, "country", ""),
                 field(one, "km").is_number()
                     ? distance(field(one, "km", 0.),
                                display.services.setting("system.units", "metric") == "imperial")
                     : ""}};
        if (band.empty()) {  // a broadcast station has a long name and no band
            out.columns = columns();
            out.columns[1].width = out.columns[3].x - 10 - out.columns[1].x;
        }
        return out;
    }

    // "JA0CALL, PM95, Japan. 14.074 MHz FT8, heard 6 times since 13:02 UTC."
    std::string status(const json& one) const override {
        const std::string at = where(one, "mode"), call = field(one, "call", "");
        if (yours(one))
            return tr("{1}. {2}. Added by you.", {call, at.empty() ? field(one, "country", "") : at});
        std::string who = call;
        for (const char* key : {"grid", "country"})
            if (const std::string more = field(one, key, ""); !more.empty()) who += ", " + more;
        const int count = field(one, "times", 1);
        if (count <= 1) return tr("{1}. {2}.", {who, at});
        const auto first = field(one, "first", int64_t(0));
        const bool lately = utc_now() - first < 86400;  // the time alone says which day
        return tr("{1}. {2}, heard {3} times since {4} UTC.",
                  {who, at, thousands(count), lately ? clock_words(first) : time_and_date(first)});
    }
    Second second(const json& one) const override {
        const std::string name = field(one, "name", ""), note = field(one, "note", "");
        return {name.empty() || note.empty() ? name + note : tr("{1}. {2}", {name, note})};
    }

    Nothing nothing() const override {
        return {tr("Nothing heard yet."),
                new_adds(tr("New adds one, and Digital modes adds what it reads."))};
    }
    Nothing nothing_on_the_map() const override {
        const auto& now = times[time()];
        return {tr(now.nothing), now.hours ? tr("Time shows more.") : ""};
    }

    size_t time() const {
        const json& kept = remembered("heard_time");
        for (size_t i = 0; i < std::size(times); ++i)
            if (kept == times[i].hours) return i;
        return 1;
    }
    int64_t since() const override {
        const int hours = times[time()].hours;
        return hours ? utc_now() / 60 * 60 - hours * 3600 : 0;
    }

    bool filled(const json& one) const override {
        return field(one, "contacted", false);
    }  // on that band and mode
    BesideLook beside(const json& one) const override {
        BesideLook out;
        const auto line = [&](const std::string& text, Colour with) {
            if (!text.empty()) out.lines.push_back({text, with});
        };
        const std::string at = where(one, "mode"), strong = signal(one);
        line(field(one, "call", ""), Colour::text_value);
        line(place_words(one), Colour::text);
        line(far_away(one), Colour::text);
        line(at.empty() || strong.empty() ? at + strong : tr("{1}, {2}", {at, strong}), Colour::accent);
        const auto last = field(one, "last", int64_t(0));
        const bool today = last / 86400 == utc_now() / 86400;
        const std::string when = today ? clock_words(last) : time_and_date(last);
        const int count = field(one, "times", 1);
        line(
            count > 1 ? tr("Last at {1} UTC, {2} times", {when, thousands(count)}) : tr("At {1} UTC", {when}),
            Colour::text_dim);
        if (yours(one)) line(tr("Added by you"), Colour::text_dim);
        out.filled = tr("Contacted");
        out.ring = tr("Heard");
        return out;
    }

    void ask_to_delete() {
        const json& one = chosen();
        const auto id = field(one, "id", int64_t(0));
        if (!one.is_object()) return;
        const int count = field(one, "times", 1);
        const std::string at = where(one, "mode");
        Card card;
        card.look.title = tr("Delete {1} from Heard?", {field(one, "call", "")});
        if (yours(one)) {
            const std::string when = in_full(field(one, "last", int64_t(0)));
            card.look.lines = {(at.empty() ? when : when + ", " + at) + ".", tr("You can't bring it back.")};
        } else {
            card.look.lines = {count > 1 ? tr("{1}, heard {2} times.", {at, thousands(count)}) : at + ".",
                               tr("It comes back if it's heard again.")};
        }
        card.deed = tr("Delete");
        card.then = [this, id](const Press&) { change("Logbook", "heard_delete", {{"id", id}}); };
        display.ask(std::move(card));
    }
};
}  // namespace

std::unique_ptr<Screen> make_heard(Display& display) {
    return std::make_unique<Heard>(display);
}
}  // namespace ox::logbook
