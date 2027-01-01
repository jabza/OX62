# What holds the services together on the radio: who may ask whom, the users and folders, and the order of starting.
install(FILES org.ox62.conf DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/system.d)
install(FILES ox62.sysusers DESTINATION lib/sysusers.d RENAME ox62.conf)
install(FILES ox62.tmpfiles DESTINATION lib/tmpfiles.d RENAME ox62.conf)
install(FILES ox62.target ox62-ready.target DESTINATION lib/systemd/system)

if(OX62_TESTS)
  add_executable(policy_test policy_test.cpp)
  target_include_directories(policy_test PRIVATE ${CMAKE_SOURCE_DIR}/tests)
  target_link_libraries(policy_test PRIVATE ox62-common)
  add_test(NAME policy_test COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/policy_test.sh $<TARGET_FILE:policy_test>
                                    ${CMAKE_SOURCE_DIR})
  add_test(NAME folders_test COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/folders_test.sh ${CMAKE_SOURCE_DIR})
  add_test(NAME settings_per_version_test
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/settings_per_version_test.sh ${CMAKE_SOURCE_DIR})
  add_test(NAME units_test COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/units_test.sh ${CMAKE_SOURCE_DIR})
  add_test(NAME limits_test COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/limits_test.sh ${CMAKE_SOURCE_DIR})
  set_tests_properties(policy_test folders_test settings_per_version_test units_test limits_test
                       PROPERTIES TIMEOUT 60)
  # Without root or systemd-nspawn.
  set_tests_properties(limits_test PROPERTIES SKIP_RETURN_CODE 77)
endif()
