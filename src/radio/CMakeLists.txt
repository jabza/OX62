add_library(ox62-radio-lib STATIC
  battery.cpp chip/calibration.cpp chip/key_guard.cpp chip/keyer.cpp chip/link.cpp chip/mic_keys.cpp chip/stream.cpp
  chip/wire.cpp chip/words.cpp filter.cpp guard.cpp meter.cpp place.cpp radio.cpp radio_chip.cpp radio_doors.cpp radio_state.cpp
  radio_wr12.cpp rules.cpp sending.cpp tuning.cpp wr12.cpp)
target_include_directories(ox62-radio-lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ox62-radio-lib PUBLIC ox62-common)

add_executable(ox62-radio main.cpp)
target_link_libraries(ox62-radio PRIVATE ox62-radio-lib)
install(TARGETS ox62-radio RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ox62-radio.service DESTINATION lib/systemd/system)

add_executable(ox62-chip-off chip_off.cpp)
target_link_libraries(ox62-chip-off PRIVATE ox62-radio-lib)
install(TARGETS ox62-chip-off RUNTIME DESTINATION lib/systemd/system-shutdown)

ox62_test(radio_words_test chip/words_test.cpp LIBRARIES ox62-radio-lib)
ox62_test(radio_stream_test chip/stream_test.cpp LIBRARIES ox62-radio-lib)
ox62_test(radio_calibration_test chip/calibration_test.cpp LIBRARIES ox62-radio-lib)
ox62_test(radio_rules_test rules_test.cpp LIBRARIES ox62-radio-lib)
ox62_test(radio_power_test power_test.cpp LIBRARIES ox62-radio-lib)
ox62_test(radio_tuning_test tuning_test.cpp LIBRARIES ox62-radio-lib)
ox62_test(radio_link_test chip/link_test.cpp LIBRARIES ox62-radio-lib)
ox62_test(radio_wr12_test wr12_test.cpp LIBRARIES ox62-radio-lib)
ox62_test(radio_service_test service_test.cpp LIBRARIES ox62-radio-lib)
ox62_test(radio_wr12_service_test wr12_service_test.cpp LIBRARIES ox62-radio-lib)
if(OX62_TESTS)
  foreach(test radio_service_test radio_wr12_service_test)
    target_compile_definitions(${test} PRIVATE OX62_RADIO="$<TARGET_FILE:ox62-radio>"
                               OX62_CHIP_OFF="$<TARGET_FILE:ox62-chip-off>"
                               OX62_SETTINGS="${CMAKE_SOURCE_DIR}/data/settings.json")
    add_dependencies(${test} ox62-radio ox62-chip-off)
  endforeach()
  # These take long because time has to pass in them, so their parts run next to each other.
  foreach(part "link press" "link table" "link spoiled" "service 1" "service 2" "service 3" "service 4"
               "service 5" "service 6" "service 7" "service 8" "wr12 1" "wr12 2" "wr12 3" "wr12_service 1"
               "wr12_service 2" "wr12_service 3" "wr12_service 4" "wr12_service 5" "wr12_service 6")
    string(REPLACE " " ";" part ${part})
    list(GET part 0 program)
    list(GET part 1 number)
    add_test(NAME radio_${program}_${number}_test
             COMMAND ${CMAKE_SOURCE_DIR}/tests/with-bus.sh $<TARGET_FILE:radio_${program}_test> ${number})
    set_tests_properties(radio_${program}_${number}_test PROPERTIES TIMEOUT 120)
  endforeach()
endif()
