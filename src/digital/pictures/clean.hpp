#pragma once
// Takes the grain out of a received picture, as strongly as the picture itself says it is noisy.
#include <functional>
#include <vector>

#include "raster.hpp"

namespace ox::digital {
// One colour, or the light of a picture.
struct Plane {
    int w, h;
    std::vector<float> v;
    float& at(int x, int y) { return v[static_cast<size_t>(y) * w + x]; }
    float at(int x, int y) const { return v[static_cast<size_t>(y) * w + x]; }
};

// How strong the noise in it is.
float grain(const Plane& p);
// Takes out steps smaller than about weight, and keeps the larger ones sharp.
void smooth(Plane& p, float weight, const std::function<bool()>& ending);

// All of it for a picture in colours, in place. Slow for a large picture, so ending is asked now and then:
// true, and it stops where it is.
void clean(Raster& picture, const std::function<bool()>& ending);
}  // namespace ox::digital
