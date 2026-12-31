cmake_minimum_required(VERSION 3.25)
project(ox62 VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
add_compile_options(-Wall -Wextra -fstack-protector-strong)
include(GNUInstallDirs)

# Every build on GitHub runs the tests with this on, and one that fails can't be released.
option(OX62_CHECK_MEMORY "Stop at the first memory mistake (slower, not for the radio)" OFF)
if(OX62_CHECK_MEMORY)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

find_package(PkgConfig REQUIRED)
find_package(Threads REQUIRED)
pkg_check_modules(SYSTEMD REQUIRED IMPORTED_TARGET libsystemd)
find_package(nlohmann_json 3.11 REQUIRED)

option(OX62_TESTS "Build the tests" ON)
if(OX62_TESTS)
  enable_testing()
endif()
include(tests/test.cmake)

add_subdirectory(src/common)

# Each service has a folder of its own. To build only some of them: cmake -DOX62_ONLY="radio;settings"
set(OX62_ONLY "" CACHE STRING "Folders in src to build, or nothing for all of them")
file(GLOB services RELATIVE ${CMAKE_SOURCE_DIR}/src CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*/CMakeLists.txt)
foreach(file ${services})
  get_filename_component(name ${file} DIRECTORY)
  if(NOT name STREQUAL common AND (NOT OX62_ONLY OR name IN_LIST OX62_ONLY))
    add_subdirectory(src/${name})
  endif()
endforeach()

if(OX62_TESTS)
  add_subdirectory(tests)
endif()
