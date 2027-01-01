# The pretend radio's own tests, and the services together on it. Each part of those has a radio of its own, so they can
# run side by side. They measure times, so ctest -j gives each of them two processors.
add_test(NAME pretend COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/pretend/radio_test.py)
set_tests_properties(pretend PROPERTIES TIMEOUT 120 PROCESSORS 2)

# With SIGTERM run-here.sh still stops what it started. The logs, and what was on the air, stay in the build folder in
# tests/logs.
set(whole TIMEOUT 300 TIMEOUT_SIGNAL_NAME SIGTERM TIMEOUT_SIGNAL_GRACE_PERIOD 20 PROCESSORS 2)
if(TARGET ox62-radio AND TARGET ox62-settings)
  foreach(part Receiving Borrowing Sending RxOnly SwitchingOn TheSettings)
    add_test(NAME whole-${part}
             COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/run-here.sh --logs ${CMAKE_CURRENT_BINARY_DIR}/logs/${part}
                     --only "radio settings" ${CMAKE_BINARY_DIR} --
                     ${CMAKE_CURRENT_SOURCE_DIR}/whole/radio_test.py ${part})
    set_tests_properties(whole-${part} PROPERTIES ${whole})
  endforeach()
endif()
if(TARGET ox62-radio AND TARGET ox62-settings AND TARGET ox62-sound)
  add_test(NAME whole-Sound
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/run-here.sh --logs ${CMAKE_CURRENT_BINARY_DIR}/logs/Sound
                   --only "radio settings sound" ${CMAKE_BINARY_DIR} --
                   ${CMAKE_CURRENT_SOURCE_DIR}/whole/sound_test.py)
  set_tests_properties(whole-Sound PROPERTIES ${whole})
  add_test(NAME whole-Messages
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/run-here.sh --logs ${CMAKE_CURRENT_BINARY_DIR}/logs/Messages
                   --only "radio settings sound" ${CMAKE_BINARY_DIR} -- ${CMAKE_SOURCE_DIR}/src/sound/whole_test.py)
  set_tests_properties(whole-Messages PROPERTIES ${whole})
