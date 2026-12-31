#include <algorithm>
#include <stdexcept>

#include "finder.hpp"
#include "reader.hpp"

extern "C" {
#include "deepcw/deepcw_stream.h"
}

namespace ox::morse {
namespace {
static_assert(rate == DEEPCW_RATE);

class DeepCw : public Reader {
public:
    explicit DeepCw(const std::string& weights)
        : model_(deepcw_model_load(weights.c_str()), deepcw_model_free), stream_(nullptr, deepcw_free) {
        if (!model_) throw std::runtime_error("DeepCW's weights can't be read: " + weights);
        stream_.reset(deepcw_new(model_.get()));
        if (!stream_) throw std::bad_alloc();
    }
    void forget() override { deepcw_reset(stream_.get()); }
    void hear(std::span<const float> sound) override {
        deepcw_feed(stream_.get(), sound.data(), sound.size());
    }
    std::vector<Letter> read(float tone_hz, bool last) override {
        const int n = deepcw_step(stream_.get(), tone_hz, last, step_.data());
        std::vector<Letter> letters;
        for (const deepcw_letter_t& l : std::span(step_).first(static_cast<size_t>(n)))
            letters.push_back({l.text, l.settled, l.at, l.likely});
        return letters;
    }

private:
    std::unique_ptr<deepcw_model_t, decltype(&deepcw_model_free)> model_;
    std::unique_ptr<deepcw_t, decltype(&deepcw_free)> stream_;
    std::array<deepcw_letter_t, DEEPCW_LETTERS> step_{};
};
}  // namespace

std::unique_ptr<Reader> deepcw_reader(const std::string& weights) {
    return std::make_unique<DeepCw>(weights);
}
}  // namespace ox::morse
