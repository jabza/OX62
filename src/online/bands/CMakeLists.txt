target_sources(ox62-online-parts PRIVATE
  beacons.cpp check.cpp listening.cpp outlook.cpp part.cpp you.cpp)
ox62_test(online_bands_test tests/bands_test.cpp LIBRARIES ox62-online-pretend)
ox62_test(online_bands_part_test tests/part_test.cpp LIBRARIES ox62-online-pretend)
