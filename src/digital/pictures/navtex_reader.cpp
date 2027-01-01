#include "navtex_reader.hpp"

#include <utility>
#include <vector>

#include "digital/plain.hpp"
#include "navtex_receiver.hpp"

namespace ox::digital {
struct NavtexReader::Inside {
    Inside(Loop& loop, std::function<void(Warning)> got)
        : receiver(std::make_unique<NavtexReceiver>()), messages(std::move(got)), worker(loop) {}

    std::unique_ptr<NavtexReceiver> receiver;  // the worker's
    NavtexMessages messages;                   // the loop's
    Worker worker;
};

NavtexReader::NavtexReader(Loop& loop, std::function<void(Warning)> got)
    : inside_(std::make_unique<Inside>(loop, std::move(got))) {}

NavtexReader::~NavtexReader() {
    inside_->messages.end();
}

void NavtexReader::hear(const Sound& piece) {
    inside_->worker.hear(
        [in = inside_.get(), time = piece.time, samples = plain(piece.samples)] {
            std::vector<NavtexLetter> letters;
            in->receiver->hear(samples, letters);
            in->worker.tell([in, time, letters = std::move(letters)] {
                in->messages.waited(time);
                for (const NavtexLetter& l : letters) in->messages.hear(time, l);
            });
        },
        [this] { moved(); });
}

void NavtexReader::moved() {
    inside_->worker.work([in = inside_.get()] {
        in->receiver = std::make_unique<NavtexReceiver>();
        in->worker.tell([in] { in->messages.end(); });
    });
}
}  // namespace ox::digital
