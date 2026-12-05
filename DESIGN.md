# Design

## The problem

We have a MariaDB/MySQL C client library that works well and that we are not
going to replace. We also have C++ services that should never see it. Today the
C API leaks into service code, which means every call site has to think about
`MYSQL*` lifetimes, `MYSQL_BIND` arrays, truncation flags and error numbers,
and gets them subtly wrong.

This library is the boundary. On one side: `mysql.h`. On the other: ordinary
C++ types.

## Constraints

| Constraint | Consequence |
| --- | --- |
| CentOS 7 is the oldest supported platform | C++11, gcc 4.8.5, CMake 3.10 as the floor |
| `libmysqlclient` as shipped by MariaDB (5.5.x on CentOS 7 base) | only the common subset of the C API is used; no 5.6+/10.x-only calls |
| Correctness outranks convenience | strict conversions, explicit lossy operations, exceptions on anything unexpected |
| Multi-threaded services | a connection pool, and the client library's per-thread setup handled internally |

## The rule the design serves

**No public header mentions the C client library.** Not in a type, not in a
macro, not in an `#include`. This is enforced two ways:

1. `ctest -R header_isolation` greps every public header for `mysql.h`,
   `MYSQL_*`, `my_bool` and friends.
2. The test and example targets link `mysqlw` but are never given the client
   library's include directory, so a public header that included `<mysql.h>`
   would simply fail to compile.

`MySQLClient::MySQLClient` is linked `PRIVATE`, so consumers inherit the link
requirement but not the include path.

## Decisions

### C++11, with its own `optional`

`std::optional` arrived in C++17. `mysqlw::Nullable<T>` fills in, with one
deliberate difference from `std::optional`: dereferencing an empty `Nullable`
throws `NullValueError` rather than being undefined behaviour. A NULL read as
if it were a value is exactly the bug this library exists to prevent.

### Errors are exceptions

Service call sites stay readable, and a failure cannot be ignored by forgetting
to check a return value. The hierarchy mirrors how callers actually branch:

```
Error                       (everything, derives from std::runtime_error)
├── ConnectionError         connect failed, or the connection was lost
├── TimeoutError            a client-side timeout expired
├── QueryError              the server rejected the statement
│   ├── ConstraintError     unique key, foreign key, NOT NULL, CHECK
│   ├── DeadlockError       we were the deadlock victim  (always retryable)
│   └── LockTimeoutError    lock wait timeout             (retryable)
├── DataError               a problem with a value rather than the statement
│   ├── NullValueError      a NULL was read as a value
│   ├── TypeMismatchError   the column cannot produce the requested C++ type
│   ├── OutOfRangeError     the value does not fit the requested type
│   └── TruncationError     data was, or would have been, truncated
├── UsageError              the library was used wrongly: a caller bug
├── TransactionError        transaction state problem
├── PoolError               the pool is closed, or no connection in time
└── LibraryError            client library initialisation problem
```

