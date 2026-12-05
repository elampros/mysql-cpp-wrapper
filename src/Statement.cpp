#include "mysqlw/Statement.hpp"

#include <sstream>
#include <utility>

#include "detail/StatementImpl.hpp"
#include "mysqlw/Error.hpp"

namespace mysqlw {
namespace {

detail::StatementImpl& require(const std::unique_ptr<detail::StatementImpl>& implementation) {
    if (!implementation) {
        throw UsageError("this Statement was moved from and no longer refers to a statement");
    }
    return *implementation;
}

} // namespace

Statement::Statement(std::unique_ptr<detail::StatementImpl> implementation)
    : implementation_(std::move(implementation)) {}

Statement::~Statement() {}

Statement::Statement(Statement&& other) : implementation_(std::move(other.implementation_)) {}

Statement& Statement::operator=(Statement&& other) {
    if (this != &other) { implementation_ = std::move(other.implementation_); }
    return *this;
}

const std::string& Statement::sql() const { return require(implementation_).sql(); }

std::size_t Statement::parameterCount() const {
    return require(implementation_).parameterCount();
}

void Statement::bind(std::size_t index, const Value& value) {
    require(implementation_).bind(index, value);
}

void Statement::bind(std::size_t index, const char* text) {
    require(implementation_).bind(index, Value(text));
}

void Statement::clearParameters() { require(implementation_).clearParameters(); }

void Statement::requireParameterCount(std::size_t given) const {
    const std::size_t expected = require(implementation_).parameterCount();
    if (given != expected) {
        std::ostringstream out;
        out << "the statement has " << expected
            << (expected == 1 ? " placeholder" : " placeholders") << " but " << given
            << (given == 1 ? " argument was" : " arguments were") << " given";
        throw UsageError(out.str(), require(implementation_).sql());
    }
}

ResultSet Statement::query() { return require(implementation_).query(); }

uint64_t Statement::execute() { return require(implementation_).execute(); }

uint64_t Statement::lastInsertId() const { return require(implementation_).lastInsertId(); }

uint64_t Statement::affectedRows() const { return require(implementation_).affectedRows(); }

} // namespace mysqlw
