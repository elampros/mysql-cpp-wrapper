# mysql-cpp-wrapper

A C++11 wrapper around the MariaDB/MySQL C client library, for services that
should never see a `MYSQL*`.

The C driver is good and we keep it. What we do not keep is its API spreading
through the service layer: raw handles, `MYSQL_BIND` arrays, truncation flags,
manual escaping and error numbers. This library is the only code that talks to
it.

**No public header mentions the C client library.** That is a tested property,
not an intention — see [DESIGN.md](DESIGN.md).

## Status

Early. The value layer is done and tested; the connection layer is next.

| Component | State |
| --- | --- |
| `Error` — exception hierarchy with categories, SQLSTATE, retryability | done |
| `Nullable<T>` — an `optional` for C++11 | done |
| `Blob`, `Date`, `Time`, `DateTime`, `Decimal` | done |
| `Value` — strict, range-checked field access | done |
| `Library`, `ConnectionConfig`, `Connection` | next |
| `Statement`, `ResultSet`, `Row` | next |
| `Transaction`, `ConnectionPool` | next |

## Requirements

- A C++11 compiler. gcc 4.8.5 (CentOS 7, no devtoolset) is the floor.
- CMake 3.10 or newer. On CentOS 7 that means `cmake3` from EPEL.
- MariaDB or MySQL client development files: `mariadb-devel` on CentOS 7,
  `libmariadb-dev` on Debian/Ubuntu.

## Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Useful options:

| Option | Default | Meaning |
| --- | --- | --- |
| `MYSQLW_BUILD_TESTS` | `ON` | build the unit and integration tests |
| `MYSQLW_BUILD_EXAMPLES` | `ON` | build the examples |
| `MYSQLW_WERROR` | `OFF` | treat warnings as errors |
| `MYSQLW_MYSQL_CONFIG` | — | path to `mysql_config`/`mariadb_config`, when it is not on `PATH` |

## Use from CMake

```cmake
find_package(mysqlw REQUIRED)
target_link_libraries(my_service PRIVATE mysqlw::mysqlw)
```

Your service gets `mysqlw`'s headers and nothing else: the client library is
linked privately, so `mysql.h` is not on your include path and cannot creep
back into your code.

## Tests

- `ctest -R unit` — no database required.
- `ctest -R header_isolation` — fails if a public header mentions the C API.
- Integration tests need a live server; see below. They are the real proof, so
  they cover the full type matrix, transactions, deadlocks, connection loss and
  pool behaviour under concurrency.

## Licence

Not yet chosen.
