find_package(OpenSSL REQUIRED)
find_package(CURL REQUIRED)
find_package(SQLite3 REQUIRED)

add_library(ox62-stations-lib STATIC
  broadcasts.cpp calendar.cpp callsigns.cpp cb.cpp database.cpp find.cpp lists.cpp local.cpp names.cpp places.cpp sources.cpp
  special.cpp spots.cpp stations.cpp text.cpp timetable.cpp update.cpp)
target_link_libraries(ox62-stations-lib PUBLIC ox62-common SQLite::SQLite3 PRIVATE CURL::libcurl OpenSSL::Crypto)

add_executable(ox62-stations main.cpp)
target_link_libraries(ox62-stations PRIVATE ox62-stations-lib)
install(TARGETS ox62-stations RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ox62-stations.service DESTINATION lib/systemd/system)

# The lists themselves: tools/stations/README.md
set(tools ${CMAKE_SOURCE_DIR}/tools/stations)
file(GLOB kept_by_hand CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/data/stations/*.csv
  ${CMAKE_SOURCE_DIR}/data/stations/priyom/*.csv)
set(OX62_STATION_INPUTS "" CACHE PATH "The folder that tools/stations/fetch.sh filled, to make stations.db and towns.db from")
if(OX62_STATION_INPUTS)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  file(GLOB downloaded CONFIGURE_DEPENDS ${OX62_STATION_INPUTS}/*)
  set(lists ${CMAKE_CURRENT_BINARY_DIR}/lists/stations.db ${CMAKE_CURRENT_BINARY_DIR}/lists/towns.db)
  add_custom_command(OUTPUT ${lists}
    COMMAND ${Python3_EXECUTABLE} -I ${tools}/make_stations.py ${OX62_STATION_INPUTS} ${CMAKE_CURRENT_BINARY_DIR}/lists
    DEPENDS ${tools}/make_stations.py ${kept_by_hand} ${downloaded}
    COMMENT "Making the station lists")
  add_custom_target(station-lists ALL DEPENDS ${lists})
  install(FILES ${lists} DESTINATION ${CMAKE_INSTALL_DATADIR}/ox62)
  # The number stations' own licence, when they are in the list.
  install(FILES ${CMAKE_SOURCE_DIR}/data/stations/priyom/LICENSE.txt OPTIONAL
    DESTINATION ${CMAKE_INSTALL_DATADIR}/ox62/licences RENAME LICENSE-Priyom-CC-BY-NC-SA-4.0.txt)
endif()

# The tests' own lists: a few invented stations, put through the script that makes the real ones.
if(OX62_TESTS)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  set(test_lists ${CMAKE_CURRENT_BINARY_DIR}/test-lists)
  add_custom_command(OUTPUT ${test_lists}/stations.db
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/test_lists.py ${test_lists}
    DEPENDS test_lists.py ${tools}/make_stations.py ${kept_by_hand}
    COMMENT "Making the lists for the tests")
  add_custom_target(stations-test-lists DEPENDS ${test_lists}/stations.db)
  add_test(NAME stations_make_list_test COMMAND ${Python3_EXECUTABLE} -I ${tools}/make_list_test.py)
  add_test(NAME stations_without_priyom_test COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/test_lists.py --without-priyom)
  add_test(NAME stations_make_stations_test COMMAND ${Python3_EXECUTABLE} -I ${tools}/make_stations_test.py)
endif()
ox62_test(stations_calendar_test calendar_test.cpp LIBRARIES ox62-stations-lib)
ox62_test(stations_cb_test cb_test.cpp LIBRARIES ox62-stations-lib)
ox62_test(stations_answers_test answers_test.cpp LIBRARIES ox62-stations-lib)
ox62_test(stations_update_test update_test.cpp LIBRARIES ox62-stations-lib)
ox62_test(stations_service_test service_test.cpp LIBRARIES ox62-stations-lib)
if(OX62_TESTS)
  foreach(test stations_answers_test stations_update_test stations_service_test)
    target_compile_definitions(${test} PRIVATE TEST_LISTS="${test_lists}")
    add_dependencies(${test} stations-test-lists)
  endforeach()
  target_compile_definitions(stations_update_test PRIVATE TOOLS="${tools}" MAKE_KEY="${CMAKE_SOURCE_DIR}/os/keys/make-key.sh")
  target_compile_definitions(stations_service_test PRIVATE OX62_STATIONS="$<TARGET_FILE:ox62-stations>")
  add_dependencies(stations_service_test ox62-stations)
endif()
