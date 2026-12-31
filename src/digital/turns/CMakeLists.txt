# JS8Core, with our few changes from os/package/js8core.
set(JS8CORE_DIR "" CACHE PATH "Folder with JS8Core and our changes, or nothing to fetch it")
if(NOT JS8CORE_DIR)
  include(FetchContent)
  FetchContent_Declare(js8core_source
    URL https://github.com/JS8Call-improved/JS8Core/archive/f609849cbd3ae27e2e9b1223a6668e458556baa6.tar.gz
    URL_HASH SHA256=f51065a3de277de1d88a6e3cc8926c4812afb02bb600f0163b3ba86e84ac5fcd
    PATCH_COMMAND sh -c "cat ${CMAKE_SOURCE_DIR}/os/package/js8core/*.patch | patch -s -p1 --fuzz=0"
    SOURCE_SUBDIR none)  # only the files: its own build has much that isn't needed here
  FetchContent_MakeAvailable(js8core_source)
  set(JS8CORE_DIR ${js8core_source_SOURCE_DIR})
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(FFTW REQUIRED IMPORTED_TARGET fftw3f)
file(GLOB js8core ${JS8CORE_DIR}/src/decoder/*.cpp ${JS8CORE_DIR}/src/protocol/*.cpp)
add_library(ox62-js8core STATIC EXCLUDE_FROM_ALL ${js8core} ${JS8CORE_DIR}/src/dsp/flatten.cpp ${JS8CORE_DIR}/src/version.cpp)
target_include_directories(ox62-js8core SYSTEM PUBLIC ${JS8CORE_DIR}/include PRIVATE
  ${JS8CORE_DIR} ${JS8CORE_DIR}/src ${JS8CORE_DIR}/vendor ${JS8CORE_DIR}/vendor/Eigen)
# How fast it is depends on these, and what it finds doesn't.
target_compile_options(ox62-js8core PRIVATE -O3 -fcx-limited-range -fno-math-errno -w)
target_compile_definitions(ox62-js8core PRIVATE JS8CORE_FFTW)
target_link_libraries(ox62-js8core PUBLIC PkgConfig::FFTW)

target_sources(ox62-digital-parts PRIVATE
  part.cpp places.cpp turn_cutter.cpp quiet.cpp neighbours.cpp beacon.cpp spots.cpp
  codec.cpp stretch.cpp wsjt_reader.cpp wsjt_sender.cpp js8_text.cpp js8_reader.cpp js8_sender.cpp)
target_link_libraries(ox62-digital-parts PRIVATE ox62-js8core)
install(FILES ${JS8CORE_DIR}/LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/ox62/licences RENAME LICENSE-JS8Core-MIT.txt)

ox62_test(digital_turns_pieces_test tests/pieces_test.cpp LIBRARIES ox62-digital-parts)
ox62_test(digital_codec_test tests/codec_test.cpp LIBRARIES ox62-digital-parts)
ox62_test(digital_js8_test tests/js8_test.cpp LIBRARIES ox62-digital-parts)
set(OX62_WSJT_CODEC "" CACHE PATH "Folder with the real wsjt-codec (tools/decoders/wsjt-codec.sh), for its test")
ox62_test(digital_wsjt_test tests/wsjt_test.cpp LIBRARIES ox62-digital-parts)
ox62_pipewire_test(digital_turns_test tests/part_test.cpp LIBRARIES ox62-digital-parts)
if(OX62_TESTS)
  add_executable(ox62-pretend-codec tests/pretend_codec.cpp)
  target_link_libraries(ox62-pretend-codec PRIVATE ox62-common)
  set_target_properties(ox62-pretend-codec PROPERTIES
    OUTPUT_NAME wsjt-codec RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/pretend)
  set_tests_properties(digital_codec_test digital_turns_test PROPERTIES
    ENVIRONMENT OX62_DECODERS=${CMAKE_CURRENT_BINARY_DIR}/pretend)
  set_tests_properties(digital_wsjt_test PROPERTIES
    ENVIRONMENT OX62_DECODERS=${OX62_WSJT_CODEC} SKIP_RETURN_CODE 77)
endif()
