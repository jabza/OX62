#include "picture_box.hpp"

#include "words.hpp"

namespace ox {
void PictureBox::draw(Canvas& c, const Look& look) {
    const Box& box = c.box;
    c.words(look.instead, Role::small, Colour::text_dim, float(box.x + box.w / 2), float(box.y + box.h / 2),
            {Side::middle, box.w - 8});
    if (!look.picture) return;
    const Pixels& picture = *look.picture;
    lv_image_dsc_t image{};
    image.header.magic = LV_IMAGE_HEADER_MAGIC;
    image.header.cf = LV_COLOR_FORMAT_XRGB8888;
    image.header.w = uint16_t(picture.w);
    image.header.h = uint16_t(picture.h);
    image.header.stride = uint16_t(picture.w * 4);
    image.data_size = uint32_t(picture.dots.size());
    image.data = picture.dots.data();
    c.picture(image, box.x + (box.w - picture.w) / 2, box.y + (box.h - picture.h) / 2);
}

PictureBox::PictureBox(Pictures& pictures, lv_obj_t* parent, Box box, std::function<void()> changed)
    : pictures_(pictures), shown_(parent, box, draw), changed_(std::move(changed)) {}

void PictureBox::show(const std::string& path) {
    if (path == path_ && &theme() == theme_) return;
    path_ = path;
    theme_ = &theme();
    reading_.reset();
    if (path.empty()) return shown_.show({});
    // The one before stays until this one is there.
    reading_ = std::make_shared<char>();
    pictures_.read({path, shown_.box().w, shown_.box().h, theme().one_bit, reading_,
                    [this](std::shared_ptr<const Pixels> picture) {
                        shown_.show({picture, picture ? "" : tr("This picture can't be shown.")});
                        changed_();
                    }});
}
}  // namespace ox
