#pragma once
// A decoder that is a program of its own. When it crashes on what somebody sent, the service goes on.
//
// It ends with this service, however that ends. All of it is called on the loop, and write() never waits.
#include <sys/types.h>

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>

#include "common/loop.hpp"

namespace ox::digital {
class Child {
public:
    // said gets what it writes on standard output, in pieces of any size. ended is called once when it has
    // ended by itself, with how, for the log; this may be destroyed there, but not in said. Its standard
    // error is the service's own.
    using Said = std::function<void(std::span<const char>)>;
    using Ended = std::function<void(const std::string& how)>;
    // The first word is the program's whole path. more is NAME=VALUE for its environment. It throws when the
    // program can't be started.
    Child(Loop& loop, const std::vector<std::string>& words, const std::vector<std::string>& more, Said said,
          Ended ended);
    ~Child();  // kills it
    Child(const Child&) = delete;
    Child& operator=(const Child&) = delete;

    // For its standard input. What it hasn't taken yet waits here.
    void write(std::span<const char> bytes);
    size_t waiting() const { return out_.size(); }  // more and more: it doesn't keep up, or hangs
    void no_more();                                 // closes its standard input after what waits

private:
    void push();
    void read();
    void over();

    Loop& loop_;
    Said said_;
    Ended ended_;
    std::vector<char> out_;
    bool last_ = false;
    pid_t pid_ = 0;
    int in_ = -1, from_ = -1, process_ = -1;
    Loop::Id writing_ = 0, reading_ = 0, watching_ = 0;
};
}  // namespace ox::digital
