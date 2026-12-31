# ox62_test(NAME source... LIBRARIES library... IN program...): a test that runs with a D-Bus and a data folder of its
# own, and inside of the other programs if there are any
function(ox62_test name)
  if(NOT OX62_TESTS)
    return()
  endif()
  cmake_parse_arguments(T "" "" "LIBRARIES;IN" ${ARGN})
  add_executable(${name} ${T_UNPARSED_ARGUMENTS})
  target_include_directories(${name} PRIVATE ${CMAKE_SOURCE_DIR}/tests)
  target_link_libraries(${name} PRIVATE ox62-common ${T_LIBRARIES})
  add_test(NAME ${name} COMMAND ${CMAKE_SOURCE_DIR}/tests/with-bus.sh ${T_IN} $<TARGET_FILE:${name}>)
  set_tests_properties(${name} PROPERTIES TIMEOUT 60)
endfunction()

# ox62_pipewire_test(NAME source... LIBRARIES library...): one that also has a PipeWire of its own, set up as on the
# radio but with a pretend sound card
function(ox62_pipewire_test name)
  if(NOT OX62_TESTS)
    return()
  endif()
  set(private ${CMAKE_SOURCE_DIR}/system/pipewire/private.sh)
  ox62_test(${ARGV} IN ${private})
  target_compile_definitions(${name} PRIVATE OX62_PRIVATE_PIPEWIRE="${private}")
  target_link_libraries(${name} PRIVATE ox62-common-sound)
  set_tests_properties(${name} PROPERTIES TIMEOUT 120)
endfunction()
