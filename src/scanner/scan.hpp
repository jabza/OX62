#pragma once
// The Scanner app and the scan of CB channels: which list, when it stops and when it goes on, what was heard.
// The engine decides; this has the radio do it.
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "around.hpp"
#include "cb_look.hpp"
#include "common/bus.hpp"
#include "engine.hpp"
#include "heard.hpp"
#include "kept.hpp"
#include "lists.hpp"
#include "receiver.hpp"

namespace ox::scanner {
class Scan : public Job {
public:
    enum class State { stopped, looking, on_air, listening };

    // changed is called when what state() says may be another now.
    Scan(Bus& bus, Receiver& receiver, Settings& settings, Kept& kept, const Around& around,
         std::function<void()> changed);
    ~Scan() override;

    // The app is open. by_mcp: nobody is at it, so what is chosen isn't remembered, the radio is never handed
    // over, and whoever touches the radio has it back.
    void open(bool by_mcp);
    void close();
    bool is_open() const { return open_; }
    bool by_mcp() const { return by_mcp_; }
    void know_kept();  // what was remembered is known now

    void choose(const std::string& list, const std::string& plan, const std::string& area);
    void start();
    void stop();      // stays where it is
    void carry_on();  // from the next one
    void skip();
    void listen_to(int64_t hz);
    void ignore(int64_t hz, bool on);
    void stop_level(const std::string& level);
    void wait(int seconds);
    // Something else needs the radio.
    void make_way();

    State state() const { return state_; }
    json look() const;
    json cb() const;
    bool on_cb() const { return name_ == "cb"; }
    void radio_changed();
    void around_changed() { ask_for_list(); }

    void has_it() override;
    void lost(const std::string& why) override;
    void reading(double dbm) override;
    void picture(const Line& line) override;
    void person_tuned(const Spot& to) override;

private:
    void ask_for_list();
    void build();
    void set_list(List list);
    std::string cannot_start() const;
    void set_state(State to);
    void run(bool from_the_next);
    void tick();
    void look_at(size_t i);
    void stopped_here();
    void fail(const std::string& why);
    void hear_it();
    void bars_live();
    void survey();
    void survey_goes_on();
    void after_survey();
    Hold hold() const;
    Spot spot(size_t i) const { return {list_.places[i].hz, list_.places[i].mode}; }
    Spot place_for(int64_t hz) const;
    void remember(const std::string& name, const json& value);
    void ask_name(int64_t hz);

    Loop& loop_;
    Receiver& receiver_;
    Settings& settings_;
    Client settings_service_, stations_;
    Kept& kept_;
    const Around& around_;
    std::function<void()> changed_;

    bool open_ = false, by_mcp_ = false;
    State state_ = State::stopped;
    std::string name_ = "memories", level_ = "auto", plan_, area_;
    int wait_s_ = 5;
    std::string cannot_ = "";                    // what ended the last one: "all_ignored" or "no_readings"
    std::string why_;                            // or a sentence
    bool carries_on_ = false, listens_ = false;  // what the radio is being borrowed for
    Spot listens_to_;

    List list_;
    bool waiting_for_list_ = false, start_when_there_ = false;
    json memories_, aircraft_, cb_plan_;

    Engine engine_;
    Heard heard_;
    CbLook cb_look_;
    struct Survey {
        bool on = false;
        size_t at = 0;
        int pictures = 0;
        Ms tuned = 0;
        std::optional<Ms> learned;  // when the meter last read the quiet channels
    } survey_;
    int rounds_ = 0;     // of CB's
    Ms last_sign_ = 0;   // of the radio
    double dbm_ = -200;  // the newest reading
    Loop::Id ticking_ = 0;
};
}  // namespace ox::scanner
