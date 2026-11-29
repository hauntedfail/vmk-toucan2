# SPDX-License-Identifier: MIT
#
# ZMK module for the beekeeb Toucan2 keyboard.
#
# This module adds the "Toggle Ctrl GUI" feature (QMK CG_TOGG equivalent):
# when enabled, the left/right Ctrl and GUI modifier bits are exchanged in
# the HID report that the keyboard sends to the host. The keymap itself is
# not modified, so every keycode source (key press, mod-tap, sticky key,
# macro, combo, embedded modifiers of LC()/LG(), trackpad input processors,
# key toggle, key repeat, ...) is covered at the final HID report stage.
#
# The feature is implemented by wrapping zmk_hid_get_keyboard_report() (and
# zmk_hid_get_boot_report() when the USB boot protocol is enabled) and
# returning a copy of the report whose modifier bits have been swapped.

cmake_minimum_required(VERSION 3.20.5)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(vmk-toucan2)

# Hold-tap: build src/behavior_hold_tap_qmk.c in place of ZMK's own
# app/src/behaviors/behavior_hold_tap.c. It is the pinned upstream file plus
# a release-based `quick-tap-ms` (QMK's QUICK_TAP_TERM); see the header of that
# file. The source is swapped inside the application's source list rather than
# added next to it, so there is still exactly one resolver and its event
# subscription keeps its place before the keymap listener. Only the half that
# resolves hold-taps (the central) needs it.
if(CONFIG_ZMK_BEHAVIOR_HOLD_TAP AND ((NOT CONFIG_ZMK_SPLIT) OR CONFIG_ZMK_SPLIT_ROLE_CENTRAL))
  set_property(TARGET app PROPERTY TOUCAN_HOLD_TAP_SOURCE
    "${CMAKE_CURRENT_LIST_DIR}/src/behavior_hold_tap_qmk.c")

  # src/behavior_hold_tap_qmk.c was derived from exactly this upstream file
  # (ZMK v0.3.0). If the ZMK pin moves and the file changes, stop instead of
  # silently shipping a stale copy: re-apply the "Toucan2:" edits to the new
  # upstream file, then update this hash.
  # (Target properties, because the deferred function below runs in the
  # application's directory scope and cannot see variables set here.)
  set_property(TARGET app PROPERTY TOUCAN_HOLD_TAP_UPSTREAM_SHA256
    "2968f11ed5407d492ad71918e58432ccb8a389e8fc044003782cc46ac689358f")

  function(toucan_replace_hold_tap)
    get_target_property(expected_sha256 app TOUCAN_HOLD_TAP_UPSTREAM_SHA256)
    file(SHA256 "${APPLICATION_SOURCE_DIR}/src/behaviors/behavior_hold_tap.c" upstream_sha256)
    if(NOT upstream_sha256 STREQUAL expected_sha256)
      message(FATAL_ERROR
        "ZMK's behavior_hold_tap.c changed (${upstream_sha256}); "
        "src/behavior_hold_tap_qmk.c must be re-derived from it")
    endif()
    get_target_property(sources app SOURCES)
    get_target_property(replacement app TOUCAN_HOLD_TAP_SOURCE)
    set(replaced_sources)
    set(replaced_count 0)
    foreach(source IN LISTS sources)
      if(source MATCHES "(^|/)src/behaviors/behavior_hold_tap\\.c$")
        list(APPEND replaced_sources "${replacement}")
        math(EXPR replaced_count "${replaced_count} + 1")
      else()
        list(APPEND replaced_sources "${source}")
      endif()
    endforeach()
    if(NOT replaced_count EQUAL 1)
      message(FATAL_ERROR
        "Expected exactly one ZMK hold-tap source to replace, found ${replaced_count}")
    endif()
    set_property(TARGET app PROPERTY SOURCES "${replaced_sources}")
  endfunction()

  # Run once the application's own CMakeLists.txt has listed all its sources.
  cmake_language(DEFER DIRECTORY "${APPLICATION_SOURCE_DIR}" CALL toucan_replace_hold_tap)
