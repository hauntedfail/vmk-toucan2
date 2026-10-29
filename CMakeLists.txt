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
project(zmk-keyboard-toucan2)

if(CONFIG_ZMK_CG_TOGGLE)
  target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/cg_toggle.c)
  target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/cg_zoom.c)
  target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/cg_nav.c)

  # HID reports are only produced on the central half (or on a non-split
  # build); the peripheral half sends split events instead and has no HID
  # report functions at all.
  if((NOT CONFIG_ZMK_SPLIT) OR CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
    target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src/cg_toggle_report.c)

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
