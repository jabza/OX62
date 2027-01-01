#include "chart_reader.hpp"

#include <utility>

#include "digital/plain.hpp"
#include "digital/worker.hpp"

namespace ox::digital {
namespace {
// The finder that the thread works with. It goes after the thread, and then its last chart is handed over.
struct Found {
    Found(Loop& loop, bool under_way, std::weak_ptr<Charts> charts)
        : finder(under_way, [&loop, charts = std::move(charts)](ChartNow now) {
              loop.post([charts, now = std::move(now)] {
                  if (const auto c = charts.lock()) c->drawn(now);
              });
          }) {}
    ~Found() { finder.end(); }
    Found(const Found&) = delete;
    Found& operator=(const Found&) = delete;
    ChartFinder finder;
};
}  // namespace

struct ChartReader::Inside {
    Inside(Loop& loop, bool under_way, const std::shared_ptr<Charts>& charts)
        : found(loop, under_way, charts), worker(loop) {}
    Found found;
    Worker worker;  // the last to begin and the first to end
};

ChartReader::ChartReader(Loop& loop, bool under_way, const std::shared_ptr<Charts>& charts)
    : inside_(std::make_unique<Inside>(loop, under_way, charts)) {}

ChartReader::~ChartReader() = default;

void ChartReader::hear(const Sound& piece) {
    inside_->worker.hear([in = inside_.get(), time = piece.time,
                          samples = plain(piece.samples)] { in->found.finder.hear(time, samples); },
                         [this] { moved(); });
}

void ChartReader::moved() {
    inside_->worker.work([in = inside_.get()] { in->found.finder.moved(); });
}
}  // namespace ox::digital