endif()

# Split BLE reconnect hardening: replace ZMK v0.3.0's split central and
# peripheral transport sources with SHA-256-pinned VMK copies that fix the
# host-disconnect OOB battery write, scan/slot wedges, and one-shot peripheral
# advertising failures after sleep or disconnect.
if(CONFIG_ZMK_SPLIT AND CONFIG_ZMK_SPLIT_BLE AND CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
  set_property(TARGET app PROPERTY VMK_SPLIT_CENTRAL_SOURCE
    "${CMAKE_CURRENT_LIST_DIR}/src/split_bt_central_vmk.c")
  set_property(TARGET app PROPERTY VMK_SPLIT_CENTRAL_UPSTREAM_SHA256
    "c82daf9d0b9423264375edb224123857f6c8f7d210eda065b6330add77ac651a")

  function(vmk_replace_split_bt_central)
    get_target_property(expected_sha256 app VMK_SPLIT_CENTRAL_UPSTREAM_SHA256)
    file(SHA256 "${APPLICATION_SOURCE_DIR}/src/split/bluetooth/central.c" upstream_sha256)
    if(NOT upstream_sha256 STREQUAL expected_sha256)
      message(FATAL_ERROR
        "ZMK's split/bluetooth/central.c changed (${upstream_sha256}); "
        "src/split_bt_central_vmk.c must be re-derived from it")
    endif()
    get_target_property(sources app SOURCES)
    get_target_property(replacement app VMK_SPLIT_CENTRAL_SOURCE)
    set(replaced_sources)
    set(replaced_count 0)
    foreach(source IN LISTS sources)
      if(source MATCHES "(^|/)src/split/bluetooth/central\\.c$")
        list(APPEND replaced_sources "${replacement}")
        math(EXPR replaced_count "${replaced_count} + 1")
      else()
        list(APPEND replaced_sources "${source}")
      endif()
    endforeach()
    if(NOT replaced_count EQUAL 1)
      message(FATAL_ERROR
        "Expected exactly one ZMK split central source to replace, found ${replaced_count}")
    endif()
    set_property(TARGET app PROPERTY SOURCES "${replaced_sources}")
  endfunction()

  cmake_language(DEFER DIRECTORY "${APPLICATION_SOURCE_DIR}" CALL vmk_replace_split_bt_central)
endif()

if(CONFIG_ZMK_SPLIT AND CONFIG_ZMK_SPLIT_BLE AND NOT CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
  set_property(TARGET app PROPERTY VMK_SPLIT_PERIPHERAL_SOURCE
    "${CMAKE_CURRENT_LIST_DIR}/src/split_bt_peripheral_vmk.c")
  set_property(TARGET app PROPERTY VMK_SPLIT_PERIPHERAL_UPSTREAM_SHA256
    "07500bb4d14d52d14f15bf8b03fa614965638f3dab5c76222f977666fc4a0fb2")

  function(vmk_replace_split_bt_peripheral)
    get_target_property(expected_sha256 app VMK_SPLIT_PERIPHERAL_UPSTREAM_SHA256)
    file(SHA256 "${APPLICATION_SOURCE_DIR}/src/split/bluetooth/peripheral.c" upstream_sha256)
    if(NOT upstream_sha256 STREQUAL expected_sha256)
      message(FATAL_ERROR
        "ZMK's split/bluetooth/peripheral.c changed (${upstream_sha256}); "
        "src/split_bt_peripheral_vmk.c must be re-derived from it")
    endif()
    get_target_property(sources app SOURCES)
    get_target_property(replacement app VMK_SPLIT_PERIPHERAL_SOURCE)
    set(replaced_sources)
    set(replaced_count 0)
    foreach(source IN LISTS sources)
      if(source MATCHES "(^|/)src/split/bluetooth/peripheral\\.c$")
        list(APPEND replaced_sources "${replacement}")
        math(EXPR replaced_count "${replaced_count} + 1")
      else()
        list(APPEND replaced_sources "${source}")
      endif()
    endforeach()
    if(NOT replaced_count EQUAL 1)
      message(FATAL_ERROR
        "Expected exactly one ZMK split peripheral source to replace, found ${replaced_count}")
    endif()
    set_source_files_properties("${replacement}" PROPERTIES
      INCLUDE_DIRECTORIES "${APPLICATION_SOURCE_DIR}/src/split/bluetooth")
    set_property(TARGET app PROPERTY SOURCES "${replaced_sources}")
  endfunction()

  cmake_language(DEFER DIRECTORY "${APPLICATION_SOURCE_DIR}" CALL vmk_replace_split_bt_peripheral)
endif()

if(CONFIG_ZMK_CG_TOGGLE)
  zephyr_include_directories(${CMAKE_CURRENT_LIST_DIR}/src)
  target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/cg_toggle.c)
  target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/cg_zoom.c)
  target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/cg_nav.c)
  target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/cg_swipe.c)

  # HID reports are only produced on the central half (or on a non-split
  # build); the peripheral half sends split events instead and has no HID
  # report functions at all.
  if((NOT CONFIG_ZMK_SPLIT) OR CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
    target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/cg_toggle_report.c)

    # Two-finger double tap on the trackpad (smart zoom on macOS). Input
    # events are processed on the central half.
    target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/input_processor_double_tap.c)

    # --wrap redirects every reference to the real functions, including the
    # references from ZMK's endpoints/HOG/USB HID code, to our wrappers.
    # zephyr_ld_options() puts the flags on zephyr_interface, which is linked
    # into the final executable.
    zephyr_ld_options(
      -Wl,--wrap=zmk_hid_get_keyboard_report
      -Wl,--wrap=zmk_hid_get_boot_report
    )
  endif()
