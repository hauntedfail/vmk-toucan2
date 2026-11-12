# Changelog

Versions of the owner's Toucan2 firmware customizations. All of them are built
on ZMK v0.3.0 (`edf5c0814fd3ea202e43aad2d68fd32e882a518c`); the version numbers
below are this repository's own and are unrelated to the ZMK version.

A new feature raises the minor number, a fix to an existing feature raises the
patch number. Each released version is a commit on `main` with a `vX.Y.Z` tag.
The firmware does not report its version; identify an image by the SHA-256 of
its UF2 (`dist/*.uf2.sha256`).

## 1.6.0 (2026-11-12)

Mod-Tap: tap, release, press again straight away and hold now holds the tap
key, as on a QMK board.

- `quick-tap-ms` on `&mt` is measured from the release of the previous tap to
  the next press of the same key (200 ms), as QMK's `QUICK_TAP_TERM` is.
  Ordinary tap and hold resolution is the upstream one (hold-preferred, 200 ms).
  Layer-Tap is unchanged.
- The central build compiles `src/behavior_hold_tap_qmk.c` in place of the
  upstream `behavior_hold_tap.c`; the ZMK checkout stays unpatched.
- Left UF2: 688128 bytes, SHA-256
  `44f445338a155e1e8862fbcf0f316c74cc27c9bcf4fc4292fd930331212a0116`.
  Right UF2 unchanged:
  `740d2951e9084d084306348dff26a60bb58023e14134976b0c74ef7d573eea1a`.
- Flashed to the left half on 2026-11-12 at 20:42 JST. The Studio keymap was
  byte-identical before and after. The owner's typing test is recorded in
  `docs/VERIFICATION.md`.

## Not versioned (2026-11-05 and 2026-11-06)

Two images were flashed between 1.5.0 and 1.6.0 without a commit of their own.

- 2026-11-05: experimental tap-preferred resolver. Rejected by the owner
  (ordinary taps unreliable). Left UF2 SHA-256
  `01dbf53c4338ae087ab188a67c8ea9d6bffa1eec0744194dee715dbb831d810b`.
- 2026-11-06: stock ZMK Mod-Tap restored, quick tap disabled. This is the
  rollback image for 1.6.0. Left UF2 SHA-256
  `b2236663dd479980acbae3ae19032ec31603e55d255329b7b368dca06e9d36f4`.

## 1.5.0 (2026-10-29, `134bab1`)

Stock ZMK quick tap enabled on `&mt` (`quick-tap-ms = <250>`, press to press).
Left UF2 SHA-256
`aca645d40508d1c18a2b995f82ce9681fe299b82afaefbb62e500e1cd9b93033`.

## 1.4.0 (2026-10-29, `d0f4667`)

OS-aware browser back and forward behaviors.

## 1.3.0 (2026-10-27, `8cce95a`)

Pinch zoom marker with a fallback to standard zoom.

## 1.2.0 (2026-10-27, `608eca8`)

Trackpad pinch mapped to OS-aware view-only zoom.

## 1.1.0 (2026-10-26, `89b4329`)

Toggle Ctrl GUI: Ctrl and GUI exchanged by a persistent toggle.

## 1.0.0 (2026-07-28, `6882c95`)

Toucan2 configuration as published upstream, before the owner's customizations.
