# Display on pretend services, without a screen. Kept pictures are only compared on the software driver they were made
# with: a graphics chip draws some edges a little differently.
add_executable(ox62-display-parts parts.cpp)
target_link_libraries(ox62-display-parts PRIVATE ox62-display-lib)

set(limits TIMEOUT 300 TIMEOUT_SIGNAL_NAME SIGTERM TIMEOUT_SIGNAL_GRACE_PERIOD 20)
add_test(NAME display-screens
         COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/screen_test.py $<TARGET_FILE:ox62-display>
                 $<TARGET_FILE:ox62-display-parts>)
add_test(NAME display-pictures
         COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/pictures_test.py $<TARGET_FILE:ox62-display>
                 $<TARGET_FILE:ox62-display-parts> ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(display-screens PROPERTIES ${limits})
set_tests_properties(display-pictures PROPERTIES ${limits} TIMEOUT 900)
add_test(NAME display-around
         COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/around_test.py $<TARGET_FILE:ox62-display>
                 $<TARGET_FILE:ox62-display-parts>)
set_tests_properties(display-around PROPERTIES ${limits} TIMEOUT 600)
add_test(NAME display-logbook
         COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/logbook_test.py $<TARGET_FILE:ox62-display>
                 $<TARGET_FILE:ox62-display-parts>)
set_tests_properties(display-logbook PROPERTIES ${limits} TIMEOUT 900)
add_test(NAME display-broadcasts
         COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/broadcasts_test.py $<TARGET_FILE:ox62-display>
                 $<TARGET_FILE:ox62-display-parts>)
set_tests_properties(display-broadcasts PROPERTIES ${limits} TIMEOUT 600)
add_test(NAME display-main
         COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/main_test.py $<TARGET_FILE:ox62-display>
                 $<TARGET_FILE:ox62-display-parts>)
set_tests_properties(display-main PROPERTIES ${limits} TIMEOUT 600)
add_test(NAME display-settings
         COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/settings_test.py $<TARGET_FILE:ox62-display>
                 $<TARGET_FILE:ox62-display-parts>)
set_tests_properties(display-settings PROPERTIES ${limits} TIMEOUT 1200)
add_test(NAME display-wr12
         COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/wr12_test.py $<TARGET_FILE:ox62-display>
                 $<TARGET_FILE:ox62-display-parts>)
set_tests_properties(display-wr12 PROPERTIES ${limits})
add_test(NAME display-tough
         COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tough_test.py $<TARGET_FILE:ox62-display>
                 $<TARGET_FILE:ox62-display-parts>)
set_tests_properties(display-tough PROPERTIES ${limits})
add_test(NAME display-look COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/look_test.py $<TARGET_FILE:ox62-display>)
set_tests_properties(display-look PROPERTIES ${limits})
add_test(NAME display-neat COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/neat_test.py $<TARGET_FILE:ox62-display>)
set_tests_properties(display-neat PROPERTIES ${limits})
add_test(NAME display-neat-apps
         COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/neat_apps_test.py $<TARGET_FILE:ox62-display>)
set_tests_properties(display-neat-apps PROPERTIES ${limits})
add_test(NAME display-theme COMMAND ${CMAKE_SOURCE_DIR}/tools/display/make_theme.py --check)
