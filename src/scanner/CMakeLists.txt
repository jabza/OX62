add_library(ox62-scanner-parts STATIC
  around.cpp birdie_finder.cpp birdies.cpp cb_look.cpp engine.cpp heard.cpp hunt.cpp kept.cpp lists.cpp night.cpp
  noise.cpp noise_meter.cpp noise_walk.cpp picture.cpp receiver.cpp scan.cpp scanner.cpp watch_store.cpp watcher.cpp
  ../sound/wav.cpp)
target_link_libraries(ox62-scanner-parts PUBLIC ox62-common)

add_executable(ox62-scanner main.cpp)
target_link_libraries(ox62-scanner PRIVATE ox62-scanner-parts)

install(TARGETS ox62-scanner RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ox62-scanner.service DESTINATION lib/systemd/system)

ox62_test(scanner_engine_test tests/engine_test.cpp LIBRARIES ox62-scanner-parts)
ox62_test(scanner_lists_test tests/lists_test.cpp LIBRARIES ox62-scanner-parts)
ox62_test(scanner_birdies_test tests/birdies_test.cpp LIBRARIES ox62-scanner-parts)
ox62_test(scanner_noise_test tests/noise_test.cpp LIBRARIES ox62-scanner-parts)
ox62_test(scanner_cb_look_test tests/cb_look_test.cpp LIBRARIES ox62-scanner-parts)
ox62_test(scanner_night_test tests/night_test.cpp LIBRARIES ox62-scanner-parts)

# The whole service takes two minutes, so each part of it is a test of its own.
if(OX62_TESTS)
  add_executable(scanner_service_test tests/service_test.cpp)
  target_include_directories(scanner_service_test PRIVATE ${CMAKE_SOURCE_DIR}/tests)
  target_link_libraries(scanner_service_test PRIVATE ox62-scanner-parts)
  foreach(part a_scan listen_to_one the_big_knob other_lists while_it_sends the_chip_stops radio_starts_again
          who_opened_it_goes what_mcp_may channels birdies hunting measuring measured a_watch how_a_watch_ends
          somebody_else_has_it strange_questions the_end_of_a_search what_was_kept)
    add_test(NAME scanner_service-${part}
             COMMAND ${CMAKE_SOURCE_DIR}/tests/with-bus.sh $<TARGET_FILE:scanner_service_test> ${part})
    set_tests_properties(scanner_service-${part} PROPERTIES TIMEOUT 60)
  endforeach()
endif()
