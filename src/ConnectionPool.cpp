#include "mysqlw/ConnectionPool.hpp"

#include <sstream>
#include <utility>

#include "detail/ConnectionHandle.hpp"
#include "detail/PoolImpl.hpp"
#include "detail/ThreadSetup.hpp"
#include "mysqlw/Error.hpp"
#include "mysqlw/Library.hpp"

namespace mysqlw {

// ---------------------------------------------------------------------------
// Options
// ---------------------------------------------------------------------------

ConnectionPool::Options::Options()
    : minimumSize(1),
      maximumSize(8),
      acquireTimeout(std::chrono::milliseconds(5000)),
      // Shorter than the server's default wait_timeout of 8 hours by a wide
      // margin: a connection the server has already dropped is worse than no
      // connection, because the failure surfaces in the middle of a request.
      maximumIdleTime(std::chrono::seconds(300)),
      maximumLifetime(std::chrono::seconds(3600)),
      validateOnAcquire(true) {}

// ---------------------------------------------------------------------------
// PooledConnection
// ---------------------------------------------------------------------------

PooledConnection::PooledConnection() {}

PooledConnection::PooledConnection(std::shared_ptr<detail::PoolImpl> pool,
                                   std::unique_ptr<detail::PooledEntry> entry)
    : pool_(std::move(pool)), entry_(std::move(entry)) {}

PooledConnection::~PooledConnection() {
    // Never throws: a destructor that can throw turns one failure into two.
    try {
        release();
    } catch (...) {
        detail::logMessage("mysqlw: returning a connection to the pool failed");
    }
}

PooledConnection::PooledConnection(PooledConnection&& other)
    : pool_(std::move(other.pool_)), entry_(std::move(other.entry_)) {}

PooledConnection& PooledConnection::operator=(PooledConnection&& other) {
    if (this != &other) {
        try {
            release();
        } catch (...) {
            detail::logMessage("mysqlw: returning a connection to the pool failed");
        }
        pool_ = std::move(other.pool_);
        entry_ = std::move(other.entry_);
    }
    return *this;
}

Connection& PooledConnection::connection() {
    if (!entry_ || !entry_->connection) {
        throw UsageError("this PooledConnection does not hold a connection; it was "
                         "released or moved from");
    }
    return *entry_->connection;
}

const Connection& PooledConnection::connection() const {
    if (!entry_ || !entry_->connection) {
        throw UsageError("this PooledConnection does not hold a connection; it was "
                         "released or moved from");
    }
    return *entry_->connection;
}

Connection& PooledConnection::operator*() { return connection(); }
Connection* PooledConnection::operator->() { return &connection(); }
const Connection& PooledConnection::operator*() const { return connection(); }
const Connection* PooledConnection::operator->() const { return &connection(); }

bool PooledConnection::isValid() const { return entry_ && entry_->connection; }

void PooledConnection::release() {
    if (!entry_) { return; }
    std::unique_ptr<detail::PooledEntry> entry = std::move(entry_);
    std::shared_ptr<detail::PoolImpl> pool = std::move(pool_);
    if (pool) {
        pool->giveBack(std::move(entry));
    }
    // Without a pool the entry simply goes away here, closing the connection.
}

// ---------------------------------------------------------------------------
// ConnectionPool
// ---------------------------------------------------------------------------

ConnectionPool::ConnectionPool(const ConnectionConfig& config, const Options& options)
    : implementation_(new detail::PoolImpl(config, options)) {
    implementation_->warmUp();
}

ConnectionPool::~ConnectionPool() {
    if (implementation_) { implementation_->close(); }
}

ConnectionPool::ConnectionPool(ConnectionPool&& other)
    : implementation_(std::move(other.implementation_)) {}

ConnectionPool& ConnectionPool::operator=(ConnectionPool&& other) {
    if (this != &other) {
        if (implementation_) { implementation_->close(); }
        implementation_ = std::move(other.implementation_);
    }
    return *this;
}

PooledConnection ConnectionPool::acquire() {
    if (!implementation_) {
        throw UsageError("this ConnectionPool was moved from");
    }
    return implementation_->acquire(implementation_->options().acquireTimeout);
}

PooledConnection ConnectionPool::acquire(std::chrono::milliseconds timeout) {
    if (!implementation_) {
        throw UsageError("this ConnectionPool was moved from");
    }
    return implementation_->acquire(timeout);
}

ConnectionPool::Stats ConnectionPool::stats() const {
    if (!implementation_) {
        throw UsageError("this ConnectionPool was moved from");
    }
    return implementation_->stats();
}

void ConnectionPool::close() {
    if (implementation_) { implementation_->close(); }
}

const ConnectionConfig& ConnectionPool::config() const {
    if (!implementation_) {
        throw UsageError("this ConnectionPool was moved from");
    }
    return implementation_->config();
}

// ---------------------------------------------------------------------------
// PoolImpl
// ---------------------------------------------------------------------------

namespace detail {

PoolImpl::PoolImpl(const ConnectionConfig& config, const ConnectionPool::Options& options)
    : config_(config),
      options_(options),
      inUse_(0),
      closed_(false),
      createdTotal_(0),
      discardedTotal_(0),
      acquiredTotal_(0),
      timeoutTotal_(0) {
    config_.validate();

    if (options_.maximumSize == 0) {
        throw UsageError("a connection pool needs a maximumSize of at least 1");
    }
    if (options_.minimumSize > options_.maximumSize) {
        std::ostringstream out;
        out << "the pool's minimumSize (" << options_.minimumSize
            << ") is larger than its maximumSize (" << options_.maximumSize << ")";
        throw UsageError(out.str());
    }

    ensureReady();
    if (!Library::isThreadSafe()) {
        throw LibraryError("the MySQL/MariaDB client library was built without thread "
                           "support, so a connection pool cannot be used safely with it");
    }
}

PoolImpl::~PoolImpl() {
    std::lock_guard<std::mutex> lock(mutex_);
    idle_.clear();
}

void PoolImpl::warmUp() {
    for (std::size_t index = 0; index < options_.minimumSize; ++index) {
        std::unique_ptr<PooledEntry> entry = openEntry();
        std::lock_guard<std::mutex> lock(mutex_);
        ++createdTotal_;
        idle_.push_back(std::move(entry));
    }
}

std::unique_ptr<PooledEntry> PoolImpl::openEntry() {
    std::unique_ptr<Connection> connection(new Connection(config_));
    return std::unique_ptr<PooledEntry>(new PooledEntry(std::move(connection)));
}

bool PoolImpl::shouldRetire(const PooledEntry& entry) const {
    if (!entry.connection) { return true; }
    if (!entry.connection->isOpen() || entry.connection->isBroken()) { return true; }

    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();

    if (options_.maximumLifetime.count() > 0 &&
        now - entry.createdAt > options_.maximumLifetime) {
        return true;
    }
    if (options_.maximumIdleTime.count() > 0 && now - entry.idleSince > options_.maximumIdleTime) {
        return true;
    }
    return false;
}

PooledConnection PoolImpl::acquire(std::chrono::milliseconds timeout) {
    if (timeout.count() < 0) { timeout = std::chrono::milliseconds(0); }
    const std::chrono::steady_clock::time_point deadline =
        std::chrono::steady_clock::now() + timeout;

    for (;;) {
        std::unique_ptr<PooledEntry> entry;
        std::vector<std::unique_ptr<PooledEntry> > toDiscard;
        bool mustOpen = false;

        {
            std::unique_lock<std::mutex> lock(mutex_);

            if (closed_) {
                throw PoolError(ErrorCategory::Pool, "the connection pool is closed",
                                config_.toSafeString());
            }

            // Take the most recently used idle connection, dropping any that
            // have aged out on the way.
            while (!idle_.empty()) {
                std::unique_ptr<PooledEntry> candidate = std::move(idle_.back());
                idle_.pop_back();
                if (shouldRetire(*candidate)) {
                    ++discardedTotal_;
                    toDiscard.push_back(std::move(candidate));
                    continue;
                }
                entry = std::move(candidate);
                break;
            }

            if (entry) {
                ++inUse_;
            } else if (inUse_ + idle_.size() < options_.maximumSize) {
                ++inUse_;
                ++createdTotal_;
                mustOpen = true;
            } else {
                const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
                if (now >= deadline) {
                    ++timeoutTotal_;
                    std::ostringstream out;
                    out << "no connection became available within " << timeout.count()
                        << " ms; " << inUse_ << " of " << options_.maximumSize
                        << " are in use";
                    throw PoolError(ErrorCategory::Pool, out.str(), config_.toSafeString());
                }
                available_.wait_until(lock, deadline);
                continue;  // Re-check from the top: the pool may have closed.
            }
        }

        // Closing connections is I/O, so it happens outside the lock.
        toDiscard.clear();

        if (mustOpen) {
            try {
                entry = openEntry();
            } catch (...) {
                std::lock_guard<std::mutex> lock(mutex_);
                --inUse_;
                ++discardedTotal_;
                available_.notify_one();
                throw;
            }
        } else if (options_.validateOnAcquire) {
            if (!entry->connection->ping()) {
                // The server dropped it while it sat idle. Replace it rather
                // than handing the caller a connection that is already dead.
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    ++discardedTotal_;
                    ++createdTotal_;
                }
                entry.reset();
                try {
                    entry = openEntry();
                } catch (...) {
                    std::lock_guard<std::mutex> lock(mutex_);
                    --inUse_;
                    available_.notify_one();
                    throw;
                }
            }
        }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            ++acquiredTotal_;
        }

