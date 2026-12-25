# Copyright (c) 2026 Ziemniaczenka
# SPDX-License-Identifier: MIT

zephyr_include_directories(include)

if(CONFIG_RETHINK_SETTINGS)
  zephyr_linker_sources(SECTIONS include/linker/rethink-settings.ld)
  target_sources(app PRIVATE src/settings.c)
endif()

if(CONFIG_RETHINK_SETTINGS_STUDIO)
  target_sources(app PRIVATE src/studio/settings_subsystem.c)

  # The messages in a library of their own: ZMK generates its own into app
  list(APPEND CMAKE_MODULE_PATH ${ZEPHYR_BASE}/modules/nanopb)
  include(nanopb)
  set(NANOPB_GENERATE_CPP_STANDALONE OFF)
  set(NANOPB_GENERATE_CPP_APPEND_PATH TRUE)

  zephyr_library()
  nanopb_generate_cpp(rethink_proto_srcs rethink_proto_hdrs RELPATH ${CMAKE_CURRENT_SOURCE_DIR}
                      ${CMAKE_CURRENT_SOURCE_DIR}/proto/rethink/settings.proto)
  target_include_directories(${ZEPHYR_CURRENT_LIBRARY} PUBLIC ${CMAKE_CURRENT_BINARY_DIR})
  target_sources(${ZEPHYR_CURRENT_LIBRARY} PRIVATE ${rethink_proto_srcs} ${rethink_proto_hdrs})
  target_include_directories(app PUBLIC ${CMAKE_CURRENT_BINARY_DIR})
  add_dependencies(app ${ZEPHYR_CURRENT_LIBRARY})
endif()

if(CONFIG_RETHINK_PAIRING_BUTTON)
  target_sources(app PRIVATE src/pairing_button.c)
endif()

if(CONFIG_RETHINK_CB_LEDS)
  target_sources(app PRIVATE src/cb_leds.c)
endif()

if(CONFIG_RETHINK_ADAPTER)
  target_sources(app PRIVATE src/adapter.c src/expander.c)
endif()

if(CONFIG_RETHINK_IDLE_TIMER)
  target_sources(app PRIVATE src/idle_timer.c)
endif()

if(CONFIG_RETHINK_MATRIX)
  target_sources(app PRIVATE src/matrix.c)
endif()

if(CONFIG_RETHINK_ADAPTER_TEST)
  target_sources(app PRIVATE src/adapter_test.c)
endif()

if(CONFIG_RETHINK_TRACKPOINT)
  target_sources(app PRIVATE src/trackpoint.c src/behavior_trackpoint.c)
endif()

if(CONFIG_RETHINK_TRACKPOINT_SHELL)
  target_sources(app PRIVATE src/trackpoint_shell.c)
endif()

if(CONFIG_RETHINK_BLE_SHELL)
  target_sources(app PRIVATE src/ble_shell.c)
endif()

if(CONFIG_RETHINK_RESET_DIAG)
  target_sources(app PRIVATE src/reset_diag.c)
endif()

if(CONFIG_RETHINK_PMIC)
  target_sources(app PRIVATE src/pmic.c)
endif()

if(CONFIG_RETHINK_BACKLIGHT)
  target_sources(app PRIVATE src/backlight.c)
endif()

if(CONFIG_RETHINK_POWER)
  target_sources(app PRIVATE src/power.c)
endif()

if(CONFIG_RETHINK_WIRED_OFF)
  target_sources(app PRIVATE src/wired_off.c)
endif()
