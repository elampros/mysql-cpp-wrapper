#include "detail/ThreadSetup.hpp"

#include <mutex>

#include "detail/Native.hpp"
#include "mysqlw/Error.hpp"
#include "mysqlw/Library.hpp"

namespace mysqlw {
namespace {

std::mutex& logMutex() {
    static std::mutex mutex;
    return mutex;
}

LogHandler& logHandler() {
    static LogHandler handler;
    return handler;
}

std::once_flag& libraryOnce() {
    static std::once_flag flag;
    return flag;
}

bool g_libraryInitialised = false;

void initialiseLibraryOnce() {
    // Zero arguments: we are a library and have no business parsing the
    // process's command line or reading my.cnf groups on its behalf.
    g_libraryInitialised = mysql_library_init(0, NULL, NULL) == 0;
}

/// Registers the calling thread with the client library and releases it when
/// the thread ends. One of these exists per thread, created on first use.
struct ThreadRegistration {
    ThreadRegistration() { mysql_thread_init(); }
    ~ThreadRegistration() { mysql_thread_end(); }
};

} // namespace

void setLogHandler(LogHandler handler) {
    std::lock_guard<std::mutex> lock(logMutex());
    logHandler() = handler;
}

namespace detail {

void ensureReady() {
    std::call_once(libraryOnce(), &initialiseLibraryOnce);
    if (!g_libraryInitialised) {
        throw LibraryError("mysql_library_init() failed; the MySQL/MariaDB client "
                           "library could not be initialised");
    }

    // A function-local thread_local: constructed the first time this thread
    // gets here, destroyed when the thread exits, which is exactly the
    // lifetime mysql_thread_init/mysql_thread_end need.
    static thread_local ThreadRegistration registration;
    (void)&registration;
}

void logMessage(const std::string& message) {
    LogHandler handler;
    {
        std::lock_guard<std::mutex> lock(logMutex());
        handler = logHandler();
    }
    if (!handler) { return; }
    try {
        handler(message);
    } catch (...) {
        // A log handler that throws is a bug in the handler, and we are most
        // likely inside a destructor. There is nowhere for this to go.
    }
}

} // namespace detail

// ---------------------------------------------------------------------------
// Library
// ---------------------------------------------------------------------------

void Library::initialise() { detail::ensureReady(); }

void Library::shutdown() { mysql_library_end(); }

std::string Library::clientVersion() {
    const char* version = mysql_get_client_info();
    return version == NULL ? std::string() : std::string(version);
}

unsigned long Library::clientVersionNumber() { return mysql_get_client_version(); }

bool Library::isThreadSafe() { return mysql_thread_safe() != 0; }

Library::ThreadScope::ThreadScope() {
    detail::ensureReady();
    mysql_thread_init();
}

Library::ThreadScope::~ThreadScope() { mysql_thread_end(); }

} // namespace mysqlw
