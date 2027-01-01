target_sources(ox62-online-parts PRIVATE chance.cpp choose.cpp part.cpp read.cpp)
ox62_test(online_explore_test tests/explore_test.cpp LIBRARIES ox62-online-pretend)
ox62_test(online_explore_part_test tests/part_test.cpp LIBRARIES ox62-online-pretend)
