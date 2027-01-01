cmake_minimum_required(VERSION 3.25)
# This folder alone: cmake -S src/morse -B build
if(NOT TARGET ox62-common)
  project(ox62-morse LANGUAGES C CXX)
  set(CMAKE_CXX_STANDARD 20)
  if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
  endif()
  add_compile_options(-Wall -Wextra)
  find_package(Threads REQUIRED)
  include(GNUInstallDirs)
  add_library(ox62-common STATIC ../common/morse.cpp)
  target_include_directories(ox62-common PUBLIC ..)
  target_link_libraries(ox62-common PUBLIC Threads::Threads)
  option(OX62_TESTS "Build the tests" ON)
  enable_testing()
endif()

# DeepCW: only the network itself may take liberties with its numbers.
add_library(ox62-deepcw STATIC deepcw/deepcw_model.c deepcw/deepcw_stream.c)
target_include_directories(ox62-deepcw SYSTEM PUBLIC deepcw)
target_compile_options(ox62-deepcw PRIVATE -w)
set_source_files_properties(deepcw/deepcw_model.c PROPERTIES COMPILE_OPTIONS "-O3;-ffast-math")
target_link_libraries(ox62-deepcw PUBLIC m)

# What reads Morse from sound. The service is built on it.
add_library(ox62-morse-lib STATIC callsigns.cpp deepcw_reader.cpp finder.cpp guard.cpp read_along.cpp read_along_thread.cpp)
target_link_libraries(ox62-morse-lib PUBLIC ox62-common PRIVATE ox62-deepcw)

install(FILES deepcw/narrow.bin DESTINATION ${CMAKE_INSTALL_DATADIR}/ox62 RENAME morse-narrow.bin)
install(FILES deepcw/LICENSE-deepcw-MIT.txt DESTINATION ${CMAKE_INSTALL_DATADIR}/ox62/licences)

if(OX62_TESTS)
  add_executable(callsigns_test callsigns_test.cpp)
  target_include_directories(callsigns_test PRIVATE ../../tests)
  target_link_libraries(callsigns_test PRIVATE ox62-morse-lib)
  add_test(NAME callsigns_test COMMAND callsigns_test)
  add_executable(read_along_test read_along_test.cpp)
  target_include_directories(read_along_test PRIVATE ../../tests)
  target_link_libraries(read_along_test PRIVATE ox62-morse-lib)
  add_test(NAME read_along_test COMMAND read_along_test ${CMAKE_CURRENT_SOURCE_DIR}/deepcw/narrow.bin)
  set_tests_properties(read_along_test PROPERTIES TIMEOUT 600)
endif()
if(NOT TARGET ox62-common-sound)
  return()  # the reader alone
endif()

# Everything of the service but main(). A contact is kept and saved as in Digital modes, by the same code.
add_library(ox62-morse-parts STATIC borrow.cpp chat.cpp contact.cpp hearing.cpp kept.cpp key_timing.cpp lesson.cpp notes.cpp outgoing.cpp own_key.cpp
  pitch.cpp plain_english.cpp practice.cpp scores.cpp service.cpp transcript.cpp
  ../digital/asker.cpp ../digital/turn_clock.cpp ../digital/contacts/callsign.cpp ../digital/contacts/known.cpp
  ../digital/contacts/logging.cpp ../digital/contacts/pages.cpp ../digital/contacts/people.cpp
  ../digital/contacts/running.cpp ../digital/contacts/wording.cpp)
target_link_libraries(ox62-morse-parts PUBLIC ox62-morse-lib ox62-common-sound)

add_executable(ox62-morse main.cpp)
target_link_libraries(ox62-morse PRIVATE ox62-morse-parts)
# For trying it on a computer: tests/run-here.sh takes its data from there.
configure_file(deepcw/narrow.bin ${CMAKE_BINARY_DIR}/data/morse-narrow.bin COPYONLY)

install(TARGETS ox62-morse RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ox62-morse.service DESTINATION lib/systemd/system)
install(FILES ${CMAKE_SOURCE_DIR}/data/morse-words.json DESTINATION ${CMAKE_INSTALL_DATADIR}/ox62)

ox62_test(morse_key_test tests/key_test.cpp LIBRARIES ox62-morse-parts)
ox62_test(morse_text_test tests/text_test.cpp LIBRARIES ox62-morse-parts)
ox62_test(morse_lesson_test tests/lesson_test.cpp LIBRARIES ox62-morse-parts)
if(OX62_TESTS)
  target_compile_definitions(morse_text_test PRIVATE WORDS="${CMAKE_SOURCE_DIR}/data/morse-words.json")
endif()

# The whole service. Morse takes the time it takes, so each part is a test of its own.
ox62_pipewire_test(morse_chat_test tests/chat_test.cpp LIBRARIES ox62-morse-parts)
ox62_pipewire_test(morse_practice_test tests/practice_test.cpp LIBRARIES ox62-morse-parts)
function(morse_part test part)
  add_test(NAME morse_${test}_${part}
           COMMAND ${CMAKE_SOURCE_DIR}/tests/with-bus.sh ${CMAKE_SOURCE_DIR}/system/pipewire/private.sh
                   $<TARGET_FILE:morse_${test}_test> ${part})
  set_tests_properties(morse_${test}_${part} PROPERTIES TIMEOUT 120)
endfunction()
if(OX62_TESTS)
  foreach(test morse_chat_test morse_practice_test)
    target_compile_definitions(${test} PRIVATE NARROW="${CMAKE_CURRENT_SOURCE_DIR}/deepcw/narrow.bin"
                               WORDS="${CMAKE_SOURCE_DIR}/data/morse-words.json")
  endforeach()
  foreach(part above below lining_up too_far somebody_else by_hand main_screen comes_back)
    morse_part(chat ${part})
  endforeach()
  foreach(part a_straight_key waits_for_the_speaker)
    morse_part(practice ${part})
  endforeach()
endif()
