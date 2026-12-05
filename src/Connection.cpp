#include "mysqlw/Connection.hpp"

#include <utility>

#include "detail/ConnectionHandle.hpp"
#include "detail/StatementImpl.hpp"
#include "detail/ThreadSetup.hpp"
#include "mysqlw/Error.hpp"

namespace mysqlw {
namespace {

detail::ConnectionHandle& require(const std::shared_ptr<detail::ConnectionHandle>& handle) {
    if (!handle) {
        throw UsageError("this Connection was moved from and no longer refers to a connection");
    }
    return *handle;
}

} // namespace

Connection::Connection(const ConnectionConfig& config)
    : handle_(new detail::ConnectionHandle(config)) {}

Connection::~Connection() {}

Connection::Connection(Connection&& other) : handle_(std::move(other.handle_)) {}

Connection& Connection::operator=(Connection&& other) {
    if (this != &other) { handle_ = std::move(other.handle_); }
    return *this;
}

Statement Connection::prepare(const std::string& sql) {
    detail::ConnectionHandle& handle = require(handle_);
    if (handle.isBroken()) {
        throw ConnectionError(0, std::string(),
                              "this connection is no longer usable after an earlier failure",
                              handle.config().toSafeString(), true);
    }
    std::unique_ptr<detail::StatementImpl> implementation(
        new detail::StatementImpl(handle_, sql));
    return Statement(std::move(implementation));
}

Transaction Connection::begin() { return begin(IsolationLevel::Default); }

Transaction Connection::begin(IsolationLevel level) {
    require(handle_);
    return Transaction(handle_, level);
}

bool Connection::inTransaction() const { return require(handle_).inTransaction(); }

uint64_t Connection::lastInsertId() const {
    detail::ConnectionHandle& handle = require(handle_);
    detail::UseScope scope(handle);
    return handle.lastInsertId();
}

bool Connection::ping() {
    if (!handle_) { return false; }
    detail::UseScope scope(*handle_);
    return handle_->ping();
}

bool Connection::isOpen() const { return handle_ && handle_->isOpen() && !handle_->isBroken(); }

bool Connection::isBroken() const { return !handle_ || handle_->isBroken(); }

void Connection::close() {
    if (!handle_) { return; }
    detail::UseScope scope(*handle_);
    handle_->close();
}

std::string Connection::serverVersion() const { return require(handle_).serverVersion(); }

unsigned long Connection::serverVersionNumber() const {
    return require(handle_).serverVersionNumber();
}

uint64_t Connection::connectionId() const { return require(handle_).connectionId(); }

const ConnectionConfig& Connection::config() const { return require(handle_).config(); }

} // namespace mysqlw
