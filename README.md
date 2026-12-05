# mysql-cpp-wrapper

[![CI](https://github.com/elampros/mysql-cpp-wrapper/actions/workflows/ci.yml/badge.svg)](https://github.com/elampros/mysql-cpp-wrapper/actions/workflows/ci.yml)

A C++11 wrapper around the MariaDB/MySQL C client library, for services that
should never see a `MYSQL*`.

The C driver is good and we keep it. What we do not keep is its API spreading
through the service layer: raw handles, `MYSQL_BIND` arrays, truncation flags,
manual escaping, per-thread initialisation and bare error numbers. This library
is the only code that talks to it.

**No public header mentions the C client library.** That is a tested property,
not an intention; see [Why you can trust that](#why-you-can-trust-that).

Correctness is the first priority and convenience the second. Where the two
disagree, this library throws an exception that names the problem rather than
guessing what you meant.

## What it looks like

```cpp
#include "mysqlw/mysqlw.hpp"

mysqlw::ConnectionConfig config;
config.host("db.internal").user("service").password(secret).database("billing");

mysqlw::Connection connection(config);

// Parameters, never string building. This name can contain anything at all.
connection.execute("INSERT INTO invoices (customer, total, due_on) VALUES (?, ?, ?)",
                   "O'Brien & Sons", mysqlw::Decimal("1234.56"), mysqlw::Date(2026, 12, 31));

const mysqlw::ResultSet invoices = connection.query(
    "SELECT id, total, note FROM invoices WHERE customer = ?", "O'Brien & Sons");

for (mysqlw::ResultSet::const_iterator row = invoices.begin(); row != invoices.end(); ++row) {
    const uint64_t id          = row->get<uint64_t>("id");
    const mysqlw::Decimal total = row->get<mysqlw::Decimal>("total");   // exact, never a double
    const mysqlw::Nullable<std::string> note = row->getOpt<std::string>("note");
    use(id, total, note.valueOr("(none)"));
}
```

A transaction is a scope:

```cpp
mysqlw::Transaction transaction = connection.begin();
connection.execute("UPDATE accounts SET balance = balance - ? WHERE id = ?", amount, from);
connection.execute("UPDATE accounts SET balance = balance + ? WHERE id = ?", amount, to);
transaction.commit();
// Anything thrown above rolls this back on the way out. No path leaves half of
// it done.
```

And a service holds a pool, not a connection:

```cpp
mysqlw::PooledConnection connection = application.database().acquire();
connection->execute("UPDATE accounts SET balance = ? WHERE id = ?", balance, accountId);
// Returned to the pool at the end of the scope, with anything still open
// rolled back before the next borrower sees it.
```

See [`examples/quickstart.cpp`](examples/quickstart.cpp) and
[`examples/service.cpp`](examples/service.cpp), both built by the ordinary build
so they cannot rot. The service example includes the one piece of plumbing no
wrapper can do for you: retrying a transaction the server rolled back, driven by
`Error::isRetryable()`.

## What it refuses to do

Each of these is a bug this library makes impossible rather than discouraged.

| It will not | Because |
| --- | --- |
| Interpolate a value into SQL | Parameters are the only way to pass data; there is no escaping function to misuse |
| Read a NULL as a value | `get<T>()` throws `NullValueError`; `getOpt<T>()` returns an empty `Nullable<T>` |
| Truncate a number or a string | Reads are range-checked both ways; the strict `sql_mode` default makes writes fail too |
| Turn a `DECIMAL` into a `double` | `get<double>()` on one throws and points at `asDecimal().toDouble()` |
| Treat bytes as text | `Blob` is not `std::string`; a binary column read with `get<std::string>()` throws |
| Guess at an ambiguous column name | Two columns called `id` in a join is an error, not a coin toss |
| Reconnect behind your back | Auto-reconnect is off: a transparent reconnect loses an open transaction silently |
| Nest transactions | An inner commit that does nothing is how data quietly disappears; use savepoints |
| Share a connection between threads | A second thread throws `UsageError` instead of corrupting the wire protocol |
| Hand out a connection with work left open | The pool rolls back on return, every time |

## Supported platforms

Every combination below is built and run on every push, and by
`scripts/test-matrix.sh` locally.

| | MariaDB 10.11 server | MariaDB 5.5 server |
| --- | --- | --- |
| gcc 13, Connector/C 10.11, CMake 3.28 | tested | tested |
| clang 18, Connector/C 10.11 | tested | tested |
| **gcc 4.8.5, libmysqlclient 5.5.68, cmake3 3.17 (CentOS 7)** | tested | tested |

CentOS 7 with no devtoolset is the floor, which is why this is C++11 with its
own `optional` and why only the common subset of the C API is used.

## Requirements

- A C++11 compiler. gcc 4.8.5 is the oldest supported.
- CMake 3.10 or newer. On CentOS 7 that means `cmake3` from EPEL.
- MariaDB or MySQL client development files: `mariadb-devel` on CentOS 7,
  `libmariadb-dev` on Debian and Ubuntu.

## Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j
ctest --test-dir build --output-on-failure
```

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

Your service gets this library's headers and nothing else: the client library is
linked `PRIVATE`, so `mysql.h` is not on your include path and cannot creep back
into your code.

## Tests

149 of them: 71 that need nothing, 78 that need a server.

```sh
ctest --test-dir build -R unit               # no database needed
ctest --test-dir build -R header_isolation   # fails if a public header leaks the C API

# With a server:
docker compose -f docker/docker-compose.yml up -d mariadb
MYSQLW_TEST_HOST=127.0.0.1 MYSQLW_TEST_PORT=3307 \
MYSQLW_TEST_USER=mysqlw MYSQLW_TEST_PASSWORD=mysqlw \
MYSQLW_TEST_DATABASE=mysqlw_test ctest --test-dir build -R integration --output-on-failure

# Or the whole matrix, every compiler and both servers:
scripts/test-matrix.sh

# And that the installed package can be consumed from outside this tree:
scripts/test-install.sh
```

`scripts/test-install.sh` installs into a throwaway prefix and builds
[`tests/consumer`](tests/consumer) against it as a separate project, by
`find_package` and by `pkg-config`. It is the only check that covers the
installed headers, the exported target and the private linkage, and it is the
one that proves a consumer's compilation has no C client library in it.

Without `MYSQLW_TEST_DATABASE` the integration tests report themselves as
skipped, so the suite stays green on a machine with no database. Set
`MYSQLW_FAIL_ON_SKIP=1` to turn a skip into a failure, which is what CI does: a
suite that skipped everything because it could not reach a server is a green
run that tested nothing.

The integration tests are the real proof, so they go after the things that are
easy to get wrong and hard to notice: every integer width at its limits in both
signednesses, `DECIMAL` to twenty significant digits, four-byte UTF-8, binary
data with embedded NUL bytes, a megabyte of `MEDIUMTEXT`, the full signed
`-838:59:59` to `838:59:59` `TIME` range, microseconds, the zero date, `BIT`,
`ENUM`, `SET`, `YEAR`, NULL in every kind of column, real deadlocks between two
threads, lock wait timeouts, a connection killed from another session, and
sixteen threads hammering a pool of four.

There is no third party test framework. The oldest platform we support makes
dependency-free the easier choice; `tests/Test.hpp` is all of it.

## Why you can trust that

The rule that service code never sees raw MySQL elements is enforced twice:

1. `ctest -R header_isolation` greps every public header for `mysql.h`,
   `MYSQL_*`, `my_bool` and friends, and fails the build if it finds one.
2. The test and example targets link the library but are **never given the C
   client library's include directory**. A public header that included
   `<mysql.h>` would simply fail to compile.
3. `tests/consumer` is built against an *installed* copy as a separate project,
   and its CMakeLists walks what the exported target gives its consumers,
   transitively, refusing any include directory that holds client headers. The
   distinction it turns on is `$<LINK_ONLY:...>`, which is exactly what
   separates a dependency linked `PRIVATE` from one a consumer inherits.

## What is not done

[ROADMAP.md](ROADMAP.md) lists the open items: streaming results, and the
parts of the surface that are written but not covered by a test. Nothing there
is a known defect, but nothing there should be trusted either.

## Design

[DESIGN.md](DESIGN.md) covers the decisions and why each was made: the error
hierarchy, the value types and what the server can store that naive ones cannot
hold, the strict conversion rules, and the internals.

## Licence

MIT. See [LICENSE](LICENSE).
