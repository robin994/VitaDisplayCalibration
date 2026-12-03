# VitaDisplayCalibration v0.2.1

**Public alpha / pre-release — experimental display calibration for modified PS Vita systems.**

Use a spare console and back up your active taiHEN configuration before installing. Know how to boot with plugins disabled. This release automatically restores the selected non-original color profile after startup; an interrupted or failed automatic application is blocked by a persistent safety marker. These precautions reduce risk, but do not guarantee recovery from every system or display failure.

## What's new in v0.2.1

This alpha patch addresses [issue #1](https://github.com/robin994/VitaDisplayCalibration/issues/1): the loss of color calibration after waking from sleep and the reported intermittent shutdown when entering standby.

- Gate direct CSC register transactions around native kernel suspend/resume events; leave the stock event dispatcher arguments and return values unchanged.
- Reapply the current in-memory color profile after a successful resume and eight consecutive advancing vblank samples (nominally about two seconds of display settling). Original or temporarily disabled calibration stays disabled. Preserve the existing foreign-matrix checks and boot safety marker.
- Defer interrupted color requests until the display is ready again; add power-lifecycle diagnostics to the existing Settings log. If the required system-event hook is unavailable, the color backend fails closed rather than falling back to unguarded register access.

**Validation:** VitaSDK compilation and host regression tests, including simulated suspend/resume, passed. The candidate was installed on a spare Vita, but post-install physical standby results have not been independently confirmed. The intermittent shutdown is not yet confirmed fixed. This is a pre-release; the issue remains open for hardware feedback. Start with stock brightness and stop testing immediately after a shutdown, black screen or boot failure. No automatic brightness restoration is added.

## Features introduced in v0.2.0

- Automatic restore of the last selected color profile after SceShell and the handheld display have stabilized (nominal earliest application approximately 13 seconds after the kernel worker starts). No repeated consent or Settings visit is required. Original restores factory colors; disabling calibration temporarily does not disable automatic restoration of a non-original profile on the next boot.
- Optional Quick Menu profile selector using QuickMenuReborn V2.5. Hold PS to open the menu, then use **− / +** to move through the profiles. The native separator and compact selector can be hidden using **Show profiles in Quick Menu** in Settings. The preference persists across reboots and takes effect the next time the menu opens. Hiding the selector does not disable calibration.
- Original, Natural, Warm, Cool, Vivid, Night and Custom presets. The quick selector wraps around the list, preserves the last custom values, and skips Custom when unavailable. Successful selections are automatically saved. Wait for the previous apply/save operation to complete before pressing again.
- Experimental manual brightness extensions: transient native OLED dim mode and reduced low-end LCD brightness curve on supported, signature-checked firmware. These are independent implementations, not a complete VitaBright replacement. No maximum-brightness override or custom OLED gamma/voltage LUT. Brightness preferences are saved but brightness is **not automatically reapplied at boot**; apply the saved preference manually.
- Existing native Settings controls for temperature, hue, saturation, RGB gain contrast, RGB gains, tint, blue-light reduction, and bounded black/white levels and shadow lift. Six languages (English, Italian, French, Spanish, German, Portuguese); English fallback.

Temperature values are estimates, not measured white points. Contrast is RGB gain, not midpoint-pivot contrast. The Night preset is a static color profile; scheduled Night Shift, automatic sunrise/sunset adjustment, continuous monitoring/reapplication during ordinary display changes, and nonlinear gamma are not part of this release.

## Install or upgrade

Download [VitaDisplayCalibration-v0.2.1.zip](https://github.com/robin994/VitaDisplayCalibration/releases/tag/v0.2.1) and extract it. No VPK is needed.

If upgrading from v0.2.0, replace both matching core modules while the plugin is unloaded and reboot; do not overwrite loaded files or mix kernel and Settings versions. Using new filenames and updating only the existing VDC config entries is an alternative. The Quick Menu frontend is unchanged from the public v0.2.0 release and does not need to be reinstalled if already present. Saved profiles and visibility preferences are retained.

1. Back up your active `tai/config.txt`. Check `ux0:tai/config.txt` if it exists; otherwise use `ur0:tai/config.txt`. Do not replace the entire file.
2. Disable previous VitaDisplayCalibration entries and conflicting display plugins (including VitaBright when testing the experimental brightness controls). Leave unrelated plugins unchanged. Never load two VDC versions together.
3. Copy `displaycalibration-auto.skprx` and `displaycalibration-auto.suprx` to `ur0:tai/`. Merge the following lines into the existing sections (do not duplicate sections):

   ```ini
   *KERNEL
   ur0:tai/displaycalibration-auto.skprx
   *NPXS10015
   ur0:tai/displaycalibration-auto.suprx
   ```

4. Reboot and confirm normal startup. Open Settings > Sound & Display > Display calibration. Start with Original, then choose a profile. On upgrade, the latest valid v0.1.0 calibration record is migrated if no suite records exist; a non-original saved profile is eligible for automatic activation. Keep your backups. The plugin does not change the screen on a fresh install without saved values.
5. Verify the display looks correct. Reboot and wait on the LiveArea with the screen on; the saved non-original profile should be applied without opening Settings. Actual timing depends on the system. Reopen the calibration menu to refresh diagnostics. Do not combine with other color matrix plugins.

### Optional Quick Menu

The archive contains a separate `QuickMenuReborn/` directory with the official V2.5 framework, its resource file, the matching VDC frontend and its MIT license. If you already have QuickMenuReborn V2.5 installed, keep its existing framework and resource and install only the new VDC frontend. Do not add a duplicate framework entry. Replace any previous VDC frontend instead of installing both.

After confirming the two core modules work, copy:

| From archive | To PS Vita |
| --- | --- |
| `QuickMenuReborn/QuickMenuReborn.suprx` | `ur0:tai/QuickMenuReborn.suprx` |
| `QuickMenuReborn/qmr_plugin.rco` | `ur0:QuickMenuReborn/qmr_plugin.rco` |
| `QuickMenuReborn/displaycalibration-quickmenu.suprx` | `ur0:QuickMenuReborn/displaycalibration-quickmenu.suprx` |

Create `ur0:QuickMenuReborn/` if needed. If you already use a QuickMenuReborn directory on ux0, follow the upstream installation instructions and keep only one frontend; V2.5's resource loader expects the RCO on ur0. Add only the framework to the existing `*main` section:

```ini
*main
ur0:tai/QuickMenuReborn.suprx
```

The VDC Quick Menu frontend is loaded by the framework, not directly by taiHEN. Reboot, hold the PS button and use the minus/plus selector. You can hide it from the calibration settings. The core plugin works without QuickMenuReborn. To remove the VDC frontend alone, remove its `.suprx` from the framework directory while it is unloaded; do not remove the framework if other plugins depend on it.

## Recovery and uninstall

Select Original to restore factory colors and keep them at the next boot. If the screen is abnormal, disable the plugin and reboot. On supported Ensō/taiHEN setups holding L during boot skips plugin loading. Use your normal forced shutdown/recovery procedure if necessary. Restore your backed-up config or remove only the two VDC entries, then reboot. Remove the VDC Quick Menu frontend before deleting the core binaries. Runtime unloading of the installed kernel event hook is intentionally refused; disable the plugin in taiHEN and reboot to uninstall. Do not delete loaded modules or unrelated plugin entries.

The automatic startup guard `ux0:data/vdc-auto-default.pending` is deliberately retained after a failed/interrupted transaction. Do not clear it blindly: disable the plugin, examine the diagnostic result and report the failure first. The best-effort binary startup result is `ux0:data/vdc-auto-default.result`; Settings logs are in `ux0:data/vdc-diagnostic.log`. The `power_lifecycle` line records phase (0 unavailable, 1 blocked, 2 settling, 3 active) and event generation; `power_resumes` records the number of completed power generations observed by the worker. Open Display calibration after a successful wake to refresh these diagnostics. Saved files (`vdc-suite-a.cfg` / `vdc-suite-b.cfg`, `vdc-custom-a.cfg` / `vdc-custom-b.cfg`, `vdc-quickmenu.hidden`, and legacy `vdc-test3-a.cfg` / `vdc-test3-b.cfg`) may be retained or removed separately after uninstalling.

## Validation and limitations

Automatic color restore and the live Quick Menu selector have been exercised on a real handheld Vita. The final separator change is covered by host UI tests and VitaSDK compilation; verify the visual layout on hardware. Host tests also cover 7,056 level combinations, guarded CSC transactions, checksummed persistence, automatic startup, profile selection, visibility preferences, and six translations. These tests are not a guarantee of compatibility. Full PCH-1000/PCH-2000 coverage, other firmware combinations, concurrent plugins, suspend/resume and game transitions remain incompletely validated. PS TV/HDMI is not supported. For supervised suspend/resume testing of this patch, start with stock brightness on a spare console, choose a visible non-original profile, and check restoration after waking without opening Settings. Repeat short and long standby cycles. Stop after any shutdown, crash, black screen or incorrect restoration. Include model, firmware, other display plugins, exact reproduction steps and relevant diagnostic output when reporting bugs.

## Build from source

Install [VitaSDK](https://vitasdk.org/) with taiHEN stubs, Python 3 and CMake. The default configuration builds the two v0.2 core modules. To build the optional Quick Menu frontend, obtain `dev_pkg.zip` from the official [QuickMenuReborn V2.5 release](https://github.com/Ibrahim778/QuickMenuReborn/releases/tag/V2.5), extract it with `quickmenureborn/` and `vitasdk_stubs/` at the SDK directory root, and set `VDC_QMR_SDK`. For packaging, also download the official `QuickMenuReborn.suprx` and `qmr_plugin.rco` into the QMR assets directory (the script checks their SHA-256 hashes).

```sh
export VITASDK=/usr/local/vitasdk  # adjust to your installation
sh tests/run.sh
cmake -S . -B build-v0.2.1 -DCMAKE_BUILD_TYPE=Release \
  -DVDC_QUICK_MENU=ON -DVDC_QMR_SDK=/path/to/extracted/dev_pkg
cmake --build build-v0.2.1 -j4
sh tools/package_release.sh build-v0.2.1 /path/to/qmr-v2.5-assets
```

The two core binaries and the optional frontend are `displaycalibration-auto.skprx`, `displaycalibration-auto.suprx`, and `displaycalibration-quickmenu.suprx`. The packaging script produces a zip with checksums, configuration examples, documentation and the optional official framework. Older diagnostic sources and abandoned Night Shift/SceShell experiments are retained for development history, not built or packaged by default. To build the manual-only development suite set `-DVDC_BOOT_AUTO=OFF -DVDC_QUICK_API=OFF`; do not use old trial modules with the public release.

### Source formatting

Use the checked-in `.clang-format` configuration (clang-format 20) and Black for Python tools and tests.

## Acknowledgments

- [QuickMenuReborn](https://github.com/Ibrahim778/QuickMenuReborn) by Muhammad Ibrahim (MIT). Its unmodified V2.5 framework and RCO are included in the optional folder with the upstream license.
- [vita-libbaremetal](https://github.com/xerpi/vita-libbaremetal) — IFTU register research.
- [HENkaku](https://github.com/henkaku/henkaku) and [VitaTools](https://github.com/SKGleba/VitaTools) — native Settings integration references.
- [VitaSDK](https://github.com/vitasdk) — toolchain and platform headers.
