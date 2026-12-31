pkg_check_modules(CURL REQUIRED IMPORTED_TARGET libcurl)
pkg_check_modules(ZLIB REQUIRED IMPORTED_TARGET zlib)
pkg_check_modules(CRYPTO REQUIRED IMPORTED_TARGET libcrypto)

add_library(ox62-system-parts STATIC
  address.cpp agent.cpp backup.cpp bluetooth.cpp bootloader.cpp clock.cpp faults.cpp fetch.cpp files.cpp firmware.cpp
  gps.cpp health.cpp hotspot.cpp kept.cpp network.cpp networks.cpp nmea.cpp places.cpp privacy.cpp remote.cpp reset.cpp
  sleep.cpp ssh.cpp stick.cpp system.cpp tar.cpp trial.cpp tunnel.cpp units.cpp updates.cpp usb.cpp wifi.cpp xgf.cpp)
target_link_libraries(ox62-system-parts PUBLIC ox62-common PkgConfig::CURL PkgConfig::ZLIB PkgConfig::CRYPTO)
target_compile_definitions(ox62-system-parts PUBLIC OX62_VERSION="${PROJECT_VERSION}")

add_executable(ox62-system main.cpp)
target_link_libraries(ox62-system PRIVATE ox62-system-parts)
install(TARGETS ox62-system RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ox62-system.service factory-reset.service fault-report@.service DESTINATION lib/systemd/system)

if(OX62_TESTS)
  add_library(ox62-system-fakes STATIC
    tests/fake.cpp tests/fake_network.cpp tests/fake_others.cpp tests/radio.cpp)
  target_link_libraries(ox62-system-fakes PUBLIC ox62-system-parts util)
endif()
foreach(name backup bluetooth care clock firmware network system updates)
  ox62_test(system_${name}_test tests/${name}_test.cpp LIBRARIES ox62-system-fakes)
endforeach()
if(OX62_TESTS)
  add_test(NAME system_units_test COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/units_test.sh ${CMAKE_SOURCE_DIR}/src)
endif()

add_subdirectory(${CMAKE_SOURCE_DIR}/system ${CMAKE_BINARY_DIR}/system)
