# LVGL, exactly as its makers released it: fetched and checked, or from a folder.
set(LVGL_DIR "" CACHE PATH "Folder with LVGL 9.6.1, or nothing to fetch it")
if(NOT LVGL_DIR)
  include(FetchContent)
  FetchContent_Declare(lvgl_source
    URL https://github.com/lvgl/lvgl/archive/refs/tags/v9.6.1.tar.gz
    URL_HASH SHA256=5ceff62b9d773b9c7b6e4f5ff062433c38283a5cc902ebff31dcc8ff19d9d7b8
    SOURCE_SUBDIR none)  # only the files: it's added below, with our choices
  FetchContent_MakeAvailable(lvgl_source)
  set(LVGL_DIR ${lvgl_source_SOURCE_DIR})
endif()
set(LV_BUILD_CONF_PATH ${CMAKE_CURRENT_SOURCE_DIR}/lvgl/lv_conf.h CACHE FILEPATH "" FORCE)
foreach(part BUILD_EXAMPLES BUILD_DEMOS USE_THORVG USE_THORVG_INTERNAL)
  set(CONFIG_LV_${part} OFF CACHE BOOL "" FORCE)
endforeach()
# Inside Display, also when Buildroot asks for shared libraries: nobody would install this one.
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory(${LVGL_DIR} ${CMAKE_CURRENT_BINARY_DIR}/lvgl EXCLUDE_FROM_ALL SYSTEM)

pkg_check_modules(SCREEN REQUIRED IMPORTED_TARGET egl glesv2 gbm libdrm)
pkg_check_modules(PNG REQUIRED IMPORTED_TARGET libpng)
pkg_check_modules(XKB REQUIRED IMPORTED_TARGET xkbcommon)
pkg_check_modules(SDL IMPORTED_TARGET sdl2)

file(GLOB fonts CONFIGURE_DEPENDS fonts/*.c)
add_library(ox62-display-lib STATIC ${fonts}
  ${LVGL_DIR}/src/libs/qrcode/qrcodegen.c jobs.cpp screens/bluetooth.cpp screens/care.cpp screens/first_set_up.cpp
  screens/hotspot_code.cpp screens/licences.cpp screens/look_words.cpp screens/networks.cpp screens/setting_actions.cpp
  screens/setting_rows.cpp screens/setting_values.cpp screens/settings.cpp screens/settings_file.cpp
  screens/settings_lists.cpp screens/usb_key.cpp
  around.cpp bar.cpp buttons.cpp cards.cpp coast.cpp coast_near.cpp contact_form.cpp control.cpp display.cpp door.cpp draw.cpp filter_knob.cpp flags.cpp frame.cpp
  gl.cpp glide.cpp graph.cpp growing_text.cpp hand_mic.cpp icons.cpp input_radio.cpp keys.cpp knob_jobs.cpp list.cpp long_look.cpp look.cpp map.cpp marks.cpp memory_steps.cpp moment.cpp morse_box.cpp moving_line.cpp picture_box.cpp picture_note.cpp pictures.cpp plates.cpp
  radio_keys.cpp rows.cpp screen.cpp services.cpp signals.cpp signals_look.cpp sound_view.cpp strongest.cpp talk.cpp text_entry.cpp theme.cpp tokens.cpp top.cpp town_entry.cpp traces.cpp
  tuning.cpp typing.cpp ui.cpp volume.cpp waterfall.cpp window_file.cpp window_panel.cpp words.cpp
  screens/apps_menu.cpp screens/around_text.cpp screens/broadcast_lines.cpp screens/broadcasts.cpp screens/find_town.cpp screens/keyboard.cpp screens/logbook.cpp screens/logbook_contacts.cpp screens/logbook_entries.cpp screens/logbook_entry.cpp
  screens/logbook_heard.cpp screens/logbook_pictures.cpp screens/logbook_recordings.cpp screens/logbook_sites.cpp
  screens/main_rows.cpp screens/main_screen.cpp screens/memories.cpp screens/number_pad.cpp screens/message_row.cpp screens/playback.cpp screens/save_memory.cpp
  left_alone.cpp their_call.cpp notices.cpp rain.cpp screens/app_here.cpp screens/message.cpp)
target_include_directories(ox62-display-lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(ox62-display-lib PRIVATE LV_LVGL_H_INCLUDE_SIMPLE)
# Only this one part of LVGL's square codes: the hotspot's is drawn by us.
set_source_files_properties(${LVGL_DIR}/src/libs/qrcode/qrcodegen.c PROPERTIES
  COMPILE_DEFINITIONS LV_USE_QRCODE=1 COMPILE_OPTIONS -w)
# What a part shows is written with only the fields that matter: {.title = ..., .status = ...}
target_compile_options(ox62-display-lib PUBLIC -Wno-missing-field-initializers)
# Keyboards, and the command line in the Terminal app.
if(OX62_ONLY AND NOT terminal IN_LIST OX62_ONLY)
  add_subdirectory(../terminal ${CMAKE_BINARY_DIR}/src/terminal)
endif()
target_link_libraries(ox62-display-lib PUBLIC ox62-common-sound ox62-terminal-lib lvgl PkgConfig::SCREEN PkgConfig::PNG PkgConfig::XKB)
# The radio has no SDL. A computer does, and gets a window.
if(SDL_FOUND)
  target_sources(ox62-display-lib PRIVATE window_computer.cpp)
  target_compile_definitions(ox62-display-lib PRIVATE OX62_WITH_SDL)
  target_link_libraries(ox62-display-lib PUBLIC PkgConfig::SDL)
endif()

ox62_test(around_test around_test.cpp LIBRARIES ox62-display-lib)
ox62_test(their_call_test their_call_test.cpp LIBRARIES ox62-display-lib)

ox62_test(rain_test rain_test.cpp LIBRARIES ox62-display-lib)

add_executable(ox62-display main.cpp)
target_link_libraries(ox62-display PRIVATE ox62-display-lib)
install(TARGETS ox62-display RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ox62-display.service ox62-display-video.socket DESTINATION lib/systemd/system)
install(FILES 70-ox62-display.rules DESTINATION lib/udev/rules.d)
install(FILES ${CMAKE_SOURCE_DIR}/data/flags.png DESTINATION ${CMAKE_INSTALL_DATADIR}/ox62)
# These go with the program: its fonts, its icons and LVGL.
file(GLOB licences ${CMAKE_SOURCE_DIR}/tools/display/*/LICENSE-*.txt)
install(FILES ${licences} DESTINATION ${CMAKE_INSTALL_DATADIR}/ox62/licences)
install(FILES ${LVGL_DIR}/LICENCE.txt DESTINATION ${CMAKE_INSTALL_DATADIR}/ox62/licences RENAME LICENSE-LVGL-MIT.txt)
install(FILES ${LVGL_DIR}/src/libs/qrcode/LICENSE.txt DESTINATION ${CMAKE_INSTALL_DATADIR}/ox62/licences
        RENAME LICENSE-qrcodegen-MIT.txt)
install(FILES ${CMAKE_SOURCE_DIR}/LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/ox62/licences RENAME LICENSE-OX62-GPL-3.txt)
# And these with everything else that is in the system: list.txt names all of it.
install(DIRECTORY ${CMAKE_SOURCE_DIR}/licences/ DESTINATION ${CMAKE_INSTALL_DATADIR}/ox62/licences
        FILES_MATCHING PATTERN "LICENSE-*.txt" PATTERN "list.txt")
