# Builds voacapl, the forecast of how strongly a far station is heard, and nothing else of its source. Its own
# build is made by autotools, for three programs and a folder in everybody's home. Which files there are is
# still read from its lists.
cmake_minimum_required(VERSION 3.25)
project(voacapl LANGUAGES Fortran)

# It was written for compilers that took a backslash for a letter and wrote no "-0".
add_compile_options(-O2 -w -std=legacy -fno-backslash -fno-sign-zero -ffixed-line-length-none)
set(CMAKE_Fortran_MODULE_DIRECTORY ${CMAKE_BINARY_DIR})
include_directories(${CMAKE_BINARY_DIR})

# The files that a part's own list names.
function(files_of part result)
  file(READ src/${part}/Makefile.am list)
  string(REGEX MATCHALL "[A-Za-z0-9_]+\\.for" files "${list}")
  list(TRANSFORM files PREPEND src/${part}/)
  set(${result} ${files} PARENT_SCOPE)
endfunction()

# Libraries, as in its own build: some names are in more than one of them, and then the first counts.
foreach(part hfmufesw voa_lib wp10dwin)
  files_of(${part} files)
  add_library(${part} STATIC ${files})
  add_dependencies(${part} modules)
endforeach()
add_library(modules OBJECT src/modules/voacapl_defs.for src/modules/crun_directory.f95 src/modules/cversn.f95)
files_of(voacapw files)
add_executable(voacapl ${files})
foreach(part modules voacapl)
  target_compile_definitions(${part} PRIVATE VERSION="0.7.7")
  target_compile_options(${part} PRIVATE -cpp)
endforeach()
target_link_libraries(voacapl PRIVATE modules hfmufesw voa_lib wp10dwin voa_lib)
install(TARGETS voacapl RUNTIME DESTINATION bin)
