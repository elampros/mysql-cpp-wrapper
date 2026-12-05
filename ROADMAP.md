# Open items

What is not done, as of 0.1.0. Written down so that none of it is discovered
later by someone trusting the README.

Everything here is a gap in coverage or scope, not a known defect. The library
is green across its whole support matrix: see the [CI
workflow](.github/workflows/ci.yml) and `scripts/test-matrix.sh`.

## Deliberately deferred

### Streaming results

`Connection::query()` materialises the whole result set. There is no
`Statement::stream()` yet, so a query whose result does not fit in memory has
no answer in this library.

Deferred by decision on 2026-12-05, not forgotten. What it will need:

- `mysql_stmt_fetch` row by row with no `mysql_stmt_store_result` beforehand.
- The two-pass variable-length read already in `StatementImpl` works
  unchanged per row; the buffers simply cannot be reused across rows that are
  still referenced.
- **An open stream reserves the connection.** Nothing else may be executed on
  it until the stream is drained or closed. That makes the pool the real
  design problem: returning a connection with a half-read result set must not
  hand the next borrower a protocol in the middle of a sentence. The same
  place that already sends `ROLLBACK` on return has to close an open stream
  first.
- Its own tests: a partially-read stream abandoned by an exception, a stream
  outliving the `Statement` that made it, and a stream whose connection is
  killed from another session.

## Untested surface

Each of these is written and plausibly correct, and that is exactly the
problem: nothing proves it.

| What | State |
| --- | --- |
| Stored procedures and multiple result sets | `StatementImpl.cpp` handles `mysql_stmt_next_result`, and `query()`/`execute()` keep a post-execute check specifically as a backstop for `CALL`. No test calls a procedure. |
| TLS | `ConnectionConfig` has `tlsCertificateAuthority()`, `tlsCertificate()`, `tlsKey()` and `verifyServerCertificate()`. No test connects over TLS, so the options are passed to `mysql_options` untested, including the one that matters: that a bad certificate is refused rather than ignored. |
| Shared library build | `BUILD_SHARED_LIBS=ON` is handled where it affects the pkg-config file, and never built. Visibility of the `detail` symbols has had no thought at all. |
| Sanitizers | No ASan, UBSan or TSan run exists. TSan on the pool and on `ThreadSetup` is the one most likely to find something. |
| Platforms other than Linux | Not attempted and not claimed. |

## Housekeeping

- **The copyright holder in [LICENSE](LICENSE)** reads `Lefteris`, taken from
  the local git configuration. It should say whatever it is meant to say,
  a person or a company, before anyone relies on it.
- **No API stability promise yet.** 0.1.0 is a starting point; the names are
  expected to move.