Every `Error` carries the coarse `category()`, the `nativeCode()` (the server's
or client's error number), the `sqlState()`, and `isRetryable()` — true only
for deadlocks, lock timeouts and lost connections, so retry loops can be
written without pattern-matching on error numbers in service code.

### Types that can hold what the server actually stores

A wrapper that cannot represent a value the database holds is worse than no
wrapper, because the failure surfaces far from the cause.

- **`Blob` is not `std::string`.** Binary and character data are different
  things, and embedded NUL bytes must survive.
- **`Date` can hold `0000-00-00`**, and `2024-02-31`, because MySQL 5.x can
  store both. Component ranges are validated; calendar validity is a separate
  question you can ask with `isValidCalendarDate()`.
- **`Time` is a signed duration**, `-838:59:59` to `838:59:59`, not a clock
  reading. `DateTime` *is* a clock reading, so its hour is 0..23.
- **`Decimal` is exact text.** `DECIMAL(20,6)` does not survive a round trip
  through `double`, so the conversion is never implicit: `get<double>()` on a
  DECIMAL column throws and tells you to call `asDecimal().toDouble()` if that
  is really what you want.

### Reads are strict

`Value::get<T>()` succeeds only when `T` can hold the stored value exactly:

- integers are range-checked in both directions, including the signed/unsigned
  crossover;
- `get<bool>()` accepts only 0 and 1;
- `get<double>()` refuses integers above 2^53, which a double cannot hold
  exactly;
- `get<float>()` refuses any value that would not round trip;
- `get<std::string>()` refuses a binary column, and points at `get<Blob>()`;
- temporal types do not silently convert into one another;
- a NULL throws `NullValueError`; `getOpt<T>()` returns an empty `Nullable`
  instead.

Every refusal is an exception with a message that names the actual and the
requested type.

### The API surface

- `Library` — one-time client library initialisation and the per-thread
  `mysql_thread_init`/`mysql_thread_end` dance, handled internally so no
  service ever has to know about it.
- `ConnectionConfig` — host/socket, credentials, charset (utf8mb4 by default),
  connect/read/write timeouts, explicit `sql_mode`, init commands. Auto-reconnect
  is off: silently reconnecting mid-transaction loses writes.
- `Connection` — RAII, move-only, not thread-safe (and it checks: concurrent
  use throws `UsageError` rather than corrupting the protocol).
- `Statement` — server-side prepared statements, the only way to run SQL.
  Parameters are bound, never interpolated, so SQL injection is impossible by
  construction. Parameter data is copied into the statement, so no caller
  buffer has to outlive the call.
- `ResultSet` / `Row` — materialised by default, so rows outlive the statement
  and lifetime mistakes cannot happen; variable-length columns are fetched with
  their exact length in a second pass, which is the only approach that is
  correct for `TEXT`/`BLOB`. A streaming variant is available for large results.
- `Transaction` — RAII, rolls back if neither committed nor rolled back,
  savepoints, isolation levels. Nesting throws rather than pretending.
- `ConnectionPool` — the piece services talk to. Health-checks on acquire,
  rolls back and resets session state on return, discards broken connections,
  bounded wait with `PoolError` on timeout.

Still to come: a streaming result for queries too large to hold in memory.
Everything above is implemented and tested.

### Two things the tests found that review had not

Worth recording, because they are the reason the integration suite is as
thorough as it is.

**A `TIME` of 838:59:59 arrived as 70:59:59.** The binary protocol carries a
TIME's hour in a single byte and whole days in a separate field. The client
library recombines them when reading but does not split them when writing, so
an hour of 838 was sent as `838 & 0xff`. Unit tests could not have caught this;
only a round trip through a real server could.

**`query()` on an INSERT threw, but the row was already written.** The mistake
was detected after executing. The prepare response already says whether a
statement returns rows, so `query()` and `execute()` now refuse each other's
statements before anything runs, and a misuse changes nothing.

### Deliberate asymmetries

A few places where the obvious thing was not chosen, with the reason:

- **`ResultSet::single()` returns a `Row` by value**, while `at()` and the
  iterators return references. `single()` is the one accessor people reach for
  on a temporary - `connection.query(...).single()` - where a reference would
  dangle. Returning by value makes `const Row& row = ...single();` safe through
  lifetime extension. A `Row` is a vector and a shared pointer, so the copy is
  cheap.
- **Destroying a `Transaction` rolls back; destroying a `Savepoint` releases.**
  A savepoint going out of scope means "this nested step finished"; a
  transaction going out of scope without a commit means "nobody said this was
  alright".
- **The connection's thread guard is re-entrant.** Nested operations within one
  thread are ordinary, and only a *second* thread is an error.
- **`get<float>()` refuses a value it cannot hold exactly.** A `FLOAT` column is
  fetched as a double, which holds every float exactly, so a genuine FLOAT round
  trips; a real DOUBLE does not, and is refused rather than rounded.

### Internal structure

```
include/mysqlw/      public headers: no mysql.h, ever
src/                 implementation
src/detail/          the only place <mysql.h> appears
tests/unit/          no database needed
tests/integration/   needs a live server
```

`Connection` holds its native handle through a `shared_ptr` to an internal
control block, and `Statement` and `Row` keep a reference to it. A statement
can therefore never outlive its connection's handle, whatever order the caller
destroys things in.
