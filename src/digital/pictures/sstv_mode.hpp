#pragma once
// The mode sstv as the doors have it: the pictures, what is coming in, and sending one with words over it.
#include <memory>
#include <string>

#include "digital/digital.hpp"
#include "digital/worker.hpp"
#include "sstv_reader.hpp"
#include "store.hpp"

namespace ox::digital {
class SstvMode {
public:
    SstvMode(Digital& digital, Store& store);

    Mode mode();
    void read(const Picture& picture);
    void closed();

private:
    // Which picture, in which kind, and the words at its top left and its bottom right.
    struct Wish {
        std::string path, kind, top, bottom;
    };
    Wish wish(const json& args) const;
    std::string usual_kind() const;  // to send: the one that was received last
    json pictures() const;
    json now() const;
    void nothing_comes();
    void draw_first(const json& args);
    void send(const json& args, const Caller& caller);

    Digital& digital_;
    Store& store_;
    SstvReader* reader_ = nullptr;
    std::string talking_to_;
    Picture now_;  // without a file: nothing is coming in
    json to_send_;
    int asked_ = 0;
    Worker drawing_;
};
}  // namespace ox::digital
