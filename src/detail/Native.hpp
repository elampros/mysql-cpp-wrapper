// src/detail/Native.hpp - the only door to the C client library.
//
// <mysql.h> is included here and nowhere else outside this directory. Anything
// the rest of the library needs from the C API passes through the helpers
// declared in this directory, in terms of the wrapper's own types.
//
// Version compatibility. The oldest client we support is the mariadb-devel
// 5.5.x that CentOS 7 ships; the newest in regular use is MariaDB
// Connector/C 10.x. Only their common subset is used. Two differences matter:
//
//   mysql_reset_connection()  does not exist in 5.5, so session state is reset
//                             with explicit SQL instead.
//   MYSQL_TYPE_JSON           does not exist in 5.5, so it is used under an
//                             #ifdef.
#ifndef MYSQLW_DETAIL_NATIVE_HPP
#define MYSQLW_DETAIL_NATIVE_HPP

#include <mysql.h>

namespace mysqlw {
namespace detail {

// The C API's boolean. MariaDB keeps my_bool; MySQL 8 dropped it for bool.
#if defined(MARIADB_BASE_VERSION) || defined(MARIADB_PACKAGE_VERSION) || \
    (defined(MYSQL_VERSION_ID) && MYSQL_VERSION_ID < 80000)
typedef my_bool NativeBool;
#else
typedef bool NativeBool;
#endif

/// The character set number the server uses for binary data. It is 63 in every
/// MySQL and MariaDB version, and it is how a BLOB is told from a TEXT.
const unsigned int kBinaryCharacterSet = 63;

} // namespace detail
} // namespace mysqlw

#endif // MYSQLW_DETAIL_NATIVE_HPP
