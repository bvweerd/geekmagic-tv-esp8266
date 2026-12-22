#!/usr/bin/env bash
# Builds the firmware as a Linux program, with the emulator from the ESP8266 Arduino core and stand-ins for the
# display and the WiFi portal (stubs/). Run "pio run" first: that downloads ArduinoJson and writes web_pages.h.
# Result: test/host/build/smartclock
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
build="$here/build"
core="$build/core"
core_version=3.1.2 # The version in platform espressif8266 4.2.1

if [ ! -f "$core/.patched" ]; then
    rm -rf "$core"
    git -c advice.detachedHead=false clone -q --depth 1 -b "$core_version" https://github.com/esp8266/Arduino "$core"
    git -C "$core" submodule update -q --init --depth 1 \
        libraries/ESP8266SdFat libraries/LittleFS/lib/littlefs tools/sdk/ssl/bearssl
    mock="$core/tests/host/common"
    # glibc 2.38 and later have these functions themselves
    sed -i '/size_t strlc\(at\|py\)(/d' "$mock/mock.h"
    : > "$mock/strl.cpp"
    # The emulated EEPROM ignored the address
    sed -i 's/= read(i);/= read(address + i);/; s/write(i, /write(address + i, /' "$mock/EEPROM.h"
    grep -q 'read(address + i)' "$mock/EEPROM.h"
    grep -q 'write(address + i, ' "$mock/EEPROM.h"
    # A connection closed by the other side was never noticed: "read nothing" was the same as "nothing yet"
    sed -i '/^ssize_t mockFillInBuf/,/^}/ s/^        return 0;/        return ccinbufsize ? 0 : -1;/' "$mock/ClientContextSocket.cpp"
    grep -q 'return ccinbufsize ? 0 : -1;' "$mock/ClientContextSocket.cpp"
    # Reading flash gave random bytes; the updater checks what it wrote
    python3 - "$mock/MockEsp.cpp" <<'PYTHON'
import re, sys
path = sys.argv[1]
text = open(path).read()
for name, copy in (("Write", "memcpy(flash + offset % sizeof(flash), data, size);"),
                   ("Read", "memcpy(data, flash + offset % sizeof(flash), size);")):
    text, count = re.subn(r"(::flash%s\([^)]*\)\n\{)\n[^}]*\}" % name, r"\1\n    %s\n    return true;\n}" % copy, text)
    assert count == 2, name
first = "bool EspClass::flashWrite"
text = text.replace(first, "static uint8_t flash[5 * 1024 * 1024];\n\n" + first, 1)
open(path, "w").write(text)
PYTHON
    touch "$core/.patched"
fi

rm -f "$build/smartclock" # make would find it and conclude that there is nothing to do
cp "$here/smartclock.ino" "$build/smartclock.ino"
sources=$(find "$root/src" -name '*.cpp' | tr '\n' ' ')
make -C "$core/tests/host" -j"${JOBS:-4}" FORCE32=0 R=noexec \
    USERCXXSOURCES="$sources" \
    ULIBDIRS="$here/stubs:$root/.pio/libdeps/nodemcuv2/ArduinoJson:$root/src" \
    "$build/smartclock" > "$build/build.log" 2>&1 || { grep -E 'error|undefined' -A3 "$build/build.log" | head -60; exit 1; }
ln -sf "$core/tests/host/bin/$build/smartclock" "$build/smartclock"
echo "Built $build/smartclock"
