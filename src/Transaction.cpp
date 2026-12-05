#include "mysqlw/Transaction.hpp"

#include <sstream>
#include <utility>

#include "detail/ConnectionHandle.hpp"
#include "detail/ThreadSetup.hpp"
#include "mysqlw/Error.hpp"

namespace mysqlw {
namespace {

const char* isolationStatement(IsolationLevel level) {
    switch (level) {
        case IsolationLevel::ReadUncommitted:
            return "SET TRANSACTION ISOLATION LEVEL READ UNCOMMITTED";
        case IsolationLevel::ReadCommitted:
            return "SET TRANSACTION ISOLATION LEVEL READ COMMITTED";
        case IsolationLevel::RepeatableRead:
            return "SET TRANSACTION ISOLATION LEVEL REPEATABLE READ";
        case IsolationLevel::Serializable:
            return "SET TRANSACTION ISOLATION LEVEL SERIALIZABLE";
        case IsolationLevel::Default:
        default:
            return NULL;
    }
}

/// A savepoint name goes into the statement text, because SAVEPOINT takes an
/// identifier and not a parameter. It is therefore checked rather than
/// trusted, whatever its origin.
void requireIdentifier(const std::string& name) {
    if (name.empty()) {
        throw UsageError("a savepoint name cannot be empty");
    }
    if (name.size() > 64) {
        throw UsageError("the savepoint name '" + name + "' is longer than 64 characters");
    }
    const char first = name[0];
    const bool firstIsLetter = (first >= 'A' && first <= 'Z') || (first >= 'a' && first <= 'z') ||
                               first == '_';
    if (!firstIsLetter) {
        throw UsageError("the savepoint name '" + name +
                         "' must start with a letter or an underscore");
    }
    for (std::size_t index = 0; index < name.size(); ++index) {
        const char c = name[index];
        const bool allowed = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                             (c >= '0' && c <= '9') || c == '_' || c == '$';
        if (!allowed) {
            std::ostringstream out;
            out << "the savepoint name '" << name << "' contains the character '" << c
                << "'; only letters, digits, '_' and '$' are allowed";
            throw UsageError(out.str());
        }
    }
}

} // namespace

const char* toString(IsolationLevel level) {
    switch (level) {
        case IsolationLevel::Default:         return "Default";
        case IsolationLevel::ReadUncommitted: return "ReadUncommitted";
        case IsolationLevel::ReadCommitted:   return "ReadCommitted";
        case IsolationLevel::RepeatableRead:  return "RepeatableRead";
        case IsolationLevel::Serializable:    return "Serializable";
    }
    return "Default";
}

// ---------------------------------------------------------------------------
// Savepoint
// ---------------------------------------------------------------------------

Savepoint::Savepoint(std::shared_ptr<detail::ConnectionHandle> handle, std::string name)
    : handle_(std::move(handle)), name_(std::move(name)), active_(false) {
    requireIdentifier(name_);
    detail::UseScope scope(*handle_);
    handle_->executeInternal("SAVEPOINT " + name_);
    active_ = true;
}

Savepoint::~Savepoint() {
    if (!active_ || !handle_) { return; }
    try {
        detail::UseScope scope(*handle_);
        handle_->executeInternal("RELEASE SAVEPOINT " + name_);
    } catch (const std::exception& error) {
        detail::logMessage(std::string("mysqlw: releasing savepoint '") + name_ +
                           "' failed: " + error.what());
    } catch (...) {
        detail::logMessage("mysqlw: releasing savepoint '" + name_ + "' failed");
    }
    active_ = false;
}

Savepoint::Savepoint(Savepoint&& other)
    : handle_(std::move(other.handle_)), name_(std::move(other.name_)), active_(other.active_) {
    other.active_ = false;
}

Savepoint& Savepoint::operator=(Savepoint&& other) {
    if (this != &other) {
        handle_ = std::move(other.handle_);
        name_ = std::move(other.name_);
        active_ = other.active_;
        other.active_ = false;
    }
    return *this;
}

void Savepoint::rollbackTo() {
    if (!active_) {
        throw TransactionError("this savepoint is no longer active", name_);
    }
    detail::UseScope scope(*handle_);
    handle_->executeInternal("ROLLBACK TO SAVEPOINT " + name_);
}

void Savepoint::release() {
    if (!active_) {
        throw TransactionError("this savepoint is no longer active", name_);
    }
    detail::UseScope scope(*handle_);
    handle_->executeInternal("RELEASE SAVEPOINT " + name_);
    active_ = false;
}

// ---------------------------------------------------------------------------
// Transaction
// ---------------------------------------------------------------------------

Transaction::Transaction(std::shared_ptr<detail::ConnectionHandle> handle, IsolationLevel level)
    : handle_(std::move(handle)), isolationLevel_(level), active_(false) {
    detail::UseScope scope(*handle_);

    if (handle_->inTransaction()) {
        throw TransactionError("a transaction is already open on this connection; "
                               "this library does not nest transactions, because an inner "
                               "commit that does nothing is how data quietly disappears. "
                               "Use a savepoint for a nested step",
                               handle_->config().toSafeString());
    }

    const char* isolation = isolationStatement(level);
    if (isolation != NULL) {
        // Applies to the transaction that is about to start, so it has to go
        // first.
        handle_->executeInternal(isolation);
    }

    handle_->executeInternal("START TRANSACTION");
    handle_->setInTransaction(true);
    active_ = true;
}

Transaction::~Transaction() {
    if (!active_ || !handle_) { return; }

    // Nobody said this was alright, so it does not happen.
    try {
        detail::UseScope scope(*handle_);
        handle_->executeInternal("ROLLBACK");
        handle_->setInTransaction(false);
    } catch (const std::exception& error) {
        detail::logMessage(std::string("mysqlw: rolling back an abandoned transaction failed: ") +
                           error.what());
    } catch (...) {
        detail::logMessage("mysqlw: rolling back an abandoned transaction failed");
    }
    active_ = false;
}

Transaction::Transaction(Transaction&& other)
    : handle_(std::move(other.handle_)),
      isolationLevel_(other.isolationLevel_),
      active_(other.active_) {
    other.active_ = false;
}

Transaction& Transaction::operator=(Transaction&& other) {
    if (this != &other) {
        handle_ = std::move(other.handle_);
        isolationLevel_ = other.isolationLevel_;
        active_ = other.active_;
        other.active_ = false;
    }
    return *this;
}

void Transaction::commit() {
    if (!active_) {
        throw TransactionError("this transaction is no longer open, so it cannot be committed");
    }

    detail::UseScope scope(*handle_);
    // Whatever happens next, this transaction is over: a failed COMMIT has
    // already ended it on the server, and retrying it here would be wrong.
    active_ = false;
    handle_->setInTransaction(false);
    handle_->executeInternal("COMMIT");
}

void Transaction::rollback() {
    if (!active_) {
        throw TransactionError("this transaction is no longer open, so it cannot be rolled back");
    }

    detail::UseScope scope(*handle_);
    active_ = false;
    handle_->setInTransaction(false);
    handle_->executeInternal("ROLLBACK");
}

Savepoint Transaction::savepoint(const std::string& name) {
    if (!active_) {
        throw TransactionError("this transaction is no longer open, so a savepoint cannot be taken",
                               name);
    }
    return Savepoint(handle_, name);
}

} // namespace mysqlw
