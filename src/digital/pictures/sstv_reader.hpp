#pragma once
// SSTV: pictures out of sound, kept as files. The search and the drawing run on a thread of their own.
#include <functional>
#include <memory>

#include "digital/modes.hpp"
#include "store.hpp"

namespace ox::digital {
class SstvReader : public Reader {
public:
    // hz: where the radio is. say: a sentence for the person.
    SstvReader(const Start& start, Store& store, std::function<int64_t()> hz,
               std::function<void(const std::string&)> say);
    ~SstvReader() override;

    void hear(const Sound& piece) override;
    void moved() override;
    void start_now();

private:
    struct Inside;
    std::unique_ptr<Inside> inside_;
};
}  // namespace ox::digital
