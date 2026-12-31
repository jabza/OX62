// What OX62 is made from: licences/list.txt says whose each part is, and beside it are the texts.
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "../display.hpp"
#include "../words.hpp"
#include "common/paths.hpp"
#include "settings.hpp"
#include "settings_lists.hpp"

namespace ox {
using enum Column::Kind;

namespace {
struct Part {
    std::string name, licence, file, words;
};

std::string trimmed(const std::string& text) {
    const size_t from = text.find_first_not_of(' ');
    return from == text.npos ? "" : text.substr(from, text.find_last_not_of(' ') + 1 - from);
}

// "LVGL | MIT | LICENSE-LVGL-MIT.txt | Letters, boxes and lists on the screen, by LVGL Kft."
std::vector<Part> parts_in(const std::string& list) {
    std::vector<Part> out;
    std::ifstream file(list);
    for (std::string line; std::getline(file, line);) {
        if (trimmed(line).empty() || line[0] == '#') continue;
        std::istringstream cells(line);
        std::string name, licence, text, words;
        std::getline(cells, name, '|');
        std::getline(cells, licence, '|');
        std::getline(cells, text, '|');
        std::getline(cells, words);
        out.push_back({trimmed(name), trimmed(licence), trimmed(text), trimmed(words)});
    }
    return out;
}

// LICENSE-Share_Tech_Mono-OFL-1.1.txt: a name, and all after the next dash is its licence.
Part part_of(const std::string& file) {
    std::string both = file.substr(8, file.size() - 12);
    std::replace(both.begin(), both.end(), '_', ' ');
    const size_t dash = both.find('-');
    return {both.substr(0, dash), dash == both.npos ? "" : both.substr(dash + 1), file, ""};
}

std::vector<Part> all_parts() {
    const std::string folder = paths::share("licences");
    std::vector<Part> out = parts_in(folder + "/list.txt");
    std::error_code none;
    for (const auto& entry : std::filesystem::directory_iterator(folder, none)) {
        const std::string file = entry.path().filename();
        if (file.starts_with("LICENSE-") && file.ends_with(".txt") &&
            std::ranges::find(out, file, &Part::file) == out.end())
            out.push_back(part_of(file));
    }
    std::ranges::sort(out, {}, [](const Part& part) { return capitals(part.name); });
    return out;
}

// ---- one of them, to read

constexpr int page_lines = 11, line_step = 27;
constexpr size_t longest_file = 200'000;

struct PageLook {
    std::vector<std::string> lines;
    int first = 0, count = 0;
    bool operator==(const PageLook&) const = default;
};

void draw_page(Canvas& c, const PageLook& look) {
    for (size_t i = 0; i < look.lines.size(); ++i)
        c.words(look.lines[i], Role::list, Colour::text, float(c.box.x + 16),
                float(c.box.y + 15 + line_step * int(i)), {Side::left, c.box.w - 44});
    if (look.count <= page_lines) return;
    const int high = std::max(c.box.h * page_lines / look.count, 8);
    c.fill(
        {c.box.x + c.box.w - 9, c.box.y + (c.box.h - high) * look.first / (look.count - page_lines), 4, high},
        Colour::text_dim, 2, theme().one_bit ? 100 : 55);
}

// Licences are written for a page of a fixed width, which isn't ours. So whether a line only goes on with the
// one before: that is a long one, and this one doesn't begin further in.
bool goes_on(const std::string& before, const std::string& line) {
    const auto rule = [](char c) { return c == '-' || c == '=' || c == '*'; };
    const size_t begins = line.find_first_not_of(' ');
    return before.size() >= 50 && begins <= before.find_first_not_of(' ') && !rule(before.back()) &&
           !rule(line[begins]);
}

std::vector<std::string> paragraphs_of(const std::string& name) {
    std::vector<std::string> out;
    std::ifstream file(name);
    size_t read = 0;
    for (std::string line, before; std::getline(file, line) && read < longest_file; before = line) {
        read += line.size() + 1;
        std::replace(line.begin(), line.end(), '\t', ' ');
        std::erase(line, '\r');
        line.erase(line.find_last_not_of(' ') + 1);
        std::string words = line.empty() ? "" : line.substr(line.find_first_not_of(' '));
        // A row of signs across the page, which is wider than ours.
        if (words.size() > 60 && words.find_first_not_of(words[0]) == words.npos) words.resize(60);
        if (!words.empty() && goes_on(before, line))
            out.back() += " " + words;
        else
            out.push_back(words);
    }
    return out;
}

class LicenceText : public Screen {
public:
    LicenceText(Display& d, const Part& part)
        : Screen(d, {"settings", Around::panels}),
          path_(root, path_box, draw_path),
          page_(root, settings_list_box, draw_page) {
        path_.show({.parent = tr("Licences"), .name = part.name, .help = part.licence});
        std::vector<std::string> all;
        if (!part.words.empty()) all = {part.words, ""};
        if (!part.file.empty())
            std::ranges::copy(paragraphs_of(paths::share("licences/" + part.file)), std::back_inserter(all));
        for (const std::string& paragraph : all) {
            const auto lines = lines_of(paragraph, Role::list, settings_list_box.w - 44, 100);
            lines_.insert(lines_.end(), lines.begin(), lines.end());
            if (lines.empty()) lines_.push_back("");
        }
        if (lines_.empty()) lines_.push_back(tr("This text can't be read."));
    }

    void update() override {
        const size_t end = std::min(size_t(first_ + page_lines), lines_.size());
        page_.show({{lines_.begin() + first_, lines_.begin() + long(end)}, first_, int(lines_.size())});
    }

    bool turn(const Turn& turn) override {
        const int by = turn.knob == Knob::inner ? page_lines - 1 : turn.quick ? 6 : 2;
        first_ = std::clamp(first_ + turn.clicks * by, 0, std::max(int(lines_.size()) - page_lines, 0));
        return true;
    }

    Buttons buttons() override {
        Buttons out;
        out[0] = back_button(display);
        return out;
    }

private:
    Drawn<PathLook> path_;
    Drawn<PageLook> page_;
    std::vector<std::string> lines_;
    int first_ = 0;
};

class Licences : public SettingsList {
public:
    Licences(Display& d, const Setting& setting)
        : SettingsList(d, setting, {{28, left, 440, Colour::text}, {772, right, 260}}), parts_(all_parts()) {
        help(tr("What OX62 is made from"));
        list_.empty(tr("The licences aren't on this card."), "");
    }

    void update() override {
        list_.show(int(parts_.size()), [this](int i) {
            return Row{.cells = {parts_[size_t(i)].name, parts_[size_t(i)].licence}};
        });
    }

    std::optional<Button> choice() override {
        if (list_.chosen() < 0) return Button();
        return Button(tr("Open"), "", [this](const Press&) {
            display.open(std::make_unique<LicenceText>(display, parts_[size_t(list_.chosen())]));
        });
    }

private:
    const std::vector<Part> parts_;
};
}  // namespace

void open_licences(Display& display, const Values&, const Setting& setting) {
    display.open(std::make_unique<Licences>(display, setting));
}
}  // namespace ox
