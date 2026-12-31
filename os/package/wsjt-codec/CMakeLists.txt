# Builds wsjt-codec out of WSJT-X's source and nothing else of it. WSJT-X's own CMakeLists.txt wants Qt for that, so this
# one takes its place. Which files there are is still read from WSJT-X's list.
cmake_minimum_required(VERSION 3.25)
project(wsjt-codec LANGUAGES C CXX Fortran)
set(CMAKE_CXX_STANDARD 20)
include(CMake/Sources.cmake)
find_package(OpenMP REQUIRED COMPONENTS Fortran)
find_package(Threads REQUIRED)

file(WRITE ${CMAKE_BINARY_DIR}/wsjtx_config.h [[
#pragma once
#define PROJECT_VERSION_MAJOR 3
#define PROJECT_VERSION_MINOR 3
#define PROJECT_VERSION_PATCH 0
#define BUILD_TYPE_REVISION "-beta14"
#define WSJTX_DATA_DESTINATION "."
]])
file(WRITE ${CMAKE_BINARY_DIR}/scs_version.h "#define SCS_VERSION_STR \"\"\n")
include_directories(${CMAKE_BINARY_DIR} . lib lib/qra/q65)
add_compile_definitions(BIGSYM _GNU_SOURCE)

# The first of the three makes the compiler use NEON at all. The other two keep the order of every sum and every division
# as they are written, so that the messages stay the same. They belong together. Not for the linker: there the first one
# would round the tiniest numbers to nothing in the whole program.
set(maths -funsafe-math-optimizations -fno-associative-math -fno-reciprocal-math)
add_compile_options(-O3 ${maths} -fdata-sections -w)
add_compile_options("$<$<COMPILE_LANGUAGE:Fortran>:-funroll-loops;-fno-second-underscore;-fmax-array-constructor=2000000>")

add_library(wsjt STATIC ${wsjt_FSRCS} ${wsjt_CSRCS} ${wsjt_jtty_CXXSRCS} ${wspr_decoder_CSRCS} ${wsprd_decode_CSRCS}
  Ft8MtdDecodeScheduler.cpp lib/decoder_ipc_control.cpp lib/decoder_ipc_layout.cpp lib/ft8var/ft8_coarse_mutex.cpp)
target_link_libraries(wsjt PUBLIC OpenMP::OpenMP_Fortran Threads::Threads fftw3f_threads fftw3f m)

add_executable(wsjt-codec ${wsjt_codec_FSRCS} f77fftw.c)
target_compile_definitions(wsjt-codec PRIVATE JT9_PROGRAM_NAME="wsjt-codec")
target_link_libraries(wsjt-codec PRIVATE wsjt)
# Most of what the archive has is for modes that OX62 never asks for, and some of that reserves a lot of memory.
target_link_options(wsjt-codec PRIVATE -Wl,--gc-sections)
install(TARGETS wsjt-codec RUNTIME DESTINATION bin)
