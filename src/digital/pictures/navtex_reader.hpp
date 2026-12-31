#pragma once
// The mode navtex: reads ship warnings on a thread, and gives each when it's over.
#include <functional>
#include <memory>

#include "digital/reader.hpp"
#include "digital/worker.hpp"
#include "warnings.hpp"

namespace ox::digital {
class NavtexReader : public Reader {
public:
    NavtexReader(Loop& loop, std::function<void(Warning)> got);
    ~NavtexReader() override;  // what has come of a message is given too

    void hear(const Sound& piece) override;
    void moved() override;

private:
    struct Inside;
    std::unique_ptr<Inside> inside_;
};
}  // namespace ox::digital
