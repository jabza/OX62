#pragma once
// For the tests: the services Sound talks to, doing what docs/services.md says, and Sound itself as a real
// program.
#include <string>
#include <vector>

#include "common/bus.hpp"
#include "wait.hpp"

namespace ox {
class PretendRadio {
public:
    explicit PretendRadio(Bus& bus);

    void set(const json& changes);  // in Radio's state
    // Sends for another program, the way `start` does.
    json start(const json& args, const Caller& caller);
    void stop_sending(const std::string& why = "");

    json state;
    json chip{{"answering", true}};
    json stopped;                             // on Look: {id, why} of the last one that had to end early
    json last_start, last_morse;              // what they were asked with
    std::vector<std::string> plays;           // everything the speaker was asked to play
    std::string refuse_speaker;               // a sentence, or empty to lend it
    std::function<void()> on_start, on_stop;  // when the transmitter goes on and off
    std::function<void()> on_mic;             // when what comes to Linux is the hand microphone
    int chip_takes_ms = 40;                   // until then
    int starts = 0, stops = 0;

private:
    void begin();
    json lend(const json& args);

    Service service_;
    Loop& loop_;
    json wanted_;
    Bus::Watch sender_;
    int id_ = 0;
    Loop::Id held_ = 0, letting_go_ = 0, keying_ = 0, switching_ = 0;
};

class PretendSettings {
public:
    explicit PretendSettings(Bus& bus);
    void set(const json& values);

private:
    json all_;
    Service service_;
};

// Everything Sound told the person.
class PretendDisplay {
public:
    explicit PretendDisplay(Bus& bus);
    std::vector<std::string> told;

private:
    Service service_;
};

class SoundProgram {
public:
    explicit SoundProgram(Bus& bus);
    ~SoundProgram();
    void start();  // and waits until it's there
    void kill();   // like a crash
    // The answer, whatever else goes on meanwhile.
    Answer ask(Door door, const std::string& what, const json& args = json::object());
    json state() { return ask(Door::look, "state").value; }

private:
    Loop& loop_;
    Client client_;
    bool there_ = false;
    int pid_ = 0;
};
}  // namespace ox
