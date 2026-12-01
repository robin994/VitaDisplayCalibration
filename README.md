# VitaDisplayCalibration v0.1.0

**Public alpha / pre-release — experimental kernel plugin for modified PS Vita systems.**

Use a spare console, not your daily driver. Know how to boot with taiHEN plugins disabled before installing. The original prototype caused system crashes; this release uses a different, device-tested RAM/syscall and display-update architecture, with configuration writes in user mode.

## Features

- Native Settings integration under Sound & Display > Display calibration.
- Automatic language selection: English, Italian, French, Spanish, German and Portuguese (both system variants use the European Portuguese translation). English fallback for every other language.
- Color temperature, hue, saturation, RGB gain contrast, individual RGB white-balance gains, green/magenta tint and blue-light reduction.
- Experimental black and white clamps and shadow lift, with bounded CSC1 register values.
- Original, Natural, Warm, Cool, Vivid, Night and Custom profiles.
- Automatic parameter saving in two checksummed files. Calibration must be enabled manually after every reboot.

Temperature values are estimates relative to the neutral RGB setting, not measured white points. Contrast is RGB gain, not midpoint-pivot contrast. System-wide nonlinear gamma, a new inversion control, automatic boot/resume activation and the separate visual calibration app are not included. Use the existing Sony accessibility option for inversion with this plugin disabled.

## Validation status

The preceding RGB build was exercised on one real handheld Vita: menu injection, changing temperature/hue/saturation, parameter persistence, a grayscale pulse and live color correction worked. The advanced levels and multilingual menu in this exact package have passed automated host tests and VitaSDK compilation; their full behavior on physical hardware is not yet confirmed. Other panel types, firmware revisions, game transitions, concurrent display plugins, and suspend/resume remain unverified. This is not a stable release.

## Install

Download `VitaDisplayCalibration-v0.1.0.zip` from the [GitHub release](https://github.com/robin994/VitaDisplayCalibration/releases/tag/v0.1.0) and extract it. You only need the two plugin files and the configuration example; no VPK is required.

1. Make a separate backup of your active taiHEN config.txt. If ux0:tai/config.txt exists, check whether it is the active configuration; otherwise use ur0:tai/config.txt. Do not overwrite the entire file.
2. Disable previous VitaDisplayCalibration entries and any other color-matrix or display-calibration plugin that could conflict. Leave unrelated plugins unchanged.
3. Copy `displaycalibration.skprx` and `displaycalibration.suprx` to `ur0:tai/`.
4. Merge the two lines from `config-example.txt` into the existing `*KERNEL` and `*NPXS10015` sections. Do not create duplicate sections or load two versions at once.
5. Reboot. Open Settings > Sound & Display > Display calibration, or the equivalent translated label. With calibration disabled, choose a profile or change the values. Reopen Settings after changing the console language.
6. Enable calibration manually and keep the display on. Reopen the calibration menu to refresh Hardware status. Disable before sleep, shutdown, switching color-related Sony settings or testing another display plugin.

## Restore and uninstall

Select Calibration > Restore original colors to request restoration, or select the Original profile. Verify that the screen looks normal and the status is Disabled before leaving the test. If the driver reports an error, a reboot with the plugin disabled is the fallback; no display correction is enabled automatically on boot. If the system is unresponsive, use your normal forced shutdown/recovery procedure. On supported Ensō/taiHEN setups, holding L during boot skips plugin loading. Restore the backed-up config (or remove only the two VitaDisplayCalibration entries), then reboot. Delete the two PRX files only after unloading them. The saved settings can be retained or removed separately (`ux0:data/vdc-test3-a.cfg` and `ux0:data/vdc-test3-b.cfg`).

## Tester checklist

- Report model (PCH-1000 OLED or PCH-2000 LCD), real firmware, HENkaku/Ensō setup and other relevant display plugins. PS TV/HDMI is not supported by this alpha.
- Verify the translated menu and report language, garbled text, clipped labels or missing controls. For unsupported languages, verify English fallback.
- Begin with Original. Enable calibration, test one adjustment at a time (e.g. temperature 4500 K, saturation 0%, hue +15 degrees), then restore the original colors. Use small steps for black/white limits and shadow lift. Verify that the screen remains visible and the adjustment behaves as expected.
- Verify behavior in LiveArea and a game while the screen stays on. Use Reapply settings if the stock driver restores the matrix. Disable calibration before suspend/resume; report any loss of settings or unexpected behavior. Do not attempt active-suspend stress tests until that path has been implemented and reviewed.
- Verify that values survive a complete reboot but calibration starts disabled.
- Stop after any crash, black screen, flicker or incorrect restoration. Include the exact steps, error code and relevant portion of `ux0:data/vdc-diagnostic.log` (inspect it before sharing; do not include unrelated system logs or personal information).

## How it works

The kernel module owns the handheld display engine (IFTU) CSC1 transform for the two display planes when calibration is explicitly enabled. It constructs a fixed-point 3×3 RGB matrix and bounded offset/clamp values, applies updates in a dedicated kernel worker at vertical blank, checks register readback, and restores the measured identity state on disable. Unknown native matrices are rejected; concurrent changes are checked before writing. These checks reduce risk but do not guarantee safe recovery on every firmware or after a display power transition. No panel LUT, CSC enable, framebuffer, HDMI or panel-power registers are modified.

The user-mode taiHEN plugin hooks the native Settings XML loader and registry handlers, inserts a submenu, selects the language from the system registry and communicates with the kernel via scalar-only syscalls. Parameter persistence is performed in user mode with two alternating checksummed records. The enabled state is never persisted. If the stock display driver overwrites the matrix, the current alpha does not continuously reapply it.

## Build from source

Install [VitaSDK](https://vitasdk.org/) with taiHEN development stubs, Python 3 and CMake. From the repository root (macOS/Linux):

```sh
export VITASDK=/usr/local/vitasdk  # adjust to your installation
sh tests/run.sh
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release -j4
sh tools/package_release.sh build-release
```

The default CMake configuration builds the two current release modules, `build-release/displaycalibration.skprx` and `build-release/displaycalibration.suprx`. The packaging script produces a zip in that directory. The host tests cover fixed-point transforms, configuration integrity, simulated register transactions, restore paths, all 7,056 level combinations, native XML layout and six languages. They do not substitute for testing on a physical console. Earlier diagnostic and superseded prototype sources are retained for development history; the old crash-prone backend is not part of this release and cannot be built accidentally with the default configuration.

### Source formatting

Use the checked-in `.clang-format` configuration for C sources and headers (clang-format 20), and Black for Python tools and tests:

```sh
git ls-files -z '*.c' '*.h' | xargs -0 clang-format -i
git ls-files -z '*.py' | xargs -0 black
```

## Acknowledgments

- [vita-libbaremetal](https://github.com/xerpi/vita-libbaremetal) — IFTU register research.
- [HENkaku](https://github.com/henkaku/henkaku) and [VitaTools](https://github.com/SKGleba/VitaTools) — native Settings integration references.
- [VitaSDK](https://github.com/vitasdk) — toolchain and platform headers.

## Package

This archive includes only the two matching taiHEN modules, this README, a configuration example and SHA-256 checksums. No firmware, third-party binaries, test-console configuration, diagnostic logs or legacy VPK are included.
