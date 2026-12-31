#pragma once
// Made by tools/display/make_icons.py, from Tabler Icons (MIT) and OpenX6X00 (app_*, LGPL-2.1-or-later).
// clang-format off
#include <lvgl.h>

namespace ox {
enum class Icon {
    none,
    bulb,  // 18
    palette,  // 18
    chart_histogram,  // 18
    adjustments_horizontal,  // 18
    plug_connected,  // 18
    ear,  // 18
    volume,  // 18
    cpu,  // 18
    arrows_horizontal,  // 18
    devices,  // 18
    key,  // 18
    login,  // 18
    microphone,  // 18
    shield,  // 18
    user,  // 18
    world,  // 18
    wifi,  // 18
    antenna,  // 18
    broadcast,  // 18
    network,  // 18
    settings,  // 18
    router,  // 18
    page_radio,  // 20
    page_transmit,  // 20
    page_display,  // 20
    page_connect,  // 20
    page_system,  // 20
    arrow,  // 22
    back,  // 20
    lock,  // 20
    wifi_big,  // 28
    router_big,  // 34
    ok,  // 26
    info,  // 26
    warn,  // 26
    err,  // 26
    ready,  // 74
    app_logbook,  // 36
    app_guide,  // 36
    app_explore,  // 36
    app_cb,  // 36
    app_watch,  // 36
    app_noise,  // 36
    app_birdies,  // 36
    app_terminal,  // 36
    app_digital,  // 36
    app_morse,  // 36
    app_scanner,  // 36
    app_antenna,  // 36
    app_bands,  // 36
    app_activity,  // 36
    app_broadcasts,  // 36
    app_flights,  // 36
    app_weather,  // 36
    app_memories,  // 36
    app_settings,  // 36
};

const lv_image_dsc_t& picture(Icon icon, bool one_bit);
}  // namespace ox