endif()

# Peripheral half: trackpad events are queued and sent to the central half by
# a thread of their own, instead of from Zephyr's input thread, which could
# deadlock with the system work queue on a slow link. --wrap redirects the
# call in ZMK's app/src/pointing/input_split.c to src/split_input_relay.c.
if(CONFIG_TOUCAN_SPLIT_INPUT_RELAY)
  target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/split_input_queue.c)
  target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/split_input_relay.c)
  zephyr_ld_options(-Wl,--wrap=zmk_split_peripheral_report_event)
endif()

# Central half: synthesize releases for any held peripheral input keys/buttons
# (including INPUT_BTN_TOUCH / Layer 4) when the peripheral half disconnects.
if(CONFIG_VMK_SPLIT_DISCONNECT_GUARD)
  target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/split_input_guard_state.c)
  target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/split_input_guard.c)
  zephyr_ld_options(-Wl,--wrap=zmk_input_split_report_peripheral_event)
endif()

# Both halves: nRF52840 hardware watchdog recovery (paused in CPU sleep).
if(CONFIG_VMK_WATCHDOG)
  target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/vmk_watchdog.c)
endif()

# Both halves: flash-resident binary configuration block for offline UF2 patching.
if(CONFIG_VMK_UF2_CONFIG)
  zephyr_include_directories(${CMAKE_CURRENT_LIST_DIR}/src)
  target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/vmk_uf2_config.c)
  if(CONFIG_BUILD_OUTPUT_UF2)
    set_property(GLOBAL APPEND PROPERTY extra_post_build_commands
      COMMAND ${PYTHON_EXECUTABLE} ${CMAKE_CURRENT_LIST_DIR}/scripts/stamp-uf2-config-crc.py
              --uf2 ${CMAKE_BINARY_DIR}/zephyr/${CONFIG_KERNEL_BIN_NAME}.uf2
    )
  endif()
endif()
