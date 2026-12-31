#pragma once
// A picture out of a PNG file, as large as its box allows and in its middle. It's read beside the loop, so it
// comes a moment later.
#include <functional>
#include <memory>
#include <string>

#include "draw.hpp"
#include "pictures.hpp"

namespace ox {
class PictureBox {
public:
    PictureBox(Pictures& pictures, lv_obj_t* parent, Box box, std::function<void()> changed);
    void show(const std::string& path);  // from update(). Nothing for no picture
    void hide(bool hidden) { shown_.hide(hidden); }

private:
    struct Look {
        std::shared_ptr<const Pixels> picture;
        std::string instead;  // of a picture that can't be read
        bool operator==(const Look&) const = default;
    };
    static void draw(Canvas& canvas, const Look& look);

    Pictures& pictures_;
    Drawn<Look> shown_;
    std::function<void()> changed_;
    std::string path_;
    const Theme* theme_ = nullptr;   // the one it was read for
    std::shared_ptr<void> reading_;  // gone when another picture is wanted
};
}  // namespace ox
