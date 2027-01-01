#include "sky.hpp"

#include <algorithm>
#include <ctime>

#include "common/log.hpp"

namespace ox::online {
namespace {
constexpr double minute = 60, hour = 3600, day = 86400, month = 30 * day;
constexpr double k_good = 6 * hour, flare_good = hour;

template <auto Read>
bool can_read(const std::string& body) {
    return Read(body).has_value();
}

std::tm date_of(double utc) {
    const time_t t = static_cast<time_t>(utc);
    std::tm date{};
    gmtime_r(&t, &date);
    return date;
}
}  // namespace

Sky::Sky(Loop& loop, const Clock& clock, Fetcher& fetcher, const Store& card, Voacap voacap,
         std::function<void()> changed)
    : loop_(loop),
      clock_(clock),
      fetcher_(fetcher),
      card_(card),
      voacap_(std::move(voacap)),
      changed_(std::move(changed)),
      files_{
          {"sunspots", "/json/solar-cycle/predicted-solar-cycle.json", month, false, can_read<read_sunspots>},
          {"flux", "/products/summary/10cm-flux.json", hour, true, can_read<read_flux>},
          {"k", "/products/noaa-planetary-k-index.json", hour, true, can_read<read_k>},
          {"flare", "/json/goes/primary/xray-flares-latest.json", hour, true, can_read<read_flare>}},
      worker_(loop) {
    for (File& f : files_) {
        f.kept = card_.read(f.name);
        if (f.kept && !f.kept->value.is_string()) f.kept.reset();
        // From before the clock was set, it would seem to be new for ever.
        if (f.kept && f.kept->time > clock_.now()) f.kept->time = 0;
    }
    read();
    timer_ = loop_.every(clock_.lasting(minute), [this] { look(); });
}

Sky::~Sky() {
    loop_.cancel(timer_);
}

void Sky::watched(bool on) {
    watched_ = on;
    if (on) look();
}

void Sky::look() {
    for (File& f : files_) {
        const double age = f.kept ? clock_.now() - f.kept->time : month * 12;
        if (f.asking || f.again > clock_.now()) continue;
        if (age >= (watched_ || !f.daily ? f.good_s : day)) fetch(f);
    }
}

void Sky::fetch(File& f) {
    if (!fetcher_.has_network() || fetcher_.free_at("noaa") > clock_.now() + minute) return;
    f.asking = true;
    fetcher_.ask({"noaa", f.path}, [this, &f](const Reply& r) {
        f.asking = false;
        const bool good = r.how == How::ok && f.right(r.body);
        f.failed = !good;
        // The others mustn't have to wait behind this one for ever.
        if (!good && r.status) f.again = clock_.now() + (r.gone() ? day : 10 * minute);
        if (good) {
            f.kept = Stored{clock_.now(), r.body};
            card_.write(f.name, *f.kept);
            read();
        }
        changed_();
        return good || r.gone();
    });
}

const Sky::File& Sky::file(const std::string& name) const {
    return *std::find_if(files_.begin(), files_.end(), [&](const File& f) { return name == f.name; });
}

std::string Sky::body(const std::string& name) const {
    const File& f = file(name);
    return f.kept ? f.kept->value.get<std::string>() : "";
}

void Sky::read() {
    sunspots_ = built_in_sunspots();
    // What came with a newer version of OX62 may be newer than what was fetched.
    if (auto s = read_sunspots(body("sunspots")); s && s->first >= sunspots_.first) sunspots_ = std::move(*s);
    k_ = read_k(body("k"));
    flux_ = read_flux(body("flux"));
    flare_ = read_flare(body("flare"));
}

std::optional<Figure> Sky::k() const {
    return k_ && clock_.now() - k_->time < k_good ? k_ : std::nullopt;
}

std::optional<Figure> Sky::flux() const {
    return flux_;
}

std::optional<Flare> Sky::flare() const {
    const bool now = flare_ && clock_.now() - flare_->time < flare_good && strength_of(flare_->size) > 0;
    return now ? flare_ : std::nullopt;
}

double Sky::sunspots() const {
    const std::tm today = date_of(clock_.now());
    return sunspots_.in(today.tm_year + 1900, today.tm_mon + 1);
}

double Sky::fetched() const {
    double oldest = clock_.now();
    for (const File& f : files_)
        if (f.daily) oldest = std::min(oldest, f.kept ? f.kept->time : 0);
    return oldest;
}

std::string Sky::state() const {
    if (!fetcher_.has_network()) return "no_internet";
    bool failed = false, missing = false;
    for (const File& f : files_) {
        failed |= f.failed;
        missing |= f.daily && !f.kept;
    }
    return failed ? "no_answer" : missing ? "getting" : "ok";
}

void Sky::forecast(Deck deck, std::function<void(std::optional<Signals>)> fn) {
    const std::tm today = date_of(clock_.now());
    deck.year = today.tm_year + 1900;
    deck.month = today.tm_mon + 1;
    deck.sunspots = sunspots();
    worker_.work([this, deck = std::move(deck), fn = std::move(fn)] {
        std::optional<Signals> signals = voacap_.ask(deck, worker_.ending());
        worker_.tell([fn, signals = std::move(signals)] {
            if (!signals) log_warning("The band forecast couldn't be worked out");
            fn(signals);
        });
    });
}
}  // namespace ox::online
