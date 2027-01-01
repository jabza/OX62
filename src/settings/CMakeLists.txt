pkg_check_modules(SQLITE REQUIRED IMPORTED_TARGET sqlite3)

add_library(ox62-settings-parts STATIC
  adif.cpp contact.cpp db.cpp heard.cpp list.cpp log_rows.cpp log_words.cpp logbook.cpp logbook_service.cpp
  settings_service.cpp store.cpp uploads.cpp)
target_link_libraries(ox62-settings-parts PUBLIC ox62-common PkgConfig::SQLITE)

add_executable(ox62-settings main.cpp)
target_link_libraries(ox62-settings PRIVATE ox62-settings-parts)

install(TARGETS ox62-settings RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ox62-settings.service DESTINATION lib/systemd/system)
install(FILES ${CMAKE_SOURCE_DIR}/data/settings.json DESTINATION ${CMAKE_INSTALL_DATADIR}/ox62)

add_compile_definitions(OX62_LIST="${CMAKE_SOURCE_DIR}/data/settings.json")
ox62_test(settings_list_test list_test.cpp LIBRARIES ox62-settings-parts)
ox62_test(settings_store_test store_test.cpp LIBRARIES ox62-settings-parts)
ox62_test(logbook_test logbook_test.cpp LIBRARIES ox62-settings-parts)
ox62_test(logbook_hand_test logbook_hand_test.cpp LIBRARIES ox62-settings-parts)
ox62_test(logbook_sites_test logbook_sites_test.cpp LIBRARIES ox62-settings-parts)
ox62_test(logbook_parts_test logbook_parts_test.cpp LIBRARIES ox62-settings-parts)
ox62_test(settings_service_test service_test.cpp LIBRARIES ox62-settings-parts)
if(OX62_TESTS)
  target_compile_definitions(settings_service_test PRIVATE OX62_SETTINGS="$<TARGET_FILE:ox62-settings>")
  add_dependencies(settings_service_test ox62-settings)
endif()
