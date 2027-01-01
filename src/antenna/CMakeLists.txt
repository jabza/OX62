add_library(ox62-antenna-parts STATIC
  antenna.cpp asker.cpp carrier.cpp kept.cpp places.cpp reading.cpp sweeping.cpp verdict.cpp)
target_link_libraries(ox62-antenna-parts PUBLIC ox62-common)

add_executable(ox62-antenna main.cpp)
target_link_libraries(ox62-antenna PRIVATE ox62-antenna-parts)

install(TARGETS ox62-antenna RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ox62-antenna.service DESTINATION lib/systemd/system)

ox62_test(antenna_reading_test tests/reading_test.cpp LIBRARIES ox62-antenna-parts)
ox62_test(antenna_places_test tests/places_test.cpp LIBRARIES ox62-antenna-parts)
ox62_test(antenna_verdict_test tests/verdict_test.cpp LIBRARIES ox62-antenna-parts)
ox62_test(antenna_service_test tests/service_test.cpp LIBRARIES ox62-antenna-parts)
ox62_test(antenna_ends_test tests/ends_test.cpp LIBRARIES ox62-antenna-parts)
ox62_test(antenna_faults_test tests/faults_test.cpp LIBRARIES ox62-antenna-parts)
if(OX62_TESTS)
  add_test(NAME antenna_borders_test COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/borders_test.sh ${CMAKE_SOURCE_DIR})
endif()
