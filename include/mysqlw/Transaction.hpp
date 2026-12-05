// mysqlw/Transaction.hpp - transactions and savepoints, as scoped objects.
//
// A Transaction that is destroyed without being committed rolls back. That is
// the whole point: an exception on the way out of a function cannot leave a
// half-finished transaction behind, and neither can an early return.
#ifndef MYSQLW_TRANSACTION_HPP
#define MYSQLW_TRANSACTION_HPP

#include <memory>
#include <string>

namespace mysqlw {

namespace detail {
class ConnectionHandle;
}

/// Transaction isolation. Default leaves the server's own setting alone,
/// which for MySQL and MariaDB means REPEATABLE READ unless configured
/// otherwise.
enum class IsolationLevel {
    Default,
    ReadUncommitted,
    ReadCommitted,
    RepeatableRead,
    Serializable
};

const char* toString(IsolationLevel level);

/// A named point inside a transaction that can be rolled back to.
///
/// Destroying an active Savepoint releases it, which keeps the transaction
/// going; to undo the work since the savepoint you must say so with
/// rollbackTo(). That asymmetry with Transaction is deliberate: a savepoint
/// going out of scope means "this nested step finished", while a transaction
/// going out of scope without a commit means "nobody said this was alright".
class Savepoint {
public:
    ~Savepoint();

    Savepoint(Savepoint&& other);
    Savepoint& operator=(Savepoint&& other);

    /// Undoes everything done since the savepoint was taken. The transaction
    /// stays open and the savepoint stays usable.
    void rollbackTo();

    /// Forgets the savepoint, keeping the work.
    void release();

    bool isActive() const { return active_; }

    const std::string& name() const { return name_; }

private:
    friend class Transaction;

    Savepoint(std::shared_ptr<detail::ConnectionHandle> handle, std::string name);

    Savepoint(const Savepoint&);
    Savepoint& operator=(const Savepoint&);

    std::shared_ptr<detail::ConnectionHandle> handle_;
    std::string name_;
    bool active_;
};

class Transaction {
public:
    /// Rolls back when the transaction is still open. A rollback that fails
    /// here cannot be reported by throwing, so it goes to the log handler
    /// installed with setLogHandler().
    ~Transaction();

    Transaction(Transaction&& other);
    Transaction& operator=(Transaction&& other);

    /// Commits. Throws if the transaction is no longer open, or if the server
    /// refuses; after a failure the transaction is no longer active.
    void commit();

    /// Rolls back. Throws if the transaction is no longer open.
    void rollback();

    /// True until commit(), rollback(), or the destructor.
    bool isActive() const { return active_; }

    /// Takes a savepoint. The name must be a plain identifier: letters,
    /// digits, '_' and '$', not starting with a digit, at most 64 characters.
    /// Anything else throws UsageError, because a savepoint name cannot be
    /// passed as a parameter and must therefore never come from input that has
    /// not been checked.
    Savepoint savepoint(const std::string& name);

    /// The isolation level this transaction was started with.
    IsolationLevel isolationLevel() const { return isolationLevel_; }

private:
    friend class Connection;

    Transaction(std::shared_ptr<detail::ConnectionHandle> handle, IsolationLevel level);

    Transaction(const Transaction&);
    Transaction& operator=(const Transaction&);

    std::shared_ptr<detail::ConnectionHandle> handle_;
    IsolationLevel isolationLevel_;
    bool active_;
};

} // namespace mysqlw

#endif // MYSQLW_TRANSACTION_HPP
