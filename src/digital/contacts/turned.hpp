#pragma once
// FT8, FT4 and FT2: the list, the contact under way, Call CQ and Auto. This is what stands between Digital
// and the order of a contact (order.hpp).
#include <optional>

#include "digital/digital.hpp"
#include "logging.hpp"
#include "order.hpp"
#include "people.hpp"
#include "rows.hpp"

namespace ox::digital::contacts {
class Turned {
public:
    Turned(Digital& digital, People& people, Logging& logging);
    ~Turned() { digital_.loop().cancel(telling_); }
    Turned(const Turned&) = delete;
    Turned& operator=(const Turned&) = delete;

    // As in part.hpp. All but opened() are left out while another mode is open.
    void opened();
    void closed() { order_.reset(); }
    void turn();
    void read(const Row& row);
    void sending(const Wave& wave);
    void sent(bool whole);
    void stopped();
    bool armed() const { return order_ && order_->armed(); }
    std::optional<bool> automatic() const;

    bool is_open() const { return order_.has_value(); }
    void call_cq(const json& args, const Caller& caller);
    void more_is_known();

private:
    void pressed(const json& args, const Caller& caller, const std::function<void()>& what);
    void answer(int64_t id);
    void set_auto(const json& args, const Caller& caller);
    void act();
    void save(const Saved& contact);
    json exchange() const;
    void rows_changed();
    double now() const { return digital_.clock().now(); }

    Digital& digital_;
    People& people_;
    Logging& logging_;
    Rows rows_;
    Order::Tried tried_;
    std::optional<Order> order_;
    std::optional<Sending> given_;  // to Digital, to be sent
    bool asked_ = false;            // Digital knows who pressed
    std::string talking_to_;
    Loop::Id telling_ = 0;
};
}  // namespace ox::digital::contacts
