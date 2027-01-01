target_sources(ox62-online-parts PRIVATE
  callsigns.cpp counts.cpp note.cpp part.cpp read.cpp report.cpp)
ox62_test(online_activity_read_test tests/read_test.cpp LIBRARIES ox62-online-pretend)
ox62_test(online_activity_part_test tests/part_test.cpp LIBRARIES ox62-online-pretend)