endif()
if(TARGET ox62-radio AND TARGET ox62-settings AND TARGET ox62-digital)
  add_test(NAME whole-Digital
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/run-here.sh --logs ${CMAKE_CURRENT_BINARY_DIR}/logs/Digital
                   --only "radio settings digital" ${CMAKE_BINARY_DIR} --
                   ${CMAKE_CURRENT_SOURCE_DIR}/whole/digital_test.py)
  set_tests_properties(whole-Digital PROPERTIES ${whole} ENVIRONMENT OX62_DIGITAL_TEST_MODE=1)
  # Each part of Digital can have one in its own folder.
  file(GLOB scripts CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/digital/*/whole_test.py)
  foreach(script ${scripts})
    string(REGEX REPLACE ".*/([a-z]+)/whole_test.py" "\\1" part ${script})
    add_test(NAME whole-Digital-${part}
             COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/run-here.sh --logs ${CMAKE_CURRENT_BINARY_DIR}/logs/Digital-${part}
                     --only "radio settings digital" ${CMAKE_BINARY_DIR} -- ${script})
    # Without the real wsjt-codec there is nothing in turns to test, and that isn't the same as good.
    set_tests_properties(whole-Digital-${part} PROPERTIES ${whole} SKIP_REGULAR_EXPRESSION "OK .skipped=")
    if(OX62_WSJT_CODEC)
      set_tests_properties(whole-Digital-${part} PROPERTIES ENVIRONMENT OX62_DECODERS=${OX62_WSJT_CODEC})
    endif()
  endforeach()
endif()
if(TARGET ox62-radio AND TARGET ox62-settings AND TARGET ox62-antenna)
  foreach(part OneBand AllBands Drifting Ending)
    add_test(NAME whole-Antenna-${part}
             COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/run-here.sh --logs ${CMAKE_CURRENT_BINARY_DIR}/logs/Antenna-${part}
                     --only "radio settings antenna" ${CMAKE_BINARY_DIR} --
                     ${CMAKE_CURRENT_SOURCE_DIR}/whole/antenna_test.py ${part})
    set_tests_properties(whole-Antenna-${part} PROPERTIES ${whole})
  endforeach()
  # The eleven bands take nearly four minutes, as on the radio.
  set_tests_properties(whole-Antenna-AllBands PROPERTIES TIMEOUT 420)
endif()
if(TARGET ox62-radio AND TARGET ox62-settings AND TARGET ox62-stations AND TARGET ox62-digital AND TARGET ox62-online)
  add_test(NAME whole-Online
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/run-here.sh --logs ${CMAKE_CURRENT_BINARY_DIR}/logs/Online
                   --only "radio settings stations digital online" ${CMAKE_BINARY_DIR} --
                   ${CMAKE_CURRENT_SOURCE_DIR}/whole/online_test.py)
  # Nothing is at that port, so no test ever asks a real site.
  set(around OX62_ONLINE_TEST_PORT=9 OX62_STATION_LISTS=${CMAKE_BINARY_DIR}/src/stations/test-lists)
  if(OX62_WSJT_CODEC)
    list(APPEND around OX62_DECODERS=${OX62_WSJT_CODEC})
  endif()
  set_tests_properties(whole-Online PROPERTIES ${whole} ENVIRONMENT "${around}")
  add_test(NAME whole-Weather
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/run-here.sh --logs ${CMAKE_CURRENT_BINARY_DIR}/logs/Weather
                   --only "radio settings stations digital online" ${CMAKE_BINARY_DIR} --
                   ${CMAKE_CURRENT_SOURCE_DIR}/whole/weather_test.py)
  set_tests_properties(whole-Weather PROPERTIES ${whole} ENVIRONMENT OX62_ONLINE_TEST_PORT=9)
endif()
if(TARGET ox62-radio AND TARGET ox62-settings AND TARGET ox62-stations AND TARGET ox62-scanner)
  foreach(part Scanning Searching Afterwards Watching)
    add_test(NAME whole-Scanner-${part}
             COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/run-here.sh --logs ${CMAKE_CURRENT_BINARY_DIR}/logs/Scanner-${part}
                     --only "radio settings stations scanner" ${CMAKE_BINARY_DIR} --
                     ${CMAKE_CURRENT_SOURCE_DIR}/whole/scanner_test.py ${part})
    set_tests_properties(whole-Scanner-${part} PROPERTIES ${whole})
  endforeach()
  if(TARGET ox62-sound)
    add_test(NAME whole-Watch
             COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/run-here.sh --logs ${CMAKE_CURRENT_BINARY_DIR}/logs/Watch
                     --only "radio settings stations scanner sound" ${CMAKE_BINARY_DIR} --
                     ${CMAKE_CURRENT_SOURCE_DIR}/whole/watch_test.py)
    set_tests_properties(whole-Watch PROPERTIES ${whole})
  endif()
endif()
if(TARGET ox62-radio AND TARGET ox62-settings AND TARGET ox62-sound AND TARGET ox62-morse)
  foreach(part Chat Lessons)
    add_test(NAME whole-Morse-${part}
             COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/run-here.sh --logs ${CMAKE_CURRENT_BINARY_DIR}/logs/Morse-${part}
                     --only "radio settings sound morse" ${CMAKE_BINARY_DIR} --
                     ${CMAKE_CURRENT_SOURCE_DIR}/whole/morse_test.py ${part})
    set_tests_properties(whole-Morse-${part} PROPERTIES ${whole})
  endforeach()
endif()
if(TARGET ox62-display)
  add_subdirectory(display)
  if(TARGET ox62-radio AND TARGET ox62-settings AND TARGET ox62-sound AND TARGET ox62-stations AND TARGET ox62-system)
    add_test(NAME whole-Display
             COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/run-here.sh --logs ${CMAKE_CURRENT_BINARY_DIR}/logs/Display
                     --pictures ${CMAKE_CURRENT_BINARY_DIR}/logs/Display
                     --only "radio settings sound stations display system" ${CMAKE_BINARY_DIR} --
                     ${CMAKE_CURRENT_SOURCE_DIR}/whole/display_test.py)
    # A test never asks the internet for a newer OX62.
    set_tests_properties(whole-Display PROPERTIES ${whole} ENVIRONMENT OX62_RELEASES=http://127.0.0.1:9/)
  endif()
endif()
