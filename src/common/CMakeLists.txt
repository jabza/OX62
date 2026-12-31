add_library(ox62-common STATIC bus.cpp log.cpp loop.cpp paths.cpp ring.cpp settings.cpp)
target_include_directories(ox62-common PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(ox62-common PUBLIC PkgConfig::SYSTEMD nlohmann_json::nlohmann_json Threads::Threads)

ox62_test(common_test common_test.cpp settings_test.cpp)
