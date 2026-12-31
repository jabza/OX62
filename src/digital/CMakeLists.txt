add_library(ox62-digital-parts STATIC
  asker.cpp borrow.cpp child.cpp digital.cpp digital_doors.cpp digital_sending.cpp ears.cpp kept.cpp modes.cpp on_air.cpp turn_clock.cpp worker.cpp)
target_link_libraries(ox62-digital-parts PUBLIC ox62-common-sound)

# Each adds its own sources and tests.
add_subdirectory(turns)
add_subdirectory(contacts)
add_subdirectory(text)
add_subdirectory(pictures)

add_executable(ox62-digital main.cpp)
target_link_libraries(ox62-digital PRIVATE ox62-digital-parts)
if(OX62_TESTS)
  add_library(ox62-digital-tone STATIC tests/tone.cpp)
  target_link_libraries(ox62-digital-tone PUBLIC ox62-digital-parts)
  target_link_libraries(ox62-digital PRIVATE ox62-digital-tone)
  target_compile_definitions(ox62-digital PRIVATE OX62_TEST_MODE)
endif()

install(TARGETS ox62-digital RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ox62-digital.service DESTINATION lib/systemd/system)

ox62_test(digital_time_test tests/time_test.cpp LIBRARIES ox62-digital-parts)
ox62_test(digital_work_test tests/work_test.cpp LIBRARIES ox62-digital-parts)
ox62_pipewire_test(digital_air_test tests/air_test.cpp LIBRARIES ox62-digital-parts)
ox62_pipewire_test(digital_service_test tests/service_test.cpp LIBRARIES ox62-digital-tone)
if(OX62_TESTS)
  add_test(NAME digital_borders_test COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/borders_test.sh ${CMAKE_SOURCE_DIR})
endif()
