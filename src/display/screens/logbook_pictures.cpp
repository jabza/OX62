#include <algorithm>

#include "../frame.hpp"
#include "../list.hpp"
#include "../picture_box.hpp"
#include "../words.hpp"
#include "logbook.hpp"
#include "settings_file.hpp"

namespace ox::logbook {
namespace {
// Who has pictures: the screenshots are our own, SSTV's are Digital's, and the weather charts Weather's.
constexpr const char* services[] = {"Display", "Digital", "Weather"};

struct Picture {
    json row;
    const char* service;
};
std::string kind_words(const json& picture) {
    const std::string kind = field(picture, "kind", "");
    return kind == "screenshot" ? tr("Screenshot") : kind;
}

// As big as the screen allows. The five buttons stay, so there's a way out.
class BigPicture : public LogbookScreen {
public:
    BigPicture(Display& d, std::string path)
        : LogbookScreen(d, Around::nothing),
          picture_(d.pictures(), root, {0, 0, 800, 426}, [this] { changed(); }) {
        picture_.show(path);
        path_ = std::move(path);
    }
    void update() override { picture_.show(path_); }
    Buttons buttons() override {
        return {Button(tr("Back"), "", [this](const Press&) { display.back(); }), Button(), Button(),
                Button(), Button()};
    }
    bool press(const Press& press) override {
        if (press.key != Key::knob) return false;
        display.back();
        return true;
    }

private:
    std::string path_;
    PictureBox picture_;
};

constexpr Box list_box{304, app_box().y, app_box().x + app_box().w - 304, app_box().h};

class PicturesPage : public LogbookScreen {
public:
    explicit PicturesPage(Display& d)
        : LogbookScreen(d),
          frame_(root),
          list_(root, columns(), list_box),
          line_(root, {list_box.x - 1, list_box.y, 1, list_box.h},
                [](Canvas& c, const int&) { c.fill(c.box, Colour::list_border); }),
          picture_(d.pictures(), root, {17, 174, 285, list_box.h - 2}, [this] { changed(); }) {
        for (const char* service : services)
            looks_.push_back(std::make_unique<Look>(d.services, service, "pictures", [this] { take(); }));
    }

    void update() override {
        FrameLook look;
        look.title = tr("Logbook");
        look.part = tr("Pictures");
        const int count = int(pictures_.size());
        look.right = card_free(card_);
        look.status_colour = Colour::text;
        const bool none = pictures_.empty();
        list_.show(count, [this](int i) {
            return i < int(pictures_.size()) ? row(pictures_[size_t(i)].row) : Row{};
        });
        list_.hide(none);
        line_.hide(none);
        picture_.hide(none);
        nothing_.empty(tr("No pictures yet."),
                       is_built("web.on") ? tr("Hold GEN for a screenshot, or add one on the web page.")
                                          : tr("Hold GEN for a screenshot."));
        nothing_.hide(!none || !looks_[0]->known());
        nothing_.show(0, {});
        if (!none)
            look.headings = {
                {tr("Your time"), 316}, {tr("Frequency"), 566, Side::right}, {tr("What it is"), 586}};
        if (const Picture* one = chosen()) {
            file_ = field(one->row, "file", "");
            picture_.show(field(one->row, "path", ""));
            const std::string note = field(one->row, "note", ""),
                              was = field(one->row, "name", "").empty() ? "" : kind_words(one->row);
            look.status = was.empty() || note.empty() ? was + note : tr("{1}. {2}", {was, note});
            look.count = tr("{1} of {2}", {thousands(list_.chosen() + 1), thousands(count)});
        }
        frame_.show(std::move(look));
    }

