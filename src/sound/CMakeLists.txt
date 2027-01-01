add_library(ox62-sound-parts STATIC
  dictation.cpp messages.cpp playback.cpp recordings.cpp sending.cpp service.cpp speaker.cpp speech.cpp tones.cpp
  watch_recorder.cpp wav.cpp wires.cpp)
target_link_libraries(ox62-sound-parts PUBLIC ox62-common-sound)

add_executable(ox62-sound main.cpp)
target_link_libraries(ox62-sound PRIVATE ox62-sound-parts)

install(TARGETS ox62-sound RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ox62-sound.service DESTINATION lib/systemd/system)

# ox62_sound_test(NAME source... LIBRARIES library...): a test with a PipeWire that can also start ox62-sound
function(ox62_sound_test name)
  if(NOT OX62_TESTS)
    return()
  endif()
  ox62_pipewire_test(${ARGV})
  target_compile_definitions(${name} PRIVATE OX62_SOUND="$<TARGET_FILE:ox62-sound>")
  add_dependencies(${name} ox62-sound)
endfunction()

ox62_sound_test(stream_test stream_test.cpp)
ox62_sound_test(sending_test sending_test.cpp pretend_radio.cpp LIBRARIES ox62-sound-parts)
ox62_sound_test(playing_test playing_test.cpp pretend_radio.cpp LIBRARIES ox62-sound-parts)
ox62_sound_test(watch_recorder_test watch_recorder_test.cpp pretend_radio.cpp LIBRARIES ox62-sound-parts)
ox62_test(sound_files_test files_test.cpp LIBRARIES ox62-sound-parts)
ox62_test(speaker_test speaker_test.cpp LIBRARIES ox62-sound-parts)
if(OX62_TESTS)
  add_test(NAME who_gets_in_test
           COMMAND ${CMAKE_SOURCE_DIR}/tests/with-bus.sh ${CMAKE_SOURCE_DIR}/system/pipewire/private.sh
                   ${CMAKE_SOURCE_DIR}/system/pipewire/who_test.sh ${CMAKE_SOURCE_DIR})
endif()
