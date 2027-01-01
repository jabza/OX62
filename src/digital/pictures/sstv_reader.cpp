#include "sstv_reader.hpp"

#include <utility>

#include "digital/plain.hpp"
#include "digital/worker.hpp"
#include "sstv_finder.hpp"

namespace ox::digital {
struct SstvReader::Inside {
    Inside(const Start& start, Store& s, std::function<int64_t()> where,
           std::function<void(const std::string&)> tell)
        : finds(start.finds),
          store(s),
          hz(std::move(where)),
          say(std::move(tell)),
          finder(
              [this](Drawn d) { worker.tell([this, d = std::move(d)]() mutable { drawn(std::move(d)); }); },
              [this] { worker.tell([this] { say("No picture was heard."); }); },
              [this] { return worker.ending(); }),
          worker(start.loop) {}
    // One that was still coming in stays as it is, and isn't complete.
    ~Inside() { store.leave(file); }

    void drawn(Drawn d) {
        if (d.number != number) {
            number = d.number;
            file = store.begin(d.time, hz());
            finds.reading(true);
        }
        now = {file, d.time, d.kind, d.percent, d.left_s, d.ended, d.complete};
        if (d.none) {
            store.drop(file);
            now.file.clear();
        } else if (d.ended || !store.busy()) {
            const About about{d.kind, d.complete, false};
            if (d.ended)
                store.put(file, std::move(d.picture), about, true,
                          [this, a = std::weak_ptr(alive)](const auto& why) {
                              if (!a.expired() && !why.empty()) say(why);
                          });
            else
                store.put(file, std::move(d.picture), about, false);
        }
        if (d.ended) {
            file.clear();
            finds.reading(false);
        }
        finds.picture(now);
    }

    Finds finds;
    Store& store;
    std::function<int64_t()> hz;
    std::function<void(const std::string&)> say;
    std::shared_ptr<void> alive = std::make_shared<char>();
    int number = 0;
    std::string file;  // of the one that is coming in
    Picture now;
    SstvFinder finder;  // the worker's
    Worker worker;      // the last to begin and the first to end
};

SstvReader::SstvReader(const Start& start, Store& store, std::function<int64_t()> hz,
                       std::function<void(const std::string&)> say)
    : inside_(std::make_unique<Inside>(start, store, std::move(hz), std::move(say))) {}

SstvReader::~SstvReader() = default;

void SstvReader::hear(const Sound& piece) {
    inside_->worker.hear([in = inside_.get(), time = piece.time,
                          samples = plain(piece.samples)] { in->finder.hear(time, samples); },
                         [this] { moved(); });
}

void SstvReader::moved() {
    inside_->worker.work([in = inside_.get()] { in->finder.moved(); });
}

void SstvReader::start_now() {
    inside_->worker.work([in = inside_.get()] { in->finder.start_now(); });
}
}  // namespace ox::digital
