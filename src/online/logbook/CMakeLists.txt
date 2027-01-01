find_package(OpenSSL REQUIRED COMPONENTS Crypto)
find_package(ZLIB REQUIRED)
target_sources(ox62-online-parts PRIVATE
  callbook.cpp clublog.cpp contact.cpp eqsl.cpp logins.cpp part.cpp qrz.cpp runner.cpp web_words.cpp
  lotw/certificate.cpp lotw/log.cpp lotw/lotw.cpp)
target_link_libraries(ox62-online-parts PRIVATE OpenSSL::Crypto ZLIB::ZLIB)

# LoTW's signature, compared with what TrustedQSL made (tests/lotw). Then how each site is asked, how every contact
# goes to it once, and what the others ask of this.
foreach(test lotw read sites runner part)
  ox62_test(online_logbook_${test}_test tests/${test}_test.cpp LIBRARIES ox62-online-pretend)
  if(TARGET online_logbook_${test}_test)
    target_compile_definitions(online_logbook_${test}_test PRIVATE LOTW="${CMAKE_CURRENT_SOURCE_DIR}/tests/lotw")
  endif()
endforeach()
# The real Logbook and the real Online, where both are built.
if(OX62_TESTS AND (NOT OX62_ONLY OR "settings" IN_LIST OX62_ONLY))
  ox62_test(online_logbook_real_test tests/real_test.cpp LIBRARIES ox62-online-pretend)
  target_compile_definitions(online_logbook_real_test PRIVATE
    LOTW="${CMAKE_CURRENT_SOURCE_DIR}/tests/lotw" OX62_LIST="${CMAKE_SOURCE_DIR}/data/settings.json"
    OX62_SETTINGS="$<TARGET_FILE:ox62-settings>" OX62_ONLINE="$<TARGET_FILE:ox62-online>")
  add_dependencies(online_logbook_real_test ox62-settings ox62-online)
endif()
