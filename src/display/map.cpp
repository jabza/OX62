#include "map.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <numbers>

#include "coast.hpp"

namespace ox {
using enum Colour;
constexpr double rad = std::numbers::pi / 180;

struct Point {
    double x, y;
};
// Where a place is on the map. The world has straight degrees. Zoomed in it's the azimuthal equidistant map
// around you, https://en.wikipedia.org/wiki/Azimuthal_equidistant_projection.
class Places {
public:
    Places(double middle_lon, int zoom_km, const Position& you, Box box)
        : box_(box),
          middle_lon_(middle_lon),
          scale_(zoom_km ? 6371. / zoom_km * box.w / 2 : 0),
          you_lon_(you.lon * rad),
          sin_(std::sin(you.lat * rad)),
          cos_(std::cos(you.lat * rad)) {}

    Point operator()(const Position& p) const {
        if (scale_ == 0) {
            const double across = std::fmod(p.lon - middle_lon_ + 540, 360) / 360;
            return {box_.x + across * (box_.w - 1), box_.y + (.5 - p.lat / 180) * (box_.h - 1)};
        }
        const double lat = p.lat * rad, lon = p.lon * rad - you_lon_;
        const double up = std::sin(lat), out = std::cos(lat), ahead = out * std::cos(lon);
        const double angle = std::acos(std::clamp(sin_ * up + cos_ * ahead, -1., 1.));
        const double longer = angle < 1e-6 ? 1 : angle / std::sin(std::min(angle, 3.1415));
        return {box_.x + box_.w / 2. + scale_ * longer * out * std::sin(lon),
                box_.y + box_.h / 2. - scale_ * longer * (cos_ * up - sin_ * ahead)};
    }
    // The other way round: what is at this dot.
    Position at(double x, double y) const {
        if (scale_ == 0)
            return {(.5 - (y - box_.y) / (box_.h - 1)) * 180,
                    (x - box_.x) / (box_.w - 1) * 360 - 180 + middle_lon_};
        const double right = (x - box_.x - box_.w / 2.) / scale_, up = (box_.y + box_.h / 2. - y) / scale_;
        const double angle = std::hypot(right, up);
        if (angle < 1e-6) return {std::asin(sin_) / rad, you_lon_ / rad};
        const double far = std::sin(angle), near = std::cos(angle);
        return {std::asin(std::clamp(near * sin_ + up * far * cos_ / angle, -1., 1.)) / rad,
                (you_lon_ + std::atan2(right * far, angle * cos_ * near - up * sin_ * far)) / rad};
    }
    bool zoomed() const { return scale_ != 0; }
    // Whether a line between them belongs on the map: it doesn't go round the back of the world, or lie so
    // far outside that it could come back in on the other side.
    bool joined(Point a, Point b) const {
        if (!zoomed()) return std::abs(a.x - b.x) < box_.w / 2.;
        const auto near = [&](Point p) {
            return std::hypot(p.x - box_.x - box_.w / 2., p.y - box_.y - box_.h / 2.) < box_.w * .8;
        };
        return near(a) && near(b);
    }

private:
    Box box_;
    double middle_lon_, scale_, you_lon_, sin_, cos_;
};

// Where the sun is overhead. Good to half a degree, which is a quarter of a dot.
static Position sun_at(std::time_t time) {
    const double days = double(time) / 86400 - 10957.5;  // since noon on 1 January 2000
    const double mean = (357.529 + .98560028 * days) * rad;
    const double around =
        (280.459 + .98564736 * days + 1.915 * std::sin(mean) + .02 * std::sin(2 * mean)) * rad;
    const double tilt = 23.439 * rad;
    const double right = std::atan2(std::cos(tilt) * std::sin(around), std::cos(around)) / rad;
    const double turned = 280.46062 + 360.98564737 * days;
    return {std::asin(std::sin(tilt) * std::sin(around)) / rad, std::remainder(right - turned, 360)};
}

// Four bytes a dot, blue first. LVGL copies the last one too, and the graphics chip takes it as how solid
// the dot is.
class Drawing {
public:
    Drawing(int w, int h, Rgb all) : w_(w), h_(h), dots(size_t(w * h * 4), 255) {
        for (size_t i = 0; i < dots.size(); ++i)
            if (i % 4 < 3) dots[i] = uint8_t(all >> i % 4 * 8);
    }
    void mix(int x, int y, Rgb with, double how_much) {
        if (x < 0 || x >= w_ || y < 0 || y >= h_ || with == none) return;
        auto* dot = &dots[size_t((y * w_ + x) * 4)];
        for (const int shift : {0, 8, 16}) {
            const double now = dot[shift / 8];
            dot[shift / 8] = uint8_t(std::lround(now + (double(with >> shift & 255) - now) * how_much));
        }
    }
    void line(Point a, Point b, Rgb with) {
        const bool steep = std::abs(b.y - a.y) > std::abs(b.x - a.x);
        if (steep) std::swap(a.x, a.y), std::swap(b.x, b.y);
        if (a.x > b.x) std::swap(a, b);
        const double slope = b.x > a.x ? (b.y - a.y) / (b.x - a.x) : 0;
        for (int x = int(std::lround(a.x)); x <= int(std::lround(b.x)); ++x) {
            const double y = a.y + (std::clamp(double(x), a.x, b.x) - a.x) * slope, under = std::floor(y);
            for (const int next : {0, 1}) {
                const double part = next ? y - under : 1 - (y - under);
                steep ? mix(int(under) + next, x, with, part) : mix(x, int(under) + next, with, part);
            }
        }
    }

private:
    const int w_, h_;

public:
    std::vector<uint8_t> dots;
};

struct Map::Ground::Kept {
    const void* theme = nullptr;  // the one it was made for
    std::vector<uint8_t> dots;
};

// How high the sun stands changes slowly over the map, so it's worked out at every eighth dot and evenly
// between.
static void draw_day(Drawing& out, const Places& place, std::time_t time, int w, int h) {
    constexpr int step = 8;
    const Position sun = sun_at(time);
    const bool one_bit = theme().one_bit;
    const int across = w / step + 2, down = h / step + 2;
    std::vector<double> high(size_t(across * down));
    for (int j = 0; j < down; ++j)
        for (int i = 0; i < across; ++i) {
            const Position p = place.at(i * step, j * step);
            high[size_t(j * across + i)] =
                std::sin(p.lat * rad) * std::sin(sun.lat * rad) +
                std::cos(p.lat * rad) * std::cos(sun.lat * rad) * std::cos((p.lon - sun.lon) * rad);
        }
    for (int y = 0; y < h; ++y) {
        const double* const row_above = &high[size_t(y / step * across)];
        const double* const row_below = row_above + across;
        const double lower = double(y % step) / step;
        for (int x = 0; x < w; ++x) {
            const int i = x / step;
            const double right = double(x % step) / step;
            const double above = row_above[i] + (row_above[i + 1] - row_above[i]) * right,
                         below = row_below[i] + (row_below[i + 1] - row_below[i]) * right;
            const double up = above + (below - above) * lower;
            // From one dot to the next, so that the edge is one dot wide at every zoom.
            const double change =
                std::hypot(row_above[i + 1] - row_above[i], row_below[i] - row_above[i]) / step;
            if (!one_bit)
                out.mix(x, y, colour(row), std::clamp(up / std::max(change, 1e-6) + .5, 0., 1.));
            else if (up < 0 && ((x % 4 == 0 && y % 4 == 0) || (x % 4 == 2 && y % 4 == 2)))
                out.mix(x, y, ink, 1);
        }
    }
}

static void draw_grid(Drawing& out, int w, int h) {
    for (int lon = -120; lon < 180; lon += 60) {
        const int x = int(double(lon + 180) / 360 * (w - 1));
        out.line({double(x), 0}, {double(x), double(h - 1)}, colour(grid));
    }
    for (int lat = -60; lat <= 60; lat += 30) {
        const int y = int((.5 - lat / 180.) * (h - 1));
        out.line({0, double(y)}, {double(w - 1), double(y)}, colour(grid));
    }
}

// Every ten degrees. They are bent when it's zoomed in.
static void draw_near_grid(Drawing& out, const Places& place) {
    const auto line = [&](Position from, Position to) {
        const Point a = place(from), b = place(to);
        if (place.joined(a, b)) out.line(a, b, colour(grid));
    };
    for (double lon = -180; lon < 180; lon += 10)
        for (double lat = -80; lat < 80; lat += 4) line({lat, lon}, {lat + 4, lon});
    for (double lat = -80; lat <= 80; lat += 10)
        for (double lon = -180; lon < 180; lon += 4) line({lat, lon}, {lat, lon + 4});
}

static void draw_coast(Drawing& out, const Places& place, const int16_t (*points)[2], const uint16_t* rings,
                       int count, int parts) {
    const auto at = [&](int i) {
        return Position{double(points[i][1]) / parts, double(points[i][0]) / parts};
    };
    for (int ring = 0; ring < count; ++ring) {
        const int first = rings[ring], end = rings[ring + 1];
        for (int i = first; i < end; ++i) {
            const Position from = at(i), to = at(i + 1 < end ? i + 1 : first);
            // Land is cut along the date line, and there's no coast there.
            if (std::abs(from.lon) == 180 && std::abs(to.lon) == 180) continue;
            const Point a = place(from), b = place(to);
            if (place.joined(a, b)) out.line(a, b, colour(text_dim));
        }
    }
}

std::vector<uint8_t> Map::picture_of(const Ground& ground, int w, int h) {
    Drawing out(w, h, colour(panel));
    const bool lines = !theme().one_bit;
    const Places place(ground.middle_lon, ground.zoom_km, ground.you, {0, 0, w, h});
    if (ground.minute >= 0) draw_day(out, place, ground.minute * 60, w, h);
    if (place.zoomed()) {
        if (lines) draw_near_grid(out, place);
        draw_coast(out, place, coast_near, coast_near_rings, coast_near_ring_count, 100);
    } else {
        if (lines) draw_grid(out, w, h);
        draw_coast(out, place, coast, coast_rings, coast_ring_count, 10);
    }
    return std::move(out.dots);
}

void Map::draw_ground(Canvas& c, const Ground& ground) {
    if (!ground.kept) return;
    if (ground.kept->theme != &theme()) {
        ground.kept->dots = picture_of(ground, c.box.w, c.box.h);
        ground.kept->theme = &theme();
    }
    lv_image_dsc_t picture{};
    picture.header.magic = LV_IMAGE_HEADER_MAGIC;
    picture.header.cf = LV_COLOR_FORMAT_XRGB8888;
    picture.header.w = uint16_t(c.box.w);
    picture.header.h = uint16_t(c.box.h);
    picture.header.stride = uint16_t(c.box.w * 4);
    picture.data_size = uint32_t(ground.kept->dots.size());
    picture.data = ground.kept->dots.data();
    c.picture(picture, c.box.x, c.box.y);
}

// Four dots on, three off, all along the way: walked is how far it has come.
static void add_dashes(Point from, Point to, double& walked, const auto& add_line) {
    const double length = std::hypot(to.x - from.x, to.y - from.y);
    const auto at = [&](double way) {
        return Point{from.x + (to.x - from.x) * way / length, from.y + (to.y - from.y) * way / length};
    };
    for (double done = 0; done < length;) {
        const double now = std::fmod(walked, 7);
        const double step = std::clamp((now < 4 ? 4 : 7) - now, .01, std::max(length - done, .01));
        if (now < 4) add_line(at(done), at(std::min(done + step, length)), text_head);
        done += step;
        walked += step;
    }
}

static void add_path(const Position& from, const Position& to, const Places& place, bool dashed,
                     const auto& add_line) {
    using Vector = std::array<double, 3>;
    const auto vector = [](const Position& p) {
        return Vector{std::cos(p.lat * rad) * std::cos(p.lon * rad),
                      std::cos(p.lat * rad) * std::sin(p.lon * rad), std::sin(p.lat * rad)};
    };
    const Vector a = vector(from), b = vector(to);
    const double angle = std::acos(std::clamp(a[0] * b[0] + a[1] * b[1] + a[2] * b[2], -1., 1.));
    if (angle < .01 || angle > 3.13) return;
    constexpr int pieces = 48;
    Point last{};
    double walked = 0;
    for (int i = 0; i <= pieces; ++i) {
        const double f = double(i) / pieces;
        Vector v;
        for (size_t k = 0; k < 3; ++k)
            v[k] = (std::sin((1 - f) * angle) * a[k] + std::sin(f * angle) * b[k]) / std::sin(angle);
        const Point p = place({std::asin(std::clamp(v[2], -1., 1.)) / rad, std::atan2(v[1], v[0]) / rad});
        if (i && place.joined(last, p)) {
            if (dashed)
                add_dashes(last, p, walked, add_line);
            else
                add_line(last, p, accent);
        }
        last = p;
    }
}

// Placed, and in the order in which they're drawn. That never depends on the order of the marks, so how a
// part of the map looks is only a matter of what lies there.
std::vector<Map::Thing> Map::things_of(const MapLook& look, Box box) {
    const Places place(look.middle_lon, look.zoom_km, look.you.value_or(Position{}), box);
    std::vector<Thing> out;
    out.reserve(look.marks.size() + 60);
    const auto add = [&](bool over, Thing::Kind kind, Point at, Colour with) {
        if (at.x > box.x - 5 && at.x < box.x + box.w + 5 && at.y > box.y - 5 && at.y < box.y + box.h + 5)
            out.push_back({over, kind, float(at.x), float(at.y), 0, 0, with, look.many});
    };
    // The more certain ones lie over the others.
    const auto kind_of = [](const MapLook::Mark& mark) {
        return mark.square ? Thing::roughly : mark.filled ? Thing::full : Thing::ring;
    };
    for (const auto& mark : look.marks) add(false, kind_of(mark), place(mark.at), mark.colour);
    if (look.sun && !look.zoom_km) add(false, Thing::sun, place(sun_at(look.time / 60 * 60)), warn);
    if (look.you) add(false, Thing::you, place(*look.you), text_value);
    if (look.chosen >= 0 && look.chosen < std::ssize(look.marks)) {
        const auto& mark = look.marks[size_t(look.chosen)];
        const Point at = place(mark.at);
        if (look.path && look.you)
            add_path(*look.you, mark.at, place, look.dashed, [&](Point a, Point b, Colour with) {
                out.push_back(
                    {false, Thing::line, float(a.x), float(a.y), float(b.x), float(b.y), with, look.many});
            });
        if (look.many) add(true, kind_of(mark), at, text_value);
        add(true, Thing::frame, at, sel_border);
        if (!look.chosen_name.empty()) {
            // On the other side when there's no room for the name at the right.
            const int x = int(at.x), w = width_of(look.chosen_name, Role::note) + 8;
            const int left = x + 11 + w <= box.x + box.w ? x + 11 : x - 11 - w;
            out.push_back({true, Thing::name, float(left), float(int(at.y)), float(left + w), 0, text_value,
                           look.many, look.chosen_name});
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

Box Map::Thing::box() const {
    if (kind == name) return {int(x), int(y) - 8, int(x2 - x), 16};
    if (kind != line) return {int(x) - 9, int(y) - 9, 20, 20};
    const int left = int(std::min(x, x2)) - 2, top = int(std::min(y, y2)) - 2;
    return {left, top, int(std::max(x, x2)) + 4 - left, int(std::max(y, y2)) + 4 - top};
}

void Map::draw_things(Canvas& c, const std::vector<Thing>& things) {
    for (const Thing& t : things) {
        if (!c.seen(t.box())) continue;
        const float x = t.x + .5f, y = t.y + .5f, radius = t.many ? 3 : 4;
        const int left = int(t.x), middle = int(t.y);
        switch (t.kind) {
            case Thing::line:
                c.line(t.x, t.y, t.x2, t.y2, t.colour, 2);
                break;
            case Thing::sun:
                c.ring(x, y, 7, 2, t.colour);
                break;
            case Thing::roughly:
                c.fill({left - 3, middle - 3, 7, 7}, panel);
                c.fill({left - 2, middle - 2, 5, 5}, t.colour);
                break;
            case Thing::ring:
                if (t.many) c.dot(x, y, radius + 1, panel);
                c.ring(x, y, radius, 1.5f, t.colour);
                break;
            case Thing::full:
                if (t.many) c.dot(x, y, radius + 1, panel);
                c.dot(x, y, radius, t.colour);
                break;
            case Thing::you:
                c.dot(x, y, 3, t.colour);
                c.ring(x, y, 6, 1.5f, text_head);
                break;
            case Thing::frame:
                c.frame({left - 8, middle - 8, 16, 16}, t.colour);
                break;
            case Thing::name:
                c.fill(t.box(), panel);
                c.words(t.words, Role::note, t.colour, t.x + 4, t.y);
                break;
        }
    }
}

// What is only in one of the two is drawn again, in a few pieces: LVGL draws everything when there are more
// than 32.
void Map::Things::show(std::vector<Thing> next) {
    std::vector<Thing> changed;
    std::set_symmetric_difference(shown().begin(), shown().end(), next.begin(), next.end(),
                                  std::back_inserter(changed));
    if (changed.empty()) return;
    change() = std::move(next);
    constexpr int piece = 64;  // dots, so that the path is several small ones and not one big one
    std::vector<Box> boxes;
    for (const Thing& t : changed) {
        const Box b = t.box();
        const auto together = [&](const Box& a) {
            const int left = std::min(a.x, b.x), top = std::min(a.y, b.y);
            return Box{left, top, std::max(a.x + a.w, b.x + b.w) - left,
                       std::max(a.y + a.h, b.y + b.h) - top};
        };
        const auto near = std::find_if(boxes.begin(), boxes.end(), [&](const Box& a) {
            const Box both = together(a);
            return both.w <= piece && both.h <= piece;
        });
        if (near != boxes.end())
            *near = together(*near);
        else
            boxes.push_back(b);
        if (boxes.size() > 24) return redraw();
    }
    for (const Box& b : boxes) redraw(b);
}

Map::Map(lv_obj_t* parent, Box box) : ground_(parent, box, draw_ground), things_(parent, box, draw_things) {}

void Map::show(MapLook look) {
    if (!look.you) look.zoom_km = 0;
    ground_.show({look.middle_lon, look.sun ? look.time / 60 : -1, look.zoom_km,
                  look.zoom_km ? *look.you : Position{}, std::make_shared<Ground::Kept>()});
    things_.show(things_of(look, things_.box()));
}
}  // namespace ox
