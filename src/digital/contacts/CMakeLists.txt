target_sources(ox62-digital-parts PRIVATE part.cpp callsign.cpp js8_list.cpp known.cpp logging.cpp order.cpp
    pages.cpp people.cpp rows.cpp running.cpp talk.cpp turn_text.cpp turned.cpp wording.cpp)

ox62_test(digital_order_test tests/order_test.cpp LIBRARIES ox62-digital-parts)
ox62_test(digital_evenings_test tests/evenings_test.cpp LIBRARIES ox62-digital-parts)
ox62_test(digital_pages_test tests/pages_test.cpp LIBRARIES ox62-digital-parts)
ox62_test(digital_running_test tests/running_test.cpp LIBRARIES ox62-digital-parts)
ox62_test(digital_js8_list_test tests/js8_list_test.cpp LIBRARIES ox62-digital-parts)
ox62_pipewire_test(digital_turned_test tests/turned_test.cpp LIBRARIES ox62-digital-parts)
ox62_pipewire_test(digital_talk_test tests/talk_test.cpp LIBRARIES ox62-digital-parts)
