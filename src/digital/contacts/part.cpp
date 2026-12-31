// Who is there, and talking to them: the rows of FT8, FT4 and FT2, the order of a contact, Call CQ and Auto,
// JS8's conversations, the messages with their wording, the page of who you talk to, and saving it.
#include "digital/digital.hpp"
#include "logging.hpp"
#include "people.hpp"
#include "talk.hpp"
#include "turned.hpp"

namespace ox::digital {
namespace {
class Contacts : public Part {
public:
    explicit Contacts(Digital& digital)
        : logging_(digital.service().bus()),
          people_(digital.service().bus(), digital.clock(), [this] { more_is_known(); }),
          turned_(digital, people_, logging_),
          talk_(digital, people_, logging_) {
        digital.service().send("call_cq", [this](const json& a, const Caller& c) -> json {
            turned_.is_open() ? turned_.call_cq(a, c) : talk_.call_cq(a, c);
            return nullptr;
        });
    }

    void opened() override {
        turned_.opened();
        talk_.opened();
    }
    void moved() override {
        if (turned_.is_open()) turned_.opened();
        if (talk_.is_open()) talk_.moved();
    }
    void closed() override {
        turned_.closed();
        talk_.closed();
    }
    void turn(const Turn&) override {
        if (turned_.is_open()) turned_.turn();
    }
    void read(const Row& row) override {
        if (turned_.is_open()) turned_.read(row);
        if (talk_.is_open()) talk_.read(row);
    }
    void read(const Words& words) override {
        if (talk_.is_open()) talk_.read(words);
    }
    void sending(const Wave& wave) override {
        if (turned_.is_open()) turned_.sending(wave);
        if (talk_.is_open()) talk_.sending(wave);
    }
    void sent(bool whole) override {
        if (turned_.is_open()) turned_.sent(whole);
        if (talk_.is_open()) talk_.sent(whole);
    }
    void stopped() override {
        if (turned_.is_open()) turned_.stopped();
        talk_.stopped();
    }
    bool armed() const override { return turned_.armed() || talk_.armed(); }
    std::optional<bool> automatic() const override { return turned_.automatic(); }

private:
    void more_is_known() {
        turned_.more_is_known();
        talk_.more_is_known();
    }

    contacts::Logging logging_;
    contacts::People people_;
    contacts::Turned turned_;
    contacts::Talk talk_;
};
}  // namespace

std::unique_ptr<Part> contacts_part(Digital& digital) {
    return std::make_unique<Contacts>(digital);
}
}  // namespace ox::digital
