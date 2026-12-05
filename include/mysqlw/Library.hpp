// mysqlw/Library.hpp - the client library's global and per-thread setup.
//
// The C client library needs mysql_library_init() once per process and
// mysql_thread_init()/mysql_thread_end() around every thread that touches it.
// Getting that wrong produces memory leaks and, with some builds, crashes at
// thread exit. The wrapper does all of it for you: every entry point makes
// sure the process and the calling thread are registered, and a thread-local
// guard unregisters the thread when it ends.
//
// This header exists so that a service *can* take control when it wants to,
// not because it has to.
#ifndef MYSQLW_LIBRARY_HPP
#define MYSQLW_LIBRARY_HPP

#include <functional>
#include <string>

namespace mysqlw {

/// Receives diagnostics the library cannot report by throwing, which means
/// failures inside destructors: a rollback that could not be sent, a
/// connection that could not be closed cleanly. Without a handler these are
/// silently discarded, so setting one is strongly recommended.
///
/// The handler must not throw. It may be called from any thread, and must
/// therefore be thread-safe.
typedef std::function<void(const std::string& message)> LogHandler;

/// Installs the handler, replacing any previous one. Pass an empty function to
/// remove it. Safe to call at any time.
void setLogHandler(LogHandler handler);

/// Process-wide client library state.
class Library {
public:
    /// Initialises the client library. Idempotent and thread-safe; called
    /// automatically before any connection is opened, so you only need it if
    /// you want the initialisation to happen at a moment of your choosing.
    static void initialise();

    /// Releases the client library's global resources. Optional. Call it at
    /// the very end of the process, after every Connection, Statement,
    /// ResultSet and ConnectionPool has been destroyed; using the library
    /// afterwards is undefined. It is not called automatically, because doing
    /// so during static destruction is not safe in a library.
    static void shutdown();

    /// The client library version, for example "5.5.68" or "10.11.14".
    static std::string clientVersion();

    /// The same version as a number, as the client library reports it:
    /// major * 10000 + minor * 100 + patch.
    static unsigned long clientVersionNumber();

    /// True when the client library was built with thread support. A false
    /// here makes the connection pool unusable, and the wrapper refuses to
    /// create one rather than corrupt memory.
    static bool isThreadSafe();

    /// Registers the calling thread with the client library for the lifetime
    /// of the object. You do not need this: the wrapper registers every thread
    /// that calls it and unregisters it when the thread ends. It is here for
    /// the case where a thread's registration must be released at a specific
    /// point rather than at thread exit.
    class ThreadScope {
    public:
        ThreadScope();
        ~ThreadScope();

    private:
        ThreadScope(const ThreadScope&);
        ThreadScope& operator=(const ThreadScope&);
    };

private:
    Library();
};

} // namespace mysqlw

#endif // MYSQLW_LIBRARY_HPP
