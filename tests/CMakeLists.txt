# ox62_test(NAME source... LIBRARIES library...): a test that runs with a D-Bus and a data folder of its own
function(ox62_test name)
  cmake_parse_arguments(T "" "" "LIBRARIES" ${ARGN})
  add_executable(${name} ${T_UNPARSED_ARGUMENTS})
  target_link_libraries(${name} PRIVATE ox62-common ${T_LIBRARIES})
  add_test(NAME ${name} COMMAND ${CMAKE_SOURCE_DIR}/tests/with-bus.sh $<TARGET_FILE:${name}>)
  set_tests_properties(${name} PROPERTIES TIMEOUT 60)
endfunction()

ox62_test(common_test common_test.cpp)
