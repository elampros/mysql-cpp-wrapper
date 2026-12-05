#!/bin/sh
# Runs the whole suite across the combinations we claim to support.
#
#   this machine's toolchain  x  MariaDB 10.11
#   this machine's toolchain  x  MariaDB 5.5
#   CentOS 7, gcc 4.8.5, client 5.5  x  MariaDB 10.11
#   CentOS 7, gcc 4.8.5, client 5.5  x  MariaDB 5.5
#
# Needs docker and docker compose. Takes a few minutes the first time, because
# it builds the CentOS 7 image from the archived repositories.
#
# Usage: scripts/test-matrix.sh [--keep-servers]
set -e

root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root"

keep_servers=no
[ "$1" = "--keep-servers" ] && keep_servers=yes

compose="docker compose -f docker/docker-compose.yml"

cleanup() {
    if [ "$keep_servers" = "no" ]; then
        echo
        echo "== stopping the test servers =="
        $compose --profile legacy down -v >/dev/null 2>&1 || true
    fi
}
trap cleanup EXIT

echo "== starting the test servers =="
$compose --profile legacy up -d mariadb mariadb55

wait_for() {
    container=$1
    name=$2
    i=0
    while [ $i -lt 120 ]; do
        if docker exec "$container" mysql -umysqlw -pmysqlw mysqlw_test -e "SELECT 1" \
            >/dev/null 2>&1; then
            echo "   $name is ready"
            return 0
        fi
        i=$((i + 1))
        sleep 1
    done
    echo "   $name did not become ready" >&2
    return 1
}

wait_for "$($compose ps -q mariadb)" "MariaDB 10.11 (port 3307)"
wait_for "$($compose ps -q mariadb55)" "MariaDB 5.5 (port 3308)"

run_suite() {
    port=$1
    label=$2
    echo
    echo "-- integration against $label --"
    MYSQLW_TEST_HOST=127.0.0.1 \
    MYSQLW_TEST_PORT="$port" \
    MYSQLW_TEST_USER=mysqlw \
    MYSQLW_TEST_PASSWORD=mysqlw \
    MYSQLW_TEST_DATABASE=mysqlw_test \
        build-matrix/tests/mysqlw_integration_tests | tail -3
}

echo
echo "===================================================================="
echo " this machine's toolchain"
echo "===================================================================="
cmake -S . -B build-matrix -DCMAKE_BUILD_TYPE=RelWithDebInfo -DMYSQLW_WERROR=ON >/dev/null
cmake --build build-matrix -j"$(nproc 2>/dev/null || echo 4)" >/dev/null
echo "-- unit --"
build-matrix/tests/mysqlw_unit_tests | tail -3
echo "-- header isolation --"
cmake -DMYSQLW_INCLUDE_DIR=include -P cmake/CheckHeaderIsolation.cmake
run_suite 3307 "MariaDB 10.11"
run_suite 3308 "MariaDB 5.5"

echo
echo "===================================================================="
echo " CentOS 7: gcc 4.8.5, libmysqlclient 5.5, cmake3"
echo "===================================================================="
docker build -q -f docker/Dockerfile.centos7 -t mysqlw-centos7 docker/ >/dev/null
docker run --rm --network host -v "$root:/src:ro" mysqlw-centos7 sh -c '
set -e
cp -r /src /build && cd /build && rm -rf build build-matrix
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo >/dev/null 2>&1
cmake --build build -j4 >/dev/null
echo "gcc $(gcc -dumpversion), client $(mysql_config --version)"
echo "-- unit --"
./build/tests/mysqlw_unit_tests | tail -3
for port in 3307 3308; do
    echo "-- integration against port $port --"
    MYSQLW_TEST_HOST=127.0.0.1 MYSQLW_TEST_PORT=$port MYSQLW_TEST_USER=mysqlw \
    MYSQLW_TEST_PASSWORD=mysqlw MYSQLW_TEST_DATABASE=mysqlw_test \
        ./build/tests/mysqlw_integration_tests | tail -3
done'

echo
echo "== the whole matrix passed =="
