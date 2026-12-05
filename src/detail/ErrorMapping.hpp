// src/detail/ErrorMapping.hpp - native error numbers to exception types.
#ifndef MYSQLW_DETAIL_ERRORMAPPING_HPP
#define MYSQLW_DETAIL_ERRORMAPPING_HPP

#include <string>

#include "detail/Native.hpp"

namespace mysqlw {
namespace detail {

/// Throws the exception that fits this error. Never returns.
void throwNativeError(unsigned int code,
                      const char* sqlState,
                      const char* message,
                      const std::string& context);

/// Reads the error off a connection and throws. Never returns.
void throwFromConnection(MYSQL* connection, const std::string& context);

/// Reads the error off a statement and throws. Never returns.
void throwFromStatement(MYSQL_STMT* statement, const std::string& context);

/// True when the error means the connection is no longer usable, so that the
/// caller can mark it broken and the pool can throw it away.
bool isConnectionFatal(unsigned int code);

} // namespace detail
} // namespace mysqlw

#endif // MYSQLW_DETAIL_ERRORMAPPING_HPP
