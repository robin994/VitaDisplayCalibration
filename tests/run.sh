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
