// mysqlw/ConnectionPool.hpp - the thing services actually hold.
//
// A pool is thread-safe; the connections it hands out are not. Each thread
// acquires a connection for as long as it needs it and lets it go. A typical
// service keeps one pool somewhere central and acquires per request:
//
//     mysqlw::PooledConnection connection = application.database().acquire();
//     connection->execute("UPDATE accounts SET balance = ? WHERE id = ?",
//                         balance, accountId);
//
// On the way back into the pool a connection is cleaned up: an open
// transaction is rolled back rather than left to be inherited by whoever gets
// the connection next, which is the bug this class exists to make impossible.
#ifndef MYSQLW_CONNECTIONPOOL_HPP
#define MYSQLW_CONNECTIONPOOL_HPP

#include <stdint.h>

#include <cstddef>

#include <chrono>
#include <memory>
#include <string>

#include "mysqlw/Connection.hpp"
#include "mysqlw/ConnectionConfig.hpp"

namespace mysqlw {

namespace detail {
class PoolImpl;

/// A pooled connection together with the pool's bookkeeping for it. Defined
/// inside the library; a PooledConnection only holds a pointer to one.
class PooledEntry;
}

/// A connection borrowed from a pool. Move-only; returns the connection when
/// it goes out of scope. Keeps the pool's internals alive, so a handle that
/// outlives the ConnectionPool object is safe rather than catastrophic.
class PooledConnection {
public:
    PooledConnection();
    ~PooledConnection();

    PooledConnection(PooledConnection&& other);
    PooledConnection& operator=(PooledConnection&& other);

    /// Throws UsageError when the handle is empty, for instance after release().
    Connection& operator*();
    Connection* operator->();
    const Connection& operator*() const;
    const Connection* operator->() const;

    Connection& connection();
    const Connection& connection() const;

    /// True while a connection is held.
    bool isValid() const;

    /// Returns the connection to the pool now, rather than at scope exit.
    void release();

private:
    friend class detail::PoolImpl;

    PooledConnection(std::shared_ptr<detail::PoolImpl> pool,
                     std::unique_ptr<detail::PooledEntry> entry);

    PooledConnection(const PooledConnection&);
    PooledConnection& operator=(const PooledConnection&);

    std::shared_ptr<detail::PoolImpl> pool_;
    std::unique_ptr<detail::PooledEntry> entry_;
};

class ConnectionPool {
public:
    struct Options {
        Options();

        /// Connections opened when the pool is created. Opening them up front
        /// turns "the database is unreachable" into a startup failure instead
        /// of a surprise during the first request.
        std::size_t minimumSize;

        /// The most connections the pool will ever open. Must be at least 1.
        std::size_t maximumSize;

        /// How long acquire() waits for a connection to come free before
        /// throwing PoolError. Zero means "do not wait at all".
        std::chrono::milliseconds acquireTimeout;

        /// An idle connection older than this is closed rather than reused, so
        /// that the pool does not hold connections the server has already
        /// given up on (see the server's wait_timeout). Zero disables it.
        std::chrono::seconds maximumIdleTime;

        /// A connection older than this is retired when it next comes free,
        /// whatever its state. Zero disables it.
        std::chrono::seconds maximumLifetime;

        /// Ping a connection before handing it out, and quietly replace it if
        /// the ping fails. Costs a round trip; worth it in most services.
        bool validateOnAcquire;
    };

    /// Opens `minimumSize` connections straight away, so that a bad
    /// configuration fails here rather than later.
    /// Throws LibraryError when the client library is not thread-safe.
    explicit ConnectionPool(const ConnectionConfig& config,
                            const Options& options = Options());

    ~ConnectionPool();

    ConnectionPool(ConnectionPool&& other);
    ConnectionPool& operator=(ConnectionPool&& other);

    /// Borrows a connection, waiting at most Options::acquireTimeout.
    /// Throws PoolError when the pool is closed or nothing came free in time,
    /// and ConnectionError when a new connection could not be opened.
    PooledConnection acquire();

    /// Borrows a connection with a one-off timeout.
    PooledConnection acquire(std::chrono::milliseconds timeout);

    struct Stats {
        std::size_t inUse;        ///< Handed out right now.
        std::size_t idle;         ///< Open and available.
        std::size_t open;         ///< inUse + idle.
        std::size_t maximumSize;  ///< The configured ceiling.
        uint64_t createdTotal;    ///< Connections opened since the pool began.
        uint64_t discardedTotal;  ///< Connections thrown away as unusable.
        uint64_t acquiredTotal;   ///< Successful acquire() calls.
        uint64_t timeoutTotal;    ///< acquire() calls that timed out.
    };

    /// A snapshot, for metrics and for tests.
    Stats stats() const;

    /// Closes every idle connection and refuses further acquire() calls.
    /// Connections already handed out keep working and are closed when they
    /// are returned.
    void close();

    const ConnectionConfig& config() const;

private:
    ConnectionPool(const ConnectionPool&);
    ConnectionPool& operator=(const ConnectionPool&);

    std::shared_ptr<detail::PoolImpl> implementation_;
};

} // namespace mysqlw

#endif // MYSQLW_CONNECTIONPOOL_HPP