        return PooledConnection(shared_from_this(), std::move(entry));
    }
}

void PoolImpl::giveBack(std::unique_ptr<PooledEntry> entry) {
    if (!entry) { return; }

    bool reusable = false;

    if (entry->connection && entry->connection->isOpen() && !entry->connection->isBroken()) {
        // Put the session back in order before anyone else sees it. An open
        // transaction inherited from the previous borrower is the worst thing
        // a pool can hand out, so this is not optional.
        const std::shared_ptr<ConnectionHandle>& handle = entry->connection->handle();
        if (handle) {
            try {
                UseScope scope(*handle);
                reusable = handle->resetForReuse();
            } catch (const std::exception& error) {
                logMessage(std::string("mysqlw: could not reset a returned connection: ") +
                           error.what());
                reusable = false;
            } catch (...) {
                reusable = false;
            }
        }
    }

    std::unique_ptr<PooledEntry> discarded;

    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (inUse_ > 0) { --inUse_; }

        entry->idleSince = std::chrono::steady_clock::now();

        if (reusable && !closed_ && !shouldRetire(*entry) && idle_.size() < options_.maximumSize) {
            idle_.push_back(std::move(entry));
        } else {
            ++discardedTotal_;
            discarded = std::move(entry);
        }
        available_.notify_one();
    }

    // Outside the lock: closing a connection talks to the server.
    discarded.reset();
}

ConnectionPool::Stats PoolImpl::stats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    ConnectionPool::Stats snapshot;
    snapshot.inUse = inUse_;
    snapshot.idle = idle_.size();
    snapshot.open = inUse_ + idle_.size();
    snapshot.maximumSize = options_.maximumSize;
    snapshot.createdTotal = createdTotal_;
    snapshot.discardedTotal = discardedTotal_;
    snapshot.acquiredTotal = acquiredTotal_;
    snapshot.timeoutTotal = timeoutTotal_;
    return snapshot;
}

void PoolImpl::close() {
    std::vector<std::unique_ptr<PooledEntry> > toClose;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        closed_ = true;
        toClose.swap(idle_);
        available_.notify_all();
    }
    toClose.clear();
}

} // namespace detail
} // namespace mysqlw
