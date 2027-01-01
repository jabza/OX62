target_sources(ox62-digital-parts PRIVATE
  callsigns.cpp olivia_block.cpp olivia_code.cpp olivia_decoder.cpp olivia_fit.cpp olivia_sender.cpp olivia_signals.cpp
  olivia_tones.cpp page.cpp part.cpp psk_decoder.cpp psk_letters.cpp psk_sender.cpp psk_symbols.cpp rtty_decoder.cpp
  rtty_sender.cpp rtty_tones.cpp shapes.cpp teletype.cpp text_modes.cpp text_reader.cpp text_sender.cpp varicode.cpp)

ox62_test(digital_text_words_test tests/words_test.cpp LIBRARIES ox62-digital-parts)
ox62_test(digital_text_signals_test tests/signals_test.cpp LIBRARIES ox62-digital-parts)
ox62_test(digital_text_quiet_test tests/quiet_test.cpp LIBRARIES ox62-digital-parts)
ox62_test(digital_text_reader_test tests/reader_test.cpp LIBRARIES ox62-digital-parts)
ox62_pipewire_test(digital_text_test tests/part_test.cpp LIBRARIES ox62-digital-parts)
