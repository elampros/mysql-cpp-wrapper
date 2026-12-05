// src/detail/ConnectionHandle.hpp - the native connection and its state.
//
// Everything that owns a piece of a connection - Connection, Statement,
// Transaction, Savepoint - holds a shared_ptr to one of these. A statement can
// therefore never outlive the handle it uses, whatever order the caller
// destroys its objects in.
#ifndef MYSQLW_DETAIL_CONNECTIONHANDLE_HPP
#define MYSQLW_DETAIL_CONNECTIONHANDLE_HPP

#include <stdint.h>

#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "detail/Native.hpp"
#include "mysqlw/ConnectionConfig.hpp"

namespace mysqlw {
namespace detail {

/// Implemented by anything that owns a native statement belonging to a
/// connection. When the connection is closed, every such statement has to be
/// closed first: the C API does not allow a statement to outlive its MYSQL.
class NativeStatementOwner {
public:
    virtual ~NativeStatementOwner() {}

    /// Closes the native statement and leaves the owner in a state where any
    /// further use throws rather than touching freed memory.
    virtual void detachFromConnection() = 0;
};

class ConnectionHandle {
public:
    /// Connects and applies every session setting in `config`.
    explicit ConnectionHandle(const ConnectionConfig& config);
    ~ConnectionHandle();

    const ConnectionConfig& config() const { return config_; }

    /// The native handle. Throws ConnectionError when the connection is closed.
    MYSQL* native();

    bool isOpen() const { return native_ != NULL; }

    /// True once an operation has failed in a way that leaves the connection
    /// unusable. Such a connection is never reused by the pool.
    bool isBroken() const { return broken_; }

    /// Records that the connection can no longer be trusted. The reason goes
    /// to the log handler.
    void markBroken(const std::string& reason);

    void close();

    /// Closes and connects again, for the pool's benefit. Clears the broken
    /// flag on success.
    void reopen();

    // -- Running internal SQL -----------------------------------------------

    /// Runs a statement that takes no parameters and returns no rows, with
    /// mysql_real_query rather than the prepared statement protocol. Used for
    /// the handful of statements the server will not let us prepare, such as
    /// BEGIN, COMMIT and SET SESSION. Never used for caller-supplied SQL with
    /// data in it: that always goes through a prepared statement.
    void executeInternal(const std::string& sql);

    // -- State --------------------------------------------------------------

    uint64_t lastInsertId();
    bool ping();

    std::string serverVersion();
    unsigned long serverVersionNumber();
    uint64_t connectionId();

    bool inTransaction() const { return inTransaction_; }
    void setInTransaction(bool value) { inTransaction_ = value; }

    /// Puts the session back into a state fit for the next borrower: rolls
    /// back anything still open. Returns false when that could not be done, in
    /// which case the connection must be discarded rather than reused.
    bool resetForReuse();

    // -- The single-thread rule ---------------------------------------------

    // -- Statements belonging to this connection ----------------------------

    void registerStatement(NativeStatementOwner* statement);
    void unregisterStatement(NativeStatementOwner* statement);

    /// Claims the connection for the calling thread. Re-entrant within one
    /// thread, so nested operations are fine; throws UsageError when a second
    /// thread tries to use the connection at the same time.
    void acquireUse();
    void releaseUse();

private:
    ConnectionHandle(const ConnectionHandle&);
    ConnectionHandle& operator=(const ConnectionHandle&);

    void connect();
    void applyOptions();
    void applySessionSettings();
    void drainResults();

    ConnectionConfig config_;
    MYSQL* native_;
    bool broken_;
    bool inTransaction_;

    mutable std::mutex useMutex_;
    std::thread::id useOwner_;
    unsigned int useDepth_;

    std::vector<NativeStatementOwner*> statements_;
};

/// Claims a connection for the current thread for the duration of a scope.
class UseScope {
public:
    explicit UseScope(ConnectionHandle& handle) : handle_(handle) { handle_.acquireUse(); }
    ~UseScope() { handle_.releaseUse(); }

private:
    UseScope(const UseScope&);
    UseScope& operator=(const UseScope&);

    ConnectionHandle& handle_;
};

} // namespace detail
} // namespace mysqlw

#endif // MYSQLW_DETAIL_CONNECTIONHANDLE_HPP
