#include <algorithm>
#include <cmath>
#include <utility>

#include "../display.hpp"
#include "../frame.hpp"
#include "../list.hpp"
#include "../moment.hpp"
#include "../words.hpp"
#include "common/bands.hpp"
#include "keyboard.hpp"
#include "number_pad.hpp"
#include "save_memory.hpp"
#include "screens.hpp"

namespace ox {
namespace {
// "20m, voice"
std::string part_words(const std::string& band, int64_t hz, int region) {
    const Part* part = part_at(hz, region);
    if (band.empty() || !part) return band;
    const char* use = part->use == Use::cw        ? "Morse"
                      : part->use == Use::digital ? "digital"
                      : part->use == Use::phone   ? "voice"
                      : part->use == Use::beacon  ? "beacons"
                                                  : nullptr;
    return use ? tr("{1}, {2}", {band, tr(use)}) : band;
}

// The one chosen last, until the radio is switched off.
int64_t last_id = 0;

class Memories : public Screen {
public:
    explicit Memories(Display& d)
        : Screen(d, {"memories"}), frame_(root), list_(root, columns(), app_box()) {}

    void update() override {
        const bool known = memories_.known();
        const int count = int(rows_.size()), here = tuned_here();
        if (known && !opened_) {
            opened_ = true;
            list_.choose(here >= 0 ? here : std::max(place_of(last_id), 0));
        } else if (saved_hz_ && here >= 0 && std::abs(rows_[size_t(here)].hz - saved_hz_) <= 10) {
            saved_hz_ = 0;  // it's in the list, whether it's new or was there already
            list_.choose(here);
        }
        if (known)
            list_.empty(tr("No memories yet."), tr("Memory, Save keeps the frequency you're on."));
        else
            list_.empty(tr("Starting Memories..."), "");
        list_.show(count, [this, here](int i) {
            const Memory& one = rows_[size_t(i)];
            return Row{.cells = {one.name, mhz(double(one.hz)), tr("MHz"), mode_words(one.mode)},
                       .near = i == here,
                       .key = std::to_string(one.id)};
        });
        if (const Memory* one = chosen()) {
            last_id = one->id;
            ask_who_is_at(one->hz);
        }

        FrameLook look;
        look.title = tr("Memories");
        if (known) look.right = tr("{1} saved", {std::to_string(count)});
        look.status = moving_ ? tr("Turn the outer ring to move it, or press Rename.") : who_is_there();
        look.status_colour = Colour::text;
        if (count) look.count = tr("{1} of {2}", {std::to_string(list_.chosen() + 1), std::to_string(count)});
        frame_.show(std::move(look));
    }

    Buttons buttons() override {
        const auto go = [this](const Press&) { go_to_frequency(display); };
        const auto rename_it = [this](const Press&) { rename(); };
        const auto edit = [this](const Press&) { moving_ ? put_here() : pick_up(); };
        const auto remove = [this](const Press&) { ask_to_delete(); };
        const auto save = [this](const Press&) {
            saved_hz_ = display.known.radio.get("hz", int64_t(0));
            save_memory(display);
        };
        // The one in the middle is what's chosen.
        Buttons out{moving_ ? Button(tr("Rename"), "", rename_it) : Button(tr("Go to"), tr("Frequency"), go),
                    moving_ ? Button(tr("Edit"), true, edit) : Button(tr("Edit"), tr("Rename, move"), edit),
                    {},
                    Button(tr("Delete"), "", remove),
                    Button(tr("Memory"), tr("Save"), save)};
        if (rows_.empty())
            for (const size_t i : {1, 3}) out[i].cannot(tr("No memories yet."));
        else if (moving_)
            for (const size_t i : {3, 4}) out[i].cannot(tr("Press Put here first."));
        return out;
    }

    std::optional<Button> choice() override {
        if (moving_) return Button(tr("Put here"), "", [this](const Press&) { put_here(); });
        const Memory* one = chosen();
        if (!one) return Button(tr("Listen to"), "", {}).cannot(tr("No memories yet."));
        return Button(tr("Listen to"), tr("{1} MHz", {mhz(double(one->hz))}),
                      [this, hz = one->hz, mode = one->mode](const Press&) {
                          listen("Radio", "tune", {{"hz", hz}, {"mode", mode}});
                      });
    }

    bool turn(const Turn& turn) override {
        if (turn.knob != Knob::outer) return false;
        saved_hz_ = 0;
        if (!moving_) return list_.turn(turn);
        const int to = std::clamp(place_ + turn.clicks, 0, int(rows_.size()) - 1);
        if (to == place_) return true;
        place_ = to;
        carry();
        list_.choose(place_);
        change("Settings", "memory_move", {{"id", carried_}, {"to", place_ + 1}});
        return true;
    }

private:
    struct Memory {
        int64_t id = 0, hz = 0;
        std::string mode, name;
    };

    static std::vector<Column> columns() {
        using enum Column::Kind;
        return {{28, left, 320, Colour::text},
                {407, point, 120, Colour::accent},
                {487, left, 40, Colour::text_dim},
                {548, left, 80, Colour::text_dim}};
    }

