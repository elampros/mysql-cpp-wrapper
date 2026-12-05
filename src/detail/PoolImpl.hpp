// src/detail/PoolImpl.hpp - the connection pool's innards.
#ifndef MYSQLW_DETAIL_POOLIMPL_HPP
#define MYSQLW_DETAIL_POOLIMPL_HPP

#include <stdint.h>

#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <vector>

#include "mysqlw/Connection.hpp"
#include "mysqlw/ConnectionConfig.hpp"
#include "mysqlw/ConnectionPool.hpp"

namespace mysqlw {
namespace detail {

/// A connection plus the pool's bookkeeping for it. The timestamps travel
/// with the connection while it is borrowed, so that age limits are honoured
/// however long a borrower keeps it.
class PooledEntry {
public:
    explicit PooledEntry(std::unique_ptr<Connection> connectionToOwn)
        : connection(std::move(connectionToOwn)),
          createdAt(std::chrono::steady_clock::now()),
          idleSince(std::chrono::steady_clock::now()) {}

    std::unique_ptr<Connection> connection;
    std::chrono::steady_clock::time_point createdAt;
    std::chrono::steady_clock::time_point idleSince;
};

class PoolImpl : public std::enable_shared_from_this<PoolImpl> {
public:
    PoolImpl(const ConnectionConfig& config, const ConnectionPool::Options& options);
    ~PoolImpl();

    /// Opens the connections Options::minimumSize asks for, so that a bad
    /// configuration fails at startup rather than during the first request.
    void warmUp();

    PooledConnection acquire(std::chrono::milliseconds timeout);

    /// Called by PooledConnection when it goes out of scope.
    void giveBack(std::unique_ptr<PooledEntry> entry);

    ConnectionPool::Stats stats() const;

    void close();

    const ConnectionConfig& config() const { return config_; }
    const ConnectionPool::Options& options() const { return options_; }

private:
    PoolImpl(const PoolImpl&);
    PoolImpl& operator=(const PoolImpl&);

    std::unique_ptr<PooledEntry> openEntry();
    bool shouldRetire(const PooledEntry& entry) const;

    ConnectionConfig config_;
    ConnectionPool::Options options_;

    mutable std::mutex mutex_;
    std::condition_variable available_;
    std::vector<std::unique_ptr<PooledEntry> > idle_;
    std::size_t inUse_;
    bool closed_;

    uint64_t createdTotal_;
    uint64_t discardedTotal_;
    uint64_t acquiredTotal_;
    uint64_t timeoutTotal_;
};

} // namespace detail
} // namespace mysqlw

#endif // MYSQLW_DETAIL_POOLIMPL_HPP
