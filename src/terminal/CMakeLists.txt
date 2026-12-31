cmake_minimum_required(VERSION 3.25)
# This folder alone: cmake -S src/terminal -B build
if(NOT TARGET ox62-common)
  project(ox62-terminal LANGUAGES C CXX)
  set(CMAKE_CXX_STANDARD 20)
  add_compile_options(-Wall -Wextra)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SYSTEMD REQUIRED IMPORTED_TARGET libsystemd)
  include(GNUInstallDirs)
  add_library(ox62-common STATIC ../common/log.cpp ../common/loop.cpp ../common/paths.cpp)
  target_include_directories(ox62-common PUBLIC ..)
  target_link_libraries(ox62-common PUBLIC PkgConfig::SYSTEMD)
  option(OX62_TESTS "Build the tests" ON)
  enable_testing()
endif()

# libtsm, exactly as its makers released it: fetched and checked, or from a folder.
set(LIBTSM_DIR "" CACHE PATH "Folder with libtsm 4.8.1, or nothing to fetch it")
if(NOT LIBTSM_DIR)
  include(FetchContent)
  FetchContent_Declare(libtsm_source
    URL https://github.com/kmscon/libtsm/archive/refs/tags/v4.8.1.tar.gz
    URL_HASH SHA256=575e5da39c7fb90f6f40f4978cd4405e973401edac98160524fcb810ee82719c
    SOURCE_SUBDIR none)  # only the files: it's built below
  FetchContent_MakeAvailable(libtsm_source)
  set(LIBTSM_DIR ${libtsm_source_SOURCE_DIR})
endif()
# libtsm.patch says what we change, and why.
set(tsm ${CMAKE_CURRENT_BINARY_DIR}/libtsm)
file(REMOVE_RECURSE ${tsm})
file(COPY ${LIBTSM_DIR}/src ${LIBTSM_DIR}/external DESTINATION ${tsm})
execute_process(COMMAND patch -s -p1 --fuzz=0 -i ${CMAKE_CURRENT_SOURCE_DIR}/libtsm.patch
  WORKING_DIRECTORY ${tsm} COMMAND_ERROR_IS_FATAL ANY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS libtsm.patch)
add_library(ox62-tsm STATIC ${tsm}/src/tsm/tsm-render.c ${tsm}/src/tsm/tsm-screen.c ${tsm}/src/tsm/tsm-selection.c
  ${tsm}/src/tsm/tsm-unicode.c ${tsm}/src/tsm/tsm-vte-charsets.c ${tsm}/src/tsm/tsm-vte.c ${tsm}/src/shared/shl-htable.c
  ${tsm}/external/wcwidth/wcwidth.c)
target_include_directories(ox62-tsm SYSTEM PUBLIC ${tsm}/src/tsm PRIVATE ${tsm}/src/shared ${tsm}/external ${tsm}/external/wcwidth)
target_compile_definitions(ox62-tsm PRIVATE _GNU_SOURCE)
target_compile_options(ox62-tsm PRIVATE -std=gnu99 -fno-strict-aliasing -w
  -funsigned-char)  # as it always is on the radio's processor

pkg_check_modules(XKB REQUIRED IMPORTED_TARGET xkbcommon)
add_library(ox62-terminal-lib STATIC dead_keys.cpp terminal.cpp)
target_link_libraries(ox62-terminal-lib PUBLIC ox62-common PkgConfig::XKB PRIVATE ox62-tsm)

add_executable(terminal-shell shell.cpp)
install(TARGETS terminal-shell RUNTIME DESTINATION lib/ox62)
install(FILES terminal.socket terminal.slice terminal@.service DESTINATION lib/systemd/system)
install(FILES profile.sh DESTINATION ${CMAKE_INSTALL_FULL_SYSCONFDIR}/profile.d RENAME ox62.sh)
install(FILES ${LIBTSM_DIR}/COPYING DESTINATION ${CMAKE_INSTALL_DATADIR}/ox62/licences RENAME LICENSE-libtsm-MIT.txt)

if(OX62_TESTS)
  foreach(test noise_test terminal_test)
    add_executable(${test} ${test}.cpp)
    target_include_directories(${test} PRIVATE ../../tests)
    target_link_libraries(${test} PRIVATE ox62-terminal-lib)
  endforeach()
  add_test(NAME terminal_noise_test COMMAND noise_test)
  add_test(NAME terminal_test COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/terminal_test.sh $<TARGET_FILE:terminal_test>
                                      $<TARGET_FILE:terminal-shell>)
  add_test(NAME terminal_units_test COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/units_test.sh $<TARGET_FILE:terminal_test>
                                            $<TARGET_FILE:terminal-shell>)
  set_tests_properties(terminal_noise_test terminal_test terminal_units_test PROPERTIES TIMEOUT 120)
  set_tests_properties(terminal_units_test PROPERTIES SKIP_RETURN_CODE 77)
endif()