    static constexpr int longest_name = 31;  // letters

    void take() {
        rows_.clear();
        for (int i = 0; i < memories_.rows(); ++i) {
            const json& one = memories_.row(i);
            rows_.push_back({field(one, "id", int64_t(0)), field(one, "hz", int64_t(0)),
                             field(one, "mode", ""), field(one, "name", "")});
        }
        // Somebody else can have deleted or moved one. When it's the chosen one that has gone, the next one
        // is.
        if (moving_)
            carry();
        else if (const int still = place_of(last_id); opened_ && still >= 0)
            list_.choose(still);
        changed();
    }

    const Memory* chosen() const {
        const int i = list_.chosen();
        return i >= 0 && i < int(rows_.size()) ? &rows_[size_t(i)] : nullptr;
    }
    int place_of(int64_t id) const {
        for (size_t i = 0; i < rows_.size(); ++i)
            if (rows_[i].id == id) return int(i);
        return -1;
    }
    // The one the radio is on: the same mode, within 10 Hz.
    int tuned_here() const {
        const auto hz = display.known.radio.get("hz", int64_t(-100));
        const std::string mode = display.known.radio.get("mode", "");
        for (size_t i = 0; i < rows_.size(); ++i)
            if (std::abs(rows_[i].hz - hz) <= 10 && rows_[i].mode == mode) return int(i);
        return -1;
    }

    // Everybody the station lists know, but not the memories themselves.
    static json stations() {
        return {"local", "broadcast", "volmet", "utility", "special", "aircraft", "activity"};
    }
    void ask_who_is_at(int64_t hz) {
        const std::time_t minute = utc_now() / 60;
        if (hz == asked_hz_ && minute == asked_minute_) return;
        const bool same = hz == std::exchange(asked_hz_, hz);
        asked_minute_ = minute;
        same ? name_.again() : name_.ask({{"hz", hz}, {"kinds", stations()}});
    }
    std::string who_is_there() const {
        const Memory* one = chosen();
        if (!one || one->hz != named_hz_) return "";
        const std::string name = name_.get("name", "");
        if (name_.get("kind", "band") != "band") return tr("{1} is on air here now.", {name});
        return part_words(name, one->hz, display.known.region());
    }

    // ---- moving one: it's in its new place at once, and Settings hears of it meanwhile

    void pick_up() {
        const Memory* one = chosen();
        if (!one) return;
        carried_ = one->id;
        place_ = list_.chosen();
        moving_ = true;
    }
    void put_here() { moving_ = false; }
    void carry() {
        const int from = place_of(carried_);
        if (from < 0 || place_ >= int(rows_.size())) return put_here();  // somebody else deleted it
        const auto begin = rows_.begin();
        if (from < place_)
            std::rotate(begin + from, begin + from + 1, begin + place_ + 1);
        else
            std::rotate(begin + place_, begin + from, begin + from + 1);
    }

    void rename() {
        const Memory* one = chosen();
        if (!one) return;
        TextWish wish;
        wish.title = tr("Name for {1} MHz {2}", {mhz(double(one->hz)), mode_words(one->mode)});
        wish.help = tr("Up to {1} letters", {std::to_string(longest_name)});
        wish.text = one->name;
        wish.least = 0;  // without a name it gets the one it would have had by itself
        wish.most = longest_name;
        wish.button = tr("Save");
        wish.done = [this, id = one->id](const std::string& name, const Press&) {
            change("Settings", "memory_change", {{"id", id}, {"name", name}});
        };
        ask_text(display, std::move(wish));
    }

    void ask_to_delete() {
        const Memory* one = chosen();
        if (!one) return;
        Card card;
        card.look.title = tr("Delete {1}?", {one->name});
        card.look.lines = {
            tr("{1} MHz {2}. You can't bring it back.", {mhz(double(one->hz)), mode_words(one->mode)})};
        card.deed = tr("Delete");
        card.then = [this, id = one->id](const Press&) { change("Settings", "memory_delete", {{"id", id}}); };
        display.ask(std::move(card));
    }

    AppFrame frame_;
    List list_;
    Look memories_{display.services, "Settings", "memories", [this] { take(); }};
    Look name_{display.services,
               "Stations",
               "name",
               [this] {
                   named_hz_ = asked_hz_;
                   changed();
               },
               {{"hz", 0}}};
    int64_t asked_hz_ = 0, named_hz_ = -1;  // whom name_ is asked for, and who it speaks of
    std::time_t asked_minute_ = 0;
    std::vector<Memory> rows_;
    bool opened_ = false, moving_ = false;
    int64_t saved_hz_ = 0;  // where it was saved just now, until the list has it
    int64_t carried_ = 0;   // the one being moved, and its place now
    int place_ = 0;
};
}  // namespace

std::unique_ptr<Screen> make_memories(Display& display, const std::string&) {
    return std::make_unique<Memories>(display);
}
}  // namespace ox
