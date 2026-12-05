#!/bin/sh
# Installs the library into a throwaway prefix and builds tests/consumer
# against it, the way a service would: find_package, link the exported target,
# nothing else.
#
# This is the only check that covers the installed headers, mysqlwConfig.cmake,
# the exported target and - most importantly - the private linkage of the C
# client library. Building inside this source tree proves none of it.
#
# Usage: scripts/test-install.sh [directory to work in]
set -e

root=$(cd "$(dirname "$0")/.." && pwd)
work=${1:-$(mktemp -d)}

prefix="$work/prefix"
build="$work/build"
consumer="$work/consumer"

echo "== building and installing into $prefix =="
cmake -S "$root" -B "$build" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$prefix" \
    -DMYSQLW_BUILD_TESTS=OFF \
    -DMYSQLW_BUILD_EXAMPLES=OFF >/dev/null
cmake --build "$build" -j"$(nproc 2>/dev/null || echo 4)" >/dev/null
cmake --install "$build" >/dev/null

echo "== what was installed =="
(cd "$prefix" && find . -type f | sort | sed 's|^\./|  |')

echo
echo "== building the consumer against it =="
# The source tree is not on the prefix path, so a header found here is the
# installed one.
cmake -S "$root/tests/consumer" -B "$consumer" -DCMAKE_PREFIX_PATH="$prefix"
cmake --build "$consumer" -j"$(nproc 2>/dev/null || echo 4)"

echo
echo "== running it =="
"$consumer/consumer"

echo
echo "== and the same thing through pkg-config, for consumers without CMake =="
PKG_CONFIG_PATH="$prefix/lib/pkgconfig:$prefix/lib64/pkgconfig"
export PKG_CONFIG_PATH

pkg-config --print-errors --exists mysqlw
echo "  version:  $(pkg-config --modversion mysqlw)"
echo "  cflags:   $(pkg-config --cflags mysqlw)"
echo "  libs:     $(pkg-config --libs mysqlw)"

# The flags must actually build something. Printing them proves nothing: a
# semicolon separated CMake list printed into Libs looks plausible and links
# nothing, which is exactly the bug this check was written for.
"${CXX:-c++}" -std=c++11 -o "$work/pkgconfig-consumer" \
    "$root/tests/consumer/main.cpp" \
    $(pkg-config --cflags mysqlw) $(pkg-config --libs mysqlw)
"$work/pkgconfig-consumer"

# And what it hands a consumer must not include the client library's headers.
cflags=$(pkg-config --cflags mysqlw)
for directory in $(echo "$cflags" | tr ' ' '\n' | sed -n 's/^-I//p'); do
    if [ -f "$directory/mysql.h" ]; then
        echo "pkg-config gives consumers $directory, which holds mysql.h" >&2
        exit 1
    fi
done
echo "  checked:  no C client headers on a pkg-config consumer's include path"

echo
echo "== the installed library can be consumed, by CMake and by pkg-config =="
