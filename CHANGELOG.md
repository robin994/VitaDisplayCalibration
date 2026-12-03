# Changelog

## v0.2.1 (alpha)

- Address issue #1: suspend/resume-aware color calibration. Gate CSC access around native system power events and restore the active in-memory profile after stable vblank on wake.
- Preserve manual/quick-menu color requests across interrupted transitions and retain foreign CSC ownership checks and the persistent startup guard.
- Add power-lifecycle diagnostics and regression tests for blocked transitions, partial display resets, interrupted updates, and unavailable event hooks.
- Keep the existing Quick Menu frontend, saved settings format, and syscall exports unchanged. Automatic brightness restoration remains excluded.
- Host regression tests and VitaSDK build passed; real-device suspend/resume and the intermittent shutdown still require confirmation. Released as an alpha patch, not a confirmed fix for every reported symptom.

## v0.2.0 (alpha)

- Automatically restore the last non-original color profile after the system shell and display stabilize; protect the startup transaction with a persistent recovery guard.
- Add optional QuickMenuReborn V2.5 integration: compact previous/next profile selector, native separator, saved selection, last custom profile preservation and a persistent visibility toggle in Settings.
- Add experimental manual extended brightness modes for supported OLED/LCD panels and save brightness preferences.
- Preserve and migrate saved calibration values; keep native Settings integration and six translations.
- Extend host tests and startup diagnostics. Scheduled Night Shift, automatic brightness restoration and automatic suspend/resume reapplication are not included.

## v0.1.0 (alpha)

Initial native Settings integration, live guarded CSC calibration, profiles, advanced levels, checksummed parameter persistence and six languages. Manual activation after reboot.
