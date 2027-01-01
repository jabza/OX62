add_library(ox62-common STATIC bands.cpp base64.cpp bus.cpp clock.cpp geo.cpp log.cpp loop.cpp morse.cpp paths.cpp references.cpp releases.cpp ring.cpp settings.cpp text.cpp who.cpp)
target_include_directories(ox62-common PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(ox62-common PUBLIC PkgConfig::SYSTEMD nlohmann_json::nlohmann_json Threads::Threads)

set(OX62_REPOSITORY "$ENV{GITHUB_REPOSITORY}" CACHE STRING "owner/name on GitHub, where the updates are")
set_source_files_properties(releases.cpp PROPERTIES COMPILE_DEFINITIONS "OX62_REPOSITORY=\"${OX62_REPOSITORY}\"")

# GCC 13 warns about its own <regex> with the memory checks on.
set_source_files_properties(references.cpp PROPERTIES COMPILE_OPTIONS -Wno-maybe-uninitialized)

# Apart, so that only the programs that use sound need PipeWire.
pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)
add_library(ox62-common-sound STATIC sound.cpp)
target_link_libraries(ox62-common-sound PUBLIC ox62-common PkgConfig::PIPEWIRE)

ox62_test(common_test common_test.cpp settings_test.cpp)
ox62_test(clock_test clock_test.cpp)
if(OX62_TESTS)
  target_compile_definitions(clock_test PRIVATE OX62_SOURCE="${CMAKE_SOURCE_DIR}/src")
endif()
ox62_test(geo_test geo_test.cpp)
ox62_test(references_test references_test.cpp)
ox62_test(bands_test bands_test.cpp)
ox62_test(base64_test base64_test.cpp)
ox62_test(morse_test morse_test.cpp)
ox62_pipewire_test(common_sound_test sound_test.cpp)
