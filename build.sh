#!/bin/sh
# Builds the plugin and the tests with Zig 0.17.1 (path to zig.exe in ZIG).
cd "$(dirname "$0")"; mkdir -p build
CC="cc -target x86_64-windows-gnu -O2"
"$ZIG" $CC -shared -s -Wall -Wextra -o build/RadioHaptics.asi radio_haptics.c -lkernel32 -lpsapi &
"$ZIG" $CC -w -o build/test_plugin.exe test/test_plugin.c -lkernel32 &
"$ZIG" $CC -w -o build/test_menu.exe test/test_menu.c -lkernel32 &
"$ZIG" $CC -w -shared -o build/vise-menu.asi test/mock_menu.c -lkernel32 &
wait
cp build/vise-menu.asi build/vise-menu.3.99.asi
