#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build-host
${CC:-cc} -std=c99 -O2 -Wall -Wextra -Werror -DVDC_HOST_TEST -Iinclude src/calibration.c src/layout.c src/iftu.c src/patterns.c tests/test_vdc.c -lm -o build-host/test_vdc
build-host/test_vdc
${CC:-cc} -std=c99 -O2 -Wall -Wextra -Werror -Iinclude src/calibration.c src/diagnostic_record.c tests/test_diagnostic_record.c -o build-host/test_diagnostic_record
build-host/test_diagnostic_record
${CC:-cc} -std=c99 -O2 -Wall -Wextra -Werror -DVDC_HOST_TEST -Iinclude src/iftu_pulse.c tests/test_iftu_pulse.c -o build-host/test_iftu_pulse
build-host/test_iftu_pulse
${CC:-cc} -std=c99 -O2 -Wall -Wextra -Werror -Iinclude src/calibration.c src/iftu_live_state.c tests/test_iftu_live.c -o build-host/test_iftu_live
build-host/test_iftu_live
${CC:-cc} -std=c99 -O2 -Wall -Wextra -Werror -DVDC_IFTU_LEVELS -Iinclude src/calibration.c src/iftu_live_state.c tests/test_iftu_live.c -o build-host/test_iftu_levels
build-host/test_iftu_levels
python3 tools/gen_menu.py build-host/menu.xml
python3 tests/check_menu.py build-host/menu.xml
python3 tests/check_localization.py
python3 tools/gen_menu.py build-host/menu-localized.xml --iftu-levels --c-source=build-host/menu-localized.c
${CC:-cc} -std=c99 -O2 -Wall -Wextra -Werror -Iinclude -idirafter "${VITASDK:-/usr/local/vitasdk}/arm-vita-eabi/include" build-host/menu-localized.c tests/test_menu_locale.c -o build-host/test_menu_locale
build-host/test_menu_locale
${CC:-cc} -std=c99 -O2 -Wall -Wextra -Werror -Iinclude src/calibration.c src/suite.c src/night_shift.c src/brightness_curve.c tests/test_suite.c -o build-host/test_suite
build-host/test_suite
${CC:-cc} -std=c99 -O2 -Wall -Wextra -Werror -Iinclude -Itests/mocks src/calibration.c src/suite.c src/suite_settings.c tests/test_suite_settings.c -o build-host/test_suite_settings
build-host/test_suite_settings
${CC:-cc} -std=c99 -O2 -Wall -Wextra -Werror -Iinclude -Itests/mocks src/calibration.c src/suite.c src/manual_settings.c tests/test_manual_settings.c -o build-host/test_manual_settings
build-host/test_manual_settings
${CC:-cc} -std=c99 -O2 -Wall -Wextra -Werror -Iinclude src/calibration.c src/suite.c src/boot_read.c tests/test_boot_read.c -o build-host/test_boot_read
build-host/test_boot_read
${CC:-cc} -std=c99 -O2 -Wall -Wextra -Werror -Iinclude src/calibration.c src/suite.c src/boot_trial.c tests/test_boot_trial.c -o build-host/test_boot_trial
build-host/test_boot_trial
${CC:-cc} -std=c99 -O2 -Wall -Wextra -Werror -Iinclude src/boot_ready.c tests/test_boot_ready.c -o build-host/test_boot_ready
build-host/test_boot_ready
${CC:-cc} -std=c99 -O2 -Wall -Wextra -Werror -Iinclude src/calibration.c src/suite.c src/boot_auto.c tests/test_boot_auto.c -o build-host/test_boot_auto
build-host/test_boot_auto
${CC:-cc} -std=c99 -O2 -Wall -Wextra -Werror -Iinclude src/calibration.c src/quick_profile.c tests/test_quick_profile.c -o build-host/test_quick_profile
build-host/test_quick_profile
${CC:-cc} -std=c99 -O2 -Wall -Wextra -Werror -DVDC_BOOT_AUTO -DVDC_QUICK_API -Iinclude -Itests/mocks src/calibration.c src/suite.c src/boot_auto.c src/quick_profile.c src/manual_settings.c tests/test_auto_settings.c -o build-host/test_auto_settings
build-host/test_auto_settings
${CC:-cc} -std=c99 -O2 -Wall -Wextra -Werror -Iinclude -Itests/mocks src/quick_menu_visibility.c tests/test_quick_menu_visibility.c -o build-host/test_quick_menu_visibility
build-host/test_quick_menu_visibility
${CC:-cc} -std=c99 -O2 -Wall -Wextra -Werror -DVDC_QM_HOST_TEST -Iinclude -Itests/mocks src/quick_menu.c tests/test_quick_menu_ui.c -o build-host/test_quick_menu_ui
build-host/test_quick_menu_ui
${CC:-cc} -std=c99 -O2 -Wall -Wextra -Werror -Iinclude src/power_lifecycle.c tests/test_power_lifecycle.c -o build-host/test_power_lifecycle
build-host/test_power_lifecycle
${CC:-cc} -std=c99 -O2 -Wall -Wextra -Werror -DVDC_SUITE -DVDC_IFTU_LEVELS -DVDC_POWER_HOST_TEST -Iinclude -Itests/mocks src/calibration.c src/iftu_live_state.c src/iftu_live.c src/power_lifecycle.c src/power_gate.c tests/test_power_gate.c -o build-host/test_power_gate
build-host/test_power_gate resolve
build-host/test_power_gate hook
build-host/test_power_gate
