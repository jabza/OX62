pkg_check_modules(CURL REQUIRED IMPORTED_TARGET libcurl)

add_library(ox62-online-parts STATIC
  borrow.cpp clock.cpp countries.cpp hostile.cpp online.cpp store.cpp worker.cpp
  fetch/address.cpp fetch/fetcher.cpp fetch/sites.cpp fetch/transfer.cpp
  sky/sky.cpp sky/sun.cpp sky/voacap.cpp)
target_link_libraries(ox62-online-parts PUBLIC ox62-common PRIVATE PkgConfig::CURL)
# The sites are told which version asks, and nothing else about the radio or the person.
target_compile_definitions(ox62-online-parts PRIVATE OX62_VERSION="${PROJECT_VERSION}")

# A pretend site for the tests, which never ask a real one.
if(OX62_TESTS)
  add_library(ox62-online-pretend STATIC tests/site.cpp)
  target_link_libraries(ox62-online-pretend PUBLIC ox62-online-parts)
  target_include_directories(ox62-online-pretend INTERFACE ${CMAKE_SOURCE_DIR}/src)
endif()

# Each adds its own files to the library, and has its own tests.
add_subdirectory(activity)
add_subdirectory(bands)
add_subdirectory(explore)
add_subdirectory(flights)
add_subdirectory(logbook)
add_subdirectory(psk)
add_subdirectory(weather)

add_executable(ox62-online main.cpp)
target_link_libraries(ox62-online PRIVATE ox62-online-parts)
if(OX62_TESTS)
  target_compile_definitions(ox62-online PRIVATE OX62_TEST_MODE)
endif()
install(TARGETS ox62-online RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ox62-online.service DESTINATION lib/systemd/system)

ox62_test(online_hostile_test tests/hostile_test.cpp LIBRARIES ox62-online-pretend)
ox62_test(online_fetch_test tests/fetch_test.cpp LIBRARIES ox62-online-pretend)
ox62_test(online_sky_test tests/sky_test.cpp LIBRARIES ox62-online-pretend)
ox62_test(online_service_test tests/service_test.cpp LIBRARIES ox62-online-pretend)
if(OX62_TESTS)
  target_compile_definitions(online_fetch_test PRIVATE OX62_VERSION="${PROJECT_VERSION}")
  target_compile_definitions(online_sky_test PRIVATE ANSWER="${CMAKE_CURRENT_SOURCE_DIR}/tests/voacap-answer.txt")
  target_compile_definitions(online_service_test PRIVATE OX62_ONLINE="$<TARGET_FILE:ox62-online>")
  add_dependencies(online_service_test ox62-online)
  add_test(NAME online_borders_test COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/borders_test.sh ${CMAKE_SOURCE_DIR})
endif()
