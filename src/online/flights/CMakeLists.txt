target_sources(ox62-online-parts PRIVATE allowance.cpp part.cpp read.cpp)
ox62_test(online_flights_test tests/flights_test.cpp LIBRARIES ox62-online-pretend)
ox62_test(online_flights_part_test tests/part_test.cpp LIBRARIES ox62-online-pretend)
