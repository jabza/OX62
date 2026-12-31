#include "clean.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace ox::digital {
namespace {
constexpr float strength = 0.9f, strength_colour = 2.0f;  // found by trying, on pictures sent through noise
constexpr float wild = 4;                                 // a dot this many times the grain away stands out
constexpr float wild_at_least = 40;
constexpr int rounds = 40;

// A dot that stands out from every neighbour, or nearly every one, becomes what they are.
void take_out_spots(Plane& p, float limit) {
    const Plane old = p;
    for (int y = 1; y + 1 < p.h; ++y)
        for (int x = 1; x + 1 < p.w; ++x) {
            std::array<float, 8> near;
            size_t n = 0;
            for (int j = -1; j <= 1; ++j)
                for (int i = -1; i <= 1; ++i)
                    if (i || j) near[n++] = old.at(x + i, y + j);
            std::sort(near.begin(), near.end());
            float& dot = p.at(x, y);
            if (dot > near[6] + limit || dot < near[1] - limit) dot = (near[3] + near[4]) / 2;
        }
}

uint8_t whole(float v) {
    return static_cast<uint8_t>(std::clamp(v + 0.5f, 0.0f, 255.0f));
}
}  // namespace

// From the steps between neighbours: the picture's own edges are few.
float grain(const Plane& p) {
    std::vector<float> steps;
    steps.reserve(p.v.size());
    for (int y = 1; y < p.h; ++y)
        for (int x = 1; x < p.w; ++x)
            steps.push_back(std::abs(p.at(x, y) - p.at(x - 1, y) - p.at(x, y - 1) + p.at(x - 1, y - 1)));
    if (steps.empty()) return 0;
    const auto middle = steps.begin() + std::ssize(steps) / 2;
    std::nth_element(steps.begin(), middle, steps.end());
    return *middle / 1.349f;
}

// Total variation, which keeps edges sharp: Chambolle, "An algorithm for total variation minimization and
// applications", 2004.
void smooth(Plane& p, float weight, const std::function<bool()>& ending) {
    if (weight < 0.3f) return;
    constexpr float tau = 0.25f;
    Plane across{p.w, p.h, std::vector<float>(p.v.size())}, down = across, out = p;
    for (int round = 0; round < rounds; ++round) {
        if (ending()) return;
        for (int y = 0; y < p.h; ++y)
            for (int x = 0; x < p.w; ++x)
                out.at(x, y) = p.at(x, y) + across.at(x, y) - (x ? across.at(x - 1, y) : 0) + down.at(x, y) -
                               (y ? down.at(x, y - 1) : 0);
        for (int y = 0; y < p.h; ++y)
            for (int x = 0; x < p.w; ++x) {
                const float right = x + 1 < p.w ? out.at(x + 1, y) - out.at(x, y) : 0;
                const float below = y + 1 < p.h ? out.at(x, y + 1) - out.at(x, y) : 0;
                const float k = 1 / (1 + tau / weight * std::sqrt(right * right + below * below));
                across.at(x, y) = (across.at(x, y) + tau * right) * k;
                down.at(x, y) = (down.at(x, y) + tau * below) * k;
            }
    }
    p = std::move(out);
}

void clean(Raster& picture, const std::function<bool()>& ending) {
    const size_t n = static_cast<size_t>(picture.w) * picture.h;
    const Plane empty{picture.w, picture.h, std::vector<float>(n)};
    Plane light = empty, red = empty, blue = empty;  // the last two are how far they are from the light
    for (size_t i = 0; i < n; ++i) {
        const uint8_t* dot = &picture.dots[3 * i];
        light.v[i] = 0.299f * dot[0] + 0.587f * dot[1] + 0.114f * dot[2];
        red.v[i] = dot[0] - light.v[i];
        blue.v[i] = dot[2] - light.v[i];
    }
    for (Plane* p : {&light, &red, &blue}) {
        const float noise = grain(*p);
        take_out_spots(*p, std::max(wild * noise, wild_at_least));
        smooth(*p, (p == &light ? strength : strength_colour) * noise, ending);
        if (ending()) return;
    }
    for (size_t i = 0; i < n; ++i) {
        const float r = light.v[i] + red.v[i], b = light.v[i] + blue.v[i];
        picture.dots[3 * i] = whole(r);
        picture.dots[3 * i + 1] = whole((light.v[i] - 0.299f * r - 0.114f * b) / 0.587f);
        picture.dots[3 * i + 2] = whole(b);
    }
}
}  // namespace ox::digital
