# Copyright (c) 2026 Ziemniaczenka
# SPDX-License-Identifier: MIT

zephyr_include_directories(include)

if(CONFIG_RETHINK_PAIRING_BUTTON)
  target_sources(app PRIVATE src/pairing_button.c)
endif()

if(CONFIG_RETHINK_PROFILE_LEDS)
  target_sources(app PRIVATE src/profile_leds.c)
endif()

if(CONFIG_RETHINK_CONNECTED_LED)
  target_sources(app PRIVATE src/connected_led.c)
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
