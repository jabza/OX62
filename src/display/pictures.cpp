#include "pictures.hpp"

#include <png.h>
#include <algorithm>
#include <array>
#include <cinttypes>
#include <cmath>
#include <filesystem>

#include "common/log.hpp"
#include "common/paths.hpp"
#include "common/text.hpp"
#include "moment.hpp"
#include "picture_note.hpp"
#include "window.hpp"
#include "words.hpp"

namespace ox {
namespace fs = std::filesystem;
constexpr size_t most = 500;
constexpr uintmax_t least_room = 500'000'000;

static std::string folder() {
    return paths::data("screenshots");
}

// "20261231-001441-14100000.png": when, and what the radio was tuned to. The names sort by time.
static bool read_name(const std::string& file, std::time_t& time, int64_t& hz) {
    std::tm t{};
    int end = 0;
    if (sscanf(file.c_str(), "%4d%2d%2d-%2d%2d%2d-%" SCNd64 ".png%n", &t.tm_year, &t.tm_mon, &t.tm_mday,
               &t.tm_hour, &t.tm_min, &t.tm_sec, &hz, &end) != 7 ||
        end != int(file.size()))
        return false;
    t.tm_year -= 1900;
    t.tm_mon -= 1;
    time = timegm(&t);
    return true;
}

static std::vector<std::string> files() {
    std::vector<std::string> out;
    std::error_code none;
    for (const auto& entry : fs::directory_iterator(folder(), none)) {
        std::time_t time;
        int64_t hz;
        if (read_name(entry.path().filename(), time, hz)) out.push_back(entry.path().filename());
    }
    std::sort(out.rbegin(), out.rend());
    return out;
}

// Two of the same second: the later one is called by the next second that is free.
static std::string free_name(std::time_t time, int64_t hz) {
    for (;; ++time) {
        std::tm t;
        gmtime_r(&time, &t);
        char name[64];
        snprintf(name, sizeof name, "%04d%02d%02d-%02d%02d%02d-%" PRId64 ".png", t.tm_year + 1900,
                 t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec, hz);
        if (!fs::exists(folder() + "/" + name)) return folder() + "/" + name;
    }
}

void Pictures::save(std::vector<uint8_t> picture, int64_t hz, std::function<void(const std::string&)> done) {
    if (to_write_.size() >= 4) return done(tr("Wait a moment. The last ones aren't saved yet."));
    to_write_.push_back({std::move(picture), hz, utc_now(), std::move(done)});
    if (!saving_) write_next();
}

static std::string write_shot(const Pictures::Shot& shot) {
    try {
        fs::create_directories(folder());
        if (fs::space(folder()).available < least_room) return tr("The card is nearly full.");
        save_png(free_name(shot.time, shot.hz), shot.picture);
        const auto all = files();
        for (size_t i = most; i < all.size(); ++i) fs::remove(folder() + "/" + all[i]);
        return "";
    } catch (const std::exception& error) {
        log_warning(std::string("Screenshot: ") + error.what());
        return tr("Couldn't save it. The card may be full.");
    }
}

void Pictures::write_next() {
    if (to_write_.empty()) return;
    if (writing_.joinable()) writing_.join();  // it has already handed over how it went
    saving_ = true;
    writing_ = std::thread([this, shot = std::move(to_write_.front())] {
        loop_.post([this, done = shot.done, why_not = write_shot(shot)] {
            saving_ = false;
            done(why_not);
            if (!saving_) write_next();
        });
    });
    to_write_.pop_front();
}

json Pictures::list() const {
    json out = json::array();
    for (const auto& file : files()) {
        std::time_t time = 0;
        int64_t hz = 0;
        read_name(file, time, hz);
        const PictureNote note = read_note(folder() + "/" + file);
        std::error_code gone;  // since a moment ago
        const uintmax_t bytes = fs::file_size(folder() + "/" + file, gone);
        out.push_back({{"file", file},
                       {"path", folder() + "/" + file},
                       {"time", time},
                       {"hz", hz},
                       {"kind", "screenshot"},
                       {"bytes", gone ? 0 : bytes},
                       {"name", note.name},
                       {"note", note.note}});
    }
    return out;
}

// The name has to be one of ours, so nothing outside the folder can be reached with it.
static std::string path_of(const std::string& file) {
    const auto all = files();
    if (std::find(all.begin(), all.end(), file) == all.end())
        throw Refused(tr("That picture is already gone."));
    return folder() + "/" + file;
}

void Pictures::remove(const std::string& file) {
    std::error_code error;
    if (fs::remove(path_of(file), error); !error) return;
    log_warning("Screenshot: can't delete " + file + ": " + error.message());
    throw Refused(tr("Couldn't delete it."));
}

void Pictures::change(const std::string& file, const std::string& name, const std::string& note) {
    const PictureNote now{plain_text(name, "The name", 31), plain_text(note, "The note", 63)};
    const std::string path = path_of(file);
    try {
        write_note(path, now);
    } catch (const std::exception& error) {
        log_warning(std::string("Screenshot: ") + error.what());
        throw Refused(tr("Couldn't save it. The card may be full."));
    }
}

// ---- reading one

// Every dot of the smaller picture is the mean of those it stands for. In a larger one they're only repeated.
static Pixels fitted(const std::vector<uint8_t>& rgb, int from_w, int from_h, int most_w, int most_h) {
    const double scale = std::min(double(most_w) / from_w, double(most_h) / from_h);
    Pixels out;
    out.w = std::clamp(int(std::lround(from_w * scale)), 1, most_w);
    out.h = std::clamp(int(std::lround(from_h * scale)), 1, most_h);
    out.dots.resize(size_t(out.w * out.h * 4), 255);
    const auto part = [](int i, int of, int whole) {
        const int from = int(int64_t(i) * whole / of), to = int(int64_t(i + 1) * whole / of);
        return std::pair(from, std::max(to, from + 1));
    };
    for (int y = 0; y < out.h; ++y) {
        const auto [top, foot] = part(y, out.h, from_h);
        for (int x = 0; x < out.w; ++x) {
            const auto [left, right] = part(x, out.w, from_w);
            std::array<int64_t, 3> sum{};
            for (int row = top; row < foot; ++row)
                for (int column = left; column < right; ++column)
                    for (size_t k = 0; k < 3; ++k)
                        sum[k] += rgb[(size_t(row) * size_t(from_w) + size_t(column)) * 3 + k];
            for (size_t k = 0; k < 3; ++k)
                out.dots[size_t((y * out.w + x) * 4) + 2 - k] =
                    uint8_t(sum[k] / ((foot - top) * (right - left)));
        }
    }
    return out;
}

// Ink and paper have no grey between them, so what a dot is off by goes to its neighbours: Floyd and
// Steinberg.
static void make_one_bit(Pixels& picture) {
    std::vector<float> light(size_t(picture.w * picture.h));
    const auto at = [&](int x, int y) { return size_t(y * picture.w + x); };
    for (size_t i = 0; i < light.size(); ++i) {
        const uint8_t* dot = &picture.dots[i * 4];
        light[i] = .114f * dot[0] + .587f * dot[1] + .299f * dot[2];
    }
    for (int y = 0; y < picture.h; ++y)
        for (int x = 0; x < picture.w; ++x) {
            const float now = light[at(x, y)];
            const bool white = now > 127;
            const float off = now - (white ? 255 : 0);
            const auto give = [&](int to_x, int to_y, float share) {
                if (to_x >= 0 && to_x < picture.w && to_y < picture.h)
                    light[at(to_x, to_y)] += off * share / 16;
            };
            give(x + 1, y, 7), give(x - 1, y + 1, 3), give(x, y + 1, 5), give(x + 1, y + 1, 1);
            const Rgb with = white ? paper : ink;
            for (const int shift : {0, 8, 16})
                picture.dots[at(x, y) * 4 + size_t(shift / 8)] = uint8_t(with >> shift);
        }
}

static std::shared_ptr<const Pixels> read_picture_file(const std::string& path, int w, int h, bool one_bit) {
    constexpr int64_t most_dots = 20'000'000;  // 60 MB while it's read
    png_image image{};
    image.version = PNG_IMAGE_VERSION;
    if (!png_image_begin_read_from_file(&image, path.c_str())) return nullptr;
    const int from_w = int(image.width), from_h = int(image.height);
    if (from_w < 1 || from_h < 1 || int64_t(from_w) * from_h > most_dots) {
        png_image_free(&image);
        return nullptr;
    }
    image.format = PNG_FORMAT_RGB;
    std::vector<uint8_t> rgb(PNG_IMAGE_SIZE(image));
    const png_color behind{0, 0, 0};  // what is see-through in it
    if (!png_image_finish_read(&image, &behind, rgb.data(), 0, nullptr)) return nullptr;
    auto out = std::make_shared<Pixels>(fitted(rgb, from_w, from_h, w, h));
    if (one_bit) make_one_bit(*out);
    return out;
}

void Pictures::read(Wanted wanted) {
    wanted_.push_back(std::move(wanted));
    if (!busy_) read_next();
}

void Pictures::read_next() {
    while (!wanted_.empty() && wanted_.front().owner.expired()) wanted_.pop_front();
    if (wanted_.empty()) return;
    if (reading_.joinable()) reading_.join();  // it has already handed over what it read
    busy_ = true;
    reading_ = std::thread([this, wanted = std::move(wanted_.front())] {
        std::shared_ptr<const Pixels> picture;
        try {
            picture = read_picture_file(wanted.path, wanted.w, wanted.h, wanted.one_bit);
        } catch (const std::exception& error) {
            log_warning(std::string("Picture: ") + error.what());
        }
        loop_.post([this, wanted, picture] {
            busy_ = false;
            if (!wanted.owner.expired()) wanted.done(picture);
            if (!busy_) read_next();
        });
    });
    wanted_.pop_front();
}
}  // namespace ox
