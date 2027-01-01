find_package(PkgConfig REQUIRED)
pkg_check_modules(PNG REQUIRED IMPORTED_TARGET libpng)
pkg_check_modules(JPEG REQUIRED IMPORTED_TARGET libjpeg)
pkg_check_modules(ZLIB REQUIRED IMPORTED_TARGET zlib)

# SSTV Next, and what OpenX6X00 reads charts and time signals with.
set(sstv sstv/demod.c sstv/image.c sstv/modes.c sstv/rx.c sstv/tones.c sstv/tx.c)
set_source_files_properties(${sstv} TARGET_DIRECTORY ox62-digital-parts PROPERTIES COMPILE_OPTIONS "-O3;-ffast-math;-fno-finite-math-only")
set_source_files_properties(clean.cpp TARGET_DIRECTORY ox62-digital-parts PROPERTIES COMPILE_OPTIONS "-O3")

target_sources(ox62-digital-parts PRIVATE
  part.cpp pictures.cpp raster.cpp store.cpp draw.cpp letters/letters.cpp clean.cpp
  ${sstv} sstv_sound.cpp sstv_finder.cpp sstv_reader.cpp sstv_sender.cpp
  fourier.cpp wefax/decoder.c chart_finder.cpp chart_finish.cpp chart_reader.cpp charts.cpp
  navtex_letters.cpp navtex_receiver.cpp warnings.cpp navtex_reader.cpp
  minute_mark.cpp time_code.cpp wwv_date.cpp time_ear.cpp time_station.cpp
  aircraft.cpp ground_stations.cpp hfdl_reader.cpp
  sstv_mode.cpp hfdl_mode.cpp)
target_link_libraries(ox62-digital-parts PRIVATE PkgConfig::PNG PkgConfig::JPEG PkgConfig::ZLIB)

install(FILES sstv/LICENSE-SSTVNext-GPL-3.txt wefax/LICENSE-wefax_decoder-MIT.txt letters/LICENSE-Terminus-OFL.txt
  DESTINATION ${CMAKE_INSTALL_DATADIR}/ox62/licences)

ox62_test(digital_raster_test tests/raster_test.cpp LIBRARIES ox62-digital-parts)
ox62_test(digital_store_test tests/store_test.cpp LIBRARIES ox62-digital-parts)
ox62_test(digital_sstv_test tests/sstv_test.cpp LIBRARIES ox62-digital-parts)
ox62_test(digital_sstv_trouble_test tests/sstv_trouble_test.cpp LIBRARIES ox62-digital-parts)
ox62_test(digital_chart_test tests/chart_test.cpp LIBRARIES ox62-digital-parts)
ox62_test(digital_chart_clock_test tests/chart_clock_test.cpp LIBRARIES ox62-digital-parts)
ox62_test(digital_navtex_test tests/navtex_test.cpp LIBRARIES ox62-digital-parts)
ox62_test(digital_time_ear_test tests/time_ear_test.cpp LIBRARIES ox62-digital-parts)
ox62_test(digital_hfdl_test tests/hfdl_test.cpp LIBRARIES ox62-digital-parts)
ox62_test(digital_picture_sender_test tests/sender_test.cpp LIBRARIES ox62-digital-parts)
ox62_pipewire_test(digital_time_station_test tests/time_station_test.cpp LIBRARIES ox62-digital-parts)
ox62_pipewire_test(digital_pictures_test tests/pictures_test.cpp LIBRARIES ox62-digital-parts)