    Buttons buttons() override {
        const Picture* one = chosen();
        const bool named = one && !(field(one->row, "name", "") + field(one->row, "note", "")).empty();
        Button name(named ? tr("Correct") : tr("Add"), tr("Name, note"),
                    [this](const Press&) { open_name(); });
        Button erase(tr("Delete"), "", [this](const Press&) { ask_to_delete(); });
        if (!one) {
            name.cannot(tr("There are no pictures yet."));
            erase.cannot(tr("There's nothing here to delete."));
        }
        return {list_button(display, Page::pictures), std::move(name), Button(), std::move(erase), Button()};
    }
    std::optional<Button> choice() override {
        Button open(tr("Open"), "", [this](const Press&) {
            if (const Picture* one = chosen())
                display.open(std::make_unique<BigPicture>(display, field(one->row, "path", "")));
        });
        if (!chosen()) open.cannot(tr("There are no pictures yet."));
        return open;
    }
    bool turn(const Turn& turn) override {
        if (turn.knob != Knob::outer) return false;
        list_.turn(turn);
        changed();
        return true;
    }

private:
    static std::vector<Column> columns() {
        using enum Column::Kind;
        return {{316, left, 120, Colour::text_dim},
                {566, right, 120, Colour::accent},
                {586, left, 179, Colour::text}};
    }
    const Picture* chosen() const {
        const int i = list_.chosen();
        return i >= 0 && i < int(pictures_.size()) ? &pictures_[size_t(i)] : nullptr;
    }

    // All of them together, the newest first. The chosen one stays the chosen one when another comes.
    void take() {
        pictures_.clear();
        for (size_t i = 0; i < looks_.size(); ++i)
            for (int k = 0; k < looks_[i]->rows(); ++k) pictures_.push_back({looks_[i]->row(k), services[i]});
        std::stable_sort(pictures_.begin(), pictures_.end(), [](const Picture& a, const Picture& b) {
            return field(a.row, "time", int64_t(0)) > field(b.row, "time", int64_t(0));
        });
        for (int i = 0; i < int(pictures_.size()); ++i)
            if (!file_.empty() && field(pictures_[size_t(i)].row, "file", "") == file_) list_.choose(i);
        changed();
    }

    Row row(const json& one) const {
        const double hz = field(one, "hz", 0.);
        const std::string name = field(one, "name", "");
        return {{your_time_and_date(field(one, "time", int64_t(0))), hz > 0 ? tr("{1} MHz", {mhz(hz)}) : "",
                 name.empty() ? kind_words(one) : name}};
    }

    void open_name() {
        const Picture* one = chosen();
        if (!one) return;
        const double hz = field(one->row, "hz", 0.);
        const std::string kind = kind_words(one->row);
        open_name_and_note(
            display, {.service = one->service,
                      .action = "picture_change",
                      .file = field(one->row, "file", ""),
                      .name = field(one->row, "name", ""),
                      .note = field(one->row, "note", ""),
                      .title = tr("Picture, {1}", {your_time_and_date(field(one->row, "time", int64_t(0)))}),
                      .right = hz > 0 ? tr("{1} MHz", {mhz(hz)}) : "",
                      .was = kind});
    }
    void ask_to_delete() {
        const Picture* one = chosen();
        if (!one) return;
        const std::string name = field(one->row, "name", "");
        Card card;
        card.look.title = tr("Delete this picture?");
        card.look.lines = {tr("{1}, {2}. You can't bring it back.",
                              {name.empty() ? kind_words(one->row) : name,
                               your_time_and_date(field(one->row, "time", int64_t(0)))})};
        card.deed = tr("Delete");
        card.then = [this, service = one->service, file = field(one->row, "file", "")](const Press&) {
            change(service, "picture_delete", {{"file", file}});
        };
        display.ask(std::move(card));
    }

    AppFrame frame_;
    List list_, nothing_{root, {}, app_box()};
    Drawn<int> line_;
    PictureBox picture_;
    Look card_{display.services, "System", "card", [this] { changed(); }};
    std::vector<std::unique_ptr<Look>> looks_;
    std::vector<Picture> pictures_;
    std::string file_;  // of the chosen one
};
}  // namespace

std::unique_ptr<Screen> make_pictures(Display& display) {
    return std::make_unique<PicturesPage>(display);
}
}  // namespace ox::logbook
