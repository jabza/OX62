target_sources(ox62-online-parts PRIVATE
  areas.cpp charts.cpp forecast.cpp part.cpp plan.cpp receiving.cpp ships.cpp)
ox62_test(online_weather_test tests/weather_test.cpp LIBRARIES ox62-online-pretend)
ox62_test(online_weather_part_test tests/part_test.cpp LIBRARIES ox62-online-pretend)
