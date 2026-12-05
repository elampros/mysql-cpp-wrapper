// src/detail/ThreadSetup.hpp - process and per-thread registration.
#ifndef MYSQLW_DETAIL_THREADSETUP_HPP
#define MYSQLW_DETAIL_THREADSETUP_HPP

#include <string>

namespace mysqlw {
namespace detail {

/// Makes sure the client library is initialised and the calling thread is
/// registered with it. Called at the top of every operation that touches the C
/// API; cheap after the first call in a thread.
///
/// Throws LibraryError when the client library cannot be initialised.
void ensureReady();

/// Sends a message to the installed log handler, if any. Never throws.
/// Used where an exception cannot escape, which is to say in destructors.
void logMessage(const std::string& message);

} // namespace detail
} // namespace mysqlw

#endif // MYSQLW_DETAIL_THREADSETUP_HPP
