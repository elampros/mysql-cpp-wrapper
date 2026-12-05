#include "mysqlw/Error.hpp"

#include <sstream>

namespace mysqlw {

const char* toString(ErrorCategory category) {
    switch (category) {
        case ErrorCategory::Unknown:      return "Unknown";
        case ErrorCategory::Connection:   return "Connection";
        case ErrorCategory::Timeout:      return "Timeout";
        case ErrorCategory::Query:        return "Query";
        case ErrorCategory::Constraint:   return "Constraint";
        case ErrorCategory::Deadlock:     return "Deadlock";
        case ErrorCategory::LockTimeout:  return "LockTimeout";
        case ErrorCategory::Truncation:   return "Truncation";
        case ErrorCategory::NullValue:    return "NullValue";
        case ErrorCategory::TypeMismatch: return "TypeMismatch";
        case ErrorCategory::OutOfRange:   return "OutOfRange";
        case ErrorCategory::Usage:        return "Usage";
        case ErrorCategory::Pool:         return "Pool";
        case ErrorCategory::Transaction:  return "Transaction";
        case ErrorCategory::Library:      return "Library";
    }
    return "Unknown";
}

std::string Error::compose(ErrorCategory category,
                           unsigned int nativeCode,
                           const std::string& sqlState,
                           const std::string& message,
                           const std::string& context) {
    std::ostringstream out;
    out << "mysqlw[" << toString(category) << "]: " << message;
    if (nativeCode != 0 || !sqlState.empty()) {
        out << " (";
        bool needsSeparator = false;
        if (nativeCode != 0) {
            out << "errno=" << nativeCode;
            needsSeparator = true;
        }
        if (!sqlState.empty()) {
            if (needsSeparator) { out << ", "; }
            out << "sqlstate=" << sqlState;
        }
        out << ")";
    }
    if (!context.empty()) {
        out << " while: " << context;
    }
    return out.str();
}

Error::Error(ErrorCategory category,
             unsigned int nativeCode,
             std::string sqlState,
             std::string message,
             std::string context)
    : std::runtime_error(compose(category, nativeCode, sqlState, message, context)),
      category_(category),
      nativeCode_(nativeCode),
      sqlState_(std::move(sqlState)),
      message_(std::move(message)),
      context_(std::move(context)),
      retryable_(false) {}

Error::~Error() {}

ConnectionError::ConnectionError(unsigned int nativeCode,
                                 std::string sqlState,
                                 std::string message,
                                 std::string context,
                                 bool retryable)
    : Error(ErrorCategory::Connection,
            nativeCode,
            std::move(sqlState),
            std::move(message),
            std::move(context)) {
    setRetryable(retryable);
}

ConnectionError::~ConnectionError() {}

TimeoutError::TimeoutError(unsigned int nativeCode,
                           std::string sqlState,
                           std::string message,
                           std::string context)
    : Error(ErrorCategory::Timeout,
            nativeCode,
            std::move(sqlState),
            std::move(message),
            std::move(context)) {
    setRetryable(true);
}

TimeoutError::~TimeoutError() {}

QueryError::QueryError(unsigned int nativeCode,
                       std::string sqlState,
                       std::string message,
                       std::string context)
    : Error(ErrorCategory::Query,
            nativeCode,
            std::move(sqlState),
            std::move(message),
            std::move(context)) {}

QueryError::QueryError(ErrorCategory category,
                       unsigned int nativeCode,
                       std::string sqlState,
                       std::string message,
                       std::string context)
    : Error(category,
            nativeCode,
            std::move(sqlState),
            std::move(message),
            std::move(context)) {}

QueryError::~QueryError() {}

ConstraintError::ConstraintError(unsigned int nativeCode,
                                 std::string sqlState,
                                 std::string message,
                                 std::string context)
    : QueryError(ErrorCategory::Constraint,
                 nativeCode,
                 std::move(sqlState),
                 std::move(message),
                 std::move(context)) {}

ConstraintError::~ConstraintError() {}

DeadlockError::DeadlockError(unsigned int nativeCode,
                             std::string sqlState,
                             std::string message,
                             std::string context)
    : QueryError(ErrorCategory::Deadlock,
                 nativeCode,
                 std::move(sqlState),
                 std::move(message),
                 std::move(context)) {
    // The server has already rolled the transaction back; replaying it is the
    // only correct response, so this is always retryable.
    setRetryable(true);
}

DeadlockError::~DeadlockError() {}

LockTimeoutError::LockTimeoutError(unsigned int nativeCode,
                                   std::string sqlState,
                                   std::string message,
                                   std::string context)
    : QueryError(ErrorCategory::LockTimeout,
                 nativeCode,
                 std::move(sqlState),
                 std::move(message),
                 std::move(context)) {
    setRetryable(true);
}

LockTimeoutError::~LockTimeoutError() {}

DataError::DataError(ErrorCategory category,
                     unsigned int nativeCode,
                     std::string sqlState,
                     std::string message,
                     std::string context)
    : Error(category,
            nativeCode,
            std::move(sqlState),
            std::move(message),
            std::move(context)) {}

DataError::~DataError() {}

NullValueError::NullValueError(std::string message, std::string context)
    : DataError(ErrorCategory::NullValue, 0, std::string(), std::move(message), std::move(context)) {}

NullValueError::~NullValueError() {}

TypeMismatchError::TypeMismatchError(std::string message, std::string context)
    : DataError(ErrorCategory::TypeMismatch, 0, std::string(), std::move(message), std::move(context)) {}

TypeMismatchError::~TypeMismatchError() {}

OutOfRangeError::OutOfRangeError(std::string message, std::string context)
    : DataError(ErrorCategory::OutOfRange, 0, std::string(), std::move(message), std::move(context)) {}

OutOfRangeError::~OutOfRangeError() {}

TruncationError::TruncationError(std::string message, std::string context)
    : DataError(ErrorCategory::Truncation, 0, std::string(), std::move(message), std::move(context)) {}

TruncationError::~TruncationError() {}

UsageError::UsageError(std::string message, std::string context)
    : Error(ErrorCategory::Usage, 0, std::string(), std::move(message), std::move(context)) {}

UsageError::~UsageError() {}

TransactionError::TransactionError(std::string message, std::string context)
    : Error(ErrorCategory::Transaction, 0, std::string(), std::move(message), std::move(context)) {}

TransactionError::~TransactionError() {}

PoolError::PoolError(ErrorCategory category, std::string message, std::string context)
    : Error(category, 0, std::string(), std::move(message), std::move(context)) {}

PoolError::~PoolError() {}

LibraryError::LibraryError(std::string message, std::string context)
    : Error(ErrorCategory::Library, 0, std::string(), std::move(message), std::move(context)) {}

LibraryError::~LibraryError() {}

} // namespace mysqlw
