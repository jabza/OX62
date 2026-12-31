#include "tone.hpp"

#include <cmath>
#include <sstream>
#include <utility>

#include "digital/digital.hpp"
#include "digital/worker.hpp"

namespace ox::digital {
namespace {
constexpr size_t block = rate / 200;  // 5 ms
constexpr int gap = 2;                // so many blocks without it, and the tone is over

// The frequency when this is one steady tone and nothing else, or 0. A tone is x[n] = c x[n-1] - x[n-2],
// and noise isn't.
double tone_in(const std::vector<float>& x) {
    double both = 0, middle = 0, all = 0, left = 0;
    for (size_t i = 2; i < x.size(); ++i) {
        both += (x[i] + x[i - 2]) * x[i - 1];
        middle += x[i - 1] * x[i - 1];
        all += x[i] * x[i];
    }
    if (all < 0.0004 * block) return 0;
    const double c = both / middle;
    for (size_t i = 2; i < x.size(); ++i) left += std::pow(x[i] + x[i - 2] - c * x[i - 1], 2);
    return left < 0.01 * all && std::abs(c) < 2 ? std::acos(c / 2) / (2 * M_PI) * rate : 0;
}

// Finds where a tone begins and ends, on a thread of its own as a real reader does.
class ToneReader : public Reader {
public:
    explicit ToneReader(const Start& start) : found_(start.finds.row), worker_(start.loop) {}

    void hear(const Sound& piece) override {
        worker_.work([this, time = piece.time, anew = piece.anew,
                      samples = std::vector<float>(piece.samples.begin(), piece.samples.end())] {
            if (anew) forget();
            for (size_t i = 0; i < samples.size(); ++i) {
                if (now_.empty()) time_ = time + static_cast<double>(i) / rate;
                now_.push_back(samples[i]);
                if (now_.size() == block) look();
            }
        });
    }
    void moved() override {
        worker_.work([this] { forget(); });
    }

private:
    void forget() {
        now_.clear();
        blocks_ = 0;
    }
    void look() {
        const double hz = tone_in(now_);
        now_.clear();
        if (hz && !blocks_) begins_ = time_, sum_hz_ = 0;
        if (hz) {
            ++blocks_;
            sum_hz_ += hz;
            quiet_ = 0;
        } else if (blocks_ && ++quiet_ > gap) {
            over();
        }
    }
    void over() {
        const int n = std::exchange(blocks_, 0);
        const double seconds = n * static_cast<double>(block) / rate;
        if (seconds < 0.1) return;
        Row row;
        row.time = begins_;
        row.hz = static_cast<float>(sum_hz_ / n);
        row.text = std::to_string(seconds);
        worker_.tell([this, row] { found_(row); });
    }

    std::function<void(const Row&)> found_;
    std::vector<float> now_;
    double time_ = 0, begins_ = 0, sum_hz_ = 0;
    int blocks_ = 0, quiet_ = 0;
    Worker worker_;  // the last to begin and the first to end
};

class ToneSender : public Sender {
public:
    explicit ToneSender(const Start& start) : worker_(start.loop) {}

    // "2 3" is two seconds in one turn, and three in the next.
    void make(const Message& message, Ready ready, No no) override {
        worker_.work([this, text = message.text, ready, no] {
            std::vector<Wave> waves;
            std::istringstream words(text);
            for (std::string word; words >> word;) waves.push_back(wave(word));
            if (waves.empty())
                worker_.tell([no] { no("There is no tone that long."); });
            else
                worker_.tell([ready, waves] { ready(waves); });
        });
    }

private:
    static Wave wave(const std::string& seconds) {
        Wave w{seconds, std::vector<float>(static_cast<size_t>(std::stod(seconds) * rate))};
        for (size_t i = 0; i < w.samples.size(); ++i)
            w.samples[i] =
                static_cast<float>(std::sin(2 * M_PI * sent_mark_hz * static_cast<double>(i) / rate));
        return w;
    }
    Worker worker_;
};

class Tone : public Part {
public:
    explicit Tone(Digital& digital) : digital_(digital) {
        digital.service().look("tones", [this](const json&, const Caller&) { return tones_; });
        digital.service().look("told", [this](const json&, const Caller&) { return told_; });
        digital.on_listen("tone_time", [this](const json& a, const Caller& c) -> json {
            digital_.open_to_listen("tone", a.at("hz").get<int64_t>(), c);
            return nullptr;
        });
        digital.service().send("tone", [this](const json& a, const Caller& c) -> json {
            digital_.asked_by(a, c);
            text_ = a.at("seconds").get<std::string>();
            repeat_ = a.value("repeat", false);
            send(a.value("late", false) ? 0 : 1);
            return nullptr;
        });
    }

    std::vector<Mode> modes() override {
        Mode m;
        m.name = "tone";
        m.label = "Tone";
        m.kinds = {{"", 10}, {"turns", 10, 3.75, 0.3, 1.0}};
        m.lsb_below_hz = 10'000'000;
        m.places = [](const std::string&, int) {
            return std::vector<Place>{{"40m", 7'100'000}, {"20m", 14'200'000}, {"15m", 21'200'000}};
        };
        m.reader = [this](const Start& s) {
            tell(s.lsb ? "reads LSB-D" : "reads USB-D");
            return std::make_unique<ToneReader>(s);
        };
        m.sender = [](const Start& s) { return std::make_unique<ToneSender>(s); };
        return {m};
    }

    void opened() override { tell("opened"); }
    void closed() override { tell("closed"); }
    void moved() override {
        repeat_ = false;
        tell("moved");
    }
    void read(const Row& r) override {
        json tone{{"time", r.time}, {"seconds", std::stod(r.text)}, {"hz", r.hz}, {"late_s", nullptr}};
        if (const double s = digital_.open_now()->kind->turn_s) {
            tone["late_s"] = r.time - turn_at(r.time, s).begins;
        }
        tones_.push_back(tone);
        digital_.service().changed("tones", tones_);
    }
    void sending(const Wave& w) override { tell("began " + w.text); }
    void sent(bool whole) override {
        tell(whole ? "sent" : "late");
        if (repeat_) send(2);
    }
    void stopped() override {
        if (repeat_) tell("stopped");
        repeat_ = false;
    }
    bool armed() const override { return repeat_; }

private:
    void send(int turns_on) {
        const auto now = digital_.turn_now();
        digital_.send({text_, ""}, now ? now->after(turns_on).begins : 0);
    }
    void tell(const std::string& what) {
        told_.push_back(what);
        digital_.service().changed("told", told_);
    }

    Digital& digital_;
    std::string text_;
    bool repeat_ = false;
    json tones_ = json::array(), told_ = json::array();
};
}  // namespace

std::unique_ptr<Part> tone_part(Digital& digital) {
    return std::make_unique<Tone>(digital);
}
}  // namespace ox::digital
