#include "graph.hpp"

#include <algorithm>
#include <cmath>

namespace ox {
using enum Colour;

static float x_of(float at) {
    return float(plot_box.x) + at * float(plot_box.w - 1);
}
static float y_of(float at) {
    return float(plot_box.y + plot_box.h - 1) - std::clamp(at, 0.f, 1.f) * float(plot_box.h - 1);
}

static void draw_curve(Canvas& c, const GraphLook::Curve& curve) {
    const auto& h = curve.heights;
    if (h.size() < 2 || curve.colours.empty()) return;
    const float step = 1 / float(h.size() - 1);
    for (size_t i = 0; i + 1 < h.size(); ++i) {
        if (h[i] < 0 || h[i + 1] < 0) continue;
        if (curve.behind && theme().one_bit && i % 4 > 1)
            continue;  // no colour to tell them apart, so dashes
        const Colour with = curve.behind ? text_mute : curve.colours[std::min(i, curve.colours.size() - 1)];
        c.line(x_of(float(i) * step), y_of(h[i]), x_of(float(i + 1) * step) + .5f, y_of(h[i + 1]), with,
               curve.behind ? 3 : 4);
    }
}

void draw_graph(Canvas& c, const GraphLook& look) {
    const Box p = plot_box;
    const bool one_bit = theme().one_bit;
    for (const auto& zone : look.zones) {
        const int top = int(y_of(zone.to)), foot = int(y_of(zone.from));
        if (!one_bit)
            c.fill({p.x, top, p.w, foot - top}, zone.colour, 0, zone.percent);
        else if (zone.colour == err)  // dots everywhere would say nothing, so only the bad part has them
            c.dots({p.x, top, p.w, foot - top}, text);
    }
    for (const auto& label : look.up) {
        const float y = y_of(label.at);
        if (label.line) c.fill({p.x, int(y), p.w, 1}, grid);
        c.words(label.text, Role::note, text_dim, 22, y);
    }
    for (size_t i = 0; i < look.across.size(); ++i) {
        const auto& label = look.across[i];
        const int x = int(x_of(label.at));
        if (label.line) c.fill({x, p.y, 1, p.h}, grid);
        // The first and the last stay inside the plot's sides.
        const Side side = label.at <= .001f ? Side::left : label.at >= .999f ? Side::right : Side::middle;
        c.words(label.text, Role::note, text_dim, side == Side::right ? float(p.x + p.w) : float(x), 373,
                {side});
    }
    for (const auto& curve : look.curves)
        if (curve.behind) draw_curve(c, curve);
    for (const auto& curve : look.curves)
        if (!curve.behind) draw_curve(c, curve);
    if (look.marker >= 0) c.fill({int(x_of(look.marker)), p.y, 1, p.h}, text_head);
    if (look.tuned >= 0) {
        const int x = int(x_of(look.tuned));
        c.fill({x - 1, p.y, 3, p.h}, one_bit ? panel : vfo_line);
        if (one_bit) c.fill({x, p.y, 1, p.h}, vfo_line);
    }
}
}  // namespace ox
