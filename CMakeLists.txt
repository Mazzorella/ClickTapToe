zephyr_library()
zephyr_include_directories(include)
# ZMK headers (zmk/event_manager.h, zmk/keymap.h, ...) for the status LED and PMW3610 driver.
zephyr_include_directories(${APPLICATION_SOURCE_DIR}/include)

zephyr_library_sources_ifdef(CONFIG_CLICKTAPTOE_AS5600_SCROLL src/as5600_scroll.c)
zephyr_library_sources_ifdef(CONFIG_CLICKTAPTOE_STATUS_LED src/status_led.c)
zephyr_library_sources_ifdef(CONFIG_PMW3610_ALT src/pmw3610/pmw3610.c)
