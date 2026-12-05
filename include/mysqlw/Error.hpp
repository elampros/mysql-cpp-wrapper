// mysqlw/Error.hpp - the exception hierarchy of the wrapper.
//
// Nothing in this header mentions the C client library: native error numbers
// travel as plain unsigned integers and SQLSTATE values as strings, so service
// code can react to them without ever including <mysql.h>.
#ifndef MYSQLW_ERROR_HPP
#define MYSQLW_ERROR_HPP

#include <stdexcept>
#include <string>

namespace mysqlw {

/// Coarse classification of a failure. Useful when you want to branch on the
/// kind of problem without catching a specific exception type.
enum class ErrorCategory {
    Unknown,         ///< Nothing more specific could be determined.
    Connection,      ///< Could not connect, or the connection was lost.
    Timeout,         ///< A client-side connect/read/write timeout expired.
    Query,           ///< The server rejected the statement.
    Constraint,      ///< Unique key, foreign key, NOT NULL or CHECK violation.
    Deadlock,        ///< The server picked us as the deadlock victim.
    LockTimeout,     ///< Lock wait timeout exceeded.
    Truncation,      ///< Data would have been truncated on write or read.
    NullValue,       ///< A NULL was read where a value was required.
    TypeMismatch,    ///< The column type cannot produce the requested C++ type.
    OutOfRange,      ///< A value does not fit the requested C++ type, or a bad index.
    Usage,           ///< The wrapper was used incorrectly (a bug in the caller).
    Pool,            ///< The connection pool could not satisfy a request.
    Transaction,     ///< Transaction state problem.
    Library          ///< Client library initialisation problem.
};

/// Human readable name of a category; stable, suitable for logs.
const char* toString(ErrorCategory category);

/// Base class of every exception thrown by this library.
///
/// All exceptions derive from std::runtime_error, so a service that only wants
/// "something went wrong with the database" can catch mysqlw::Error, and a
/// service that catches std::exception keeps working unchanged.
class Error : public std::runtime_error {
public:
    Error(ErrorCategory category,
          unsigned int nativeCode,
          std::string sqlState,
          std::string message,
          std::string context);

    ~Error();

    /// Coarse classification.
    ErrorCategory category() const { return category_; }

    /// The server or client error number, or 0 when the failure was detected
    /// by the wrapper itself rather than reported by the C client library.
    unsigned int nativeCode() const { return nativeCode_; }

    /// Five character SQLSTATE, or an empty string when none was reported.
    const std::string& sqlState() const { return sqlState_; }

    /// The failure on its own, without the decoration that what() adds.
    const std::string& message() const { return message_; }

    /// What we were doing: usually the SQL text, or the name of the operation.
    /// May be empty.
    const std::string& context() const { return context_; }

    /// True when retrying the whole transaction has a realistic chance of
    /// succeeding: deadlocks, lock wait timeouts and lost connections.
    /// Never true for logic errors such as a constraint violation.
    bool isRetryable() const { return retryable_; }

protected:
    void setRetryable(bool value) { retryable_ = value; }

private:
    static std::string compose(ErrorCategory category,
                               unsigned int nativeCode,
                               const std::string& sqlState,
                               const std::string& message,
                               const std::string& context);

    ErrorCategory category_;
    unsigned int nativeCode_;
    std::string sqlState_;
    std::string message_;
    std::string context_;
    bool retryable_;
};

/// Connecting failed, or an established connection was lost.
class ConnectionError : public Error {
public:
    ConnectionError(unsigned int nativeCode,
                    std::string sqlState,
                    std::string message,
                    std::string context,
                    bool retryable);
    ~ConnectionError();
};

/// A client-side timeout expired (connect, read or write).
class TimeoutError : public Error {
public:
    TimeoutError(unsigned int nativeCode,
                 std::string sqlState,
                 std::string message,
                 std::string context);
    ~TimeoutError();
};

/// The server rejected a statement: syntax, unknown object, permissions, ...
class QueryError : public Error {
public:
    QueryError(unsigned int nativeCode,
               std::string sqlState,
               std::string message,
               std::string context);
    ~QueryError();

protected:
    QueryError(ErrorCategory category,
               unsigned int nativeCode,
               std::string sqlState,
               std::string message,
               std::string context);
};

/// Unique key, foreign key, NOT NULL or CHECK constraint violation.
class ConstraintError : public QueryError {
public:
    ConstraintError(unsigned int nativeCode,
                    std::string sqlState,
                    std::string message,
                    std::string context);
    ~ConstraintError();
};

/// The transaction was rolled back by the server as a deadlock victim.
/// Always retryable: the whole transaction must be replayed.
class DeadlockError : public QueryError {
public:
    DeadlockError(unsigned int nativeCode,
                  std::string sqlState,
                  std::string message,
                  std::string context);
    ~DeadlockError();
};

/// innodb_lock_wait_timeout expired while waiting for a row lock.
class LockTimeoutError : public QueryError {
public:
    LockTimeoutError(unsigned int nativeCode,
                     std::string sqlState,
                     std::string message,
                     std::string context);
    ~LockTimeoutError();
};

/// A problem with a value rather than with the statement: NULL where a value
/// was required, an impossible conversion, an out of range number, truncation.
class DataError : public Error {
public:
    DataError(ErrorCategory category,
              unsigned int nativeCode,
              std::string sqlState,
              std::string message,
              std::string context);
    ~DataError();
};

/// get<T>() was called on a NULL column. Use getOpt<T>() instead.
class NullValueError : public DataError {
public:
    explicit NullValueError(std::string message, std::string context = std::string());
    ~NullValueError();
};

/// The stored value's type cannot produce the requested C++ type.
class TypeMismatchError : public DataError {
public:
    explicit TypeMismatchError(std::string message, std::string context = std::string());
    ~TypeMismatchError();
};

/// The value does not fit the requested C++ type, or an index/name was invalid.
class OutOfRangeError : public DataError {
public:
    explicit OutOfRangeError(std::string message, std::string context = std::string());
    ~OutOfRangeError();
};

/// Data was, or would have been, truncated. The wrapper never truncates
/// silently; it throws instead.
class TruncationError : public DataError {
public:
    explicit TruncationError(std::string message, std::string context = std::string());
    ~TruncationError();
};

/// The library was used incorrectly: a wrong number of parameters, a statement
/// used after it was finished, a connection used from two threads at once.
/// These indicate a bug in the calling code, not a database problem.
class UsageError : public Error {
public:
    explicit UsageError(std::string message, std::string context = std::string());
    ~UsageError();
};

/// A transaction state problem: nesting, or committing a finished transaction.
class TransactionError : public Error {
public:
    explicit TransactionError(std::string message, std::string context = std::string());
    ~TransactionError();
};

/// The pool is closed, or no connection became available in time.
class PoolError : public Error {
public:
    explicit PoolError(ErrorCategory category, std::string message, std::string context = std::string());
    ~PoolError();
};

/// The client library could not be initialised.
class LibraryError : public Error {
public:
    explicit LibraryError(std::string message, std::string context = std::string());
    ~LibraryError();
};

} // namespace mysqlw

#endif // MYSQLW_ERROR_HPP
