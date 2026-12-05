// mysqlw/Statement.hpp - a server-side prepared statement.
//
// This is the only way to run SQL through this library. There is no "execute
// this string" entry point and no escaping function, because a parameter that
// is bound cannot be mistaken for SQL. Injection is not defended against here;
// it is impossible to express.
//
// Parameter data is copied into the statement when you bind it, so nothing the
// caller owns has to stay alive until execution.
#ifndef MYSQLW_STATEMENT_HPP
#define MYSQLW_STATEMENT_HPP

#include <stdint.h>

#include <cstddef>
#include <memory>
#include <string>

#include "mysqlw/ResultSet.hpp"
#include "mysqlw/Value.hpp"

namespace mysqlw {

namespace detail {
class StatementImpl;
}

class Statement {
public:
    ~Statement();

    Statement(Statement&& other);
    Statement& operator=(Statement&& other);

    /// The SQL the statement was prepared from, placeholders included.
    const std::string& sql() const;

    /// How many '?' placeholders the statement has.
    std::size_t parameterCount() const;

    // -- Binding ------------------------------------------------------------

    /// Binds one parameter, counting from zero. Throws OutOfRangeError when
    /// the index is past the last placeholder.
    void bind(std::size_t index, const Value& value);

    /// Binds a C string. A null pointer binds as SQL NULL.
    void bind(std::size_t index, const char* text);

    /// Binds anything toValue() accepts: the integer and floating point types,
    /// std::string, Blob, Date, Time, DateTime, Decimal, Nullable<T> of any of
    /// them, mysqlw::null, and your own types if you write a toValue overload.
    template <typename T>
    void bind(std::size_t index, const T& value) {
        bind(index, toValue(value));
    }

    /// Binds every parameter at once, in order. Throws UsageError when the
    /// number of arguments does not match the number of placeholders, which
    /// catches the commonest SQL mistake there is at the call site.
    template <typename... Args>
    Statement& bindAll(const Args&... args) {
        requireParameterCount(sizeof...(args));
        bindFrom(0, args...);
        return *this;
    }

    /// Forgets every bound parameter, leaving them all unbound.
    void clearParameters();

    // -- Execution ----------------------------------------------------------

    /// Runs the statement and returns its rows. Throws UsageError when a
    /// parameter was never bound: an unbound parameter is a mistake, not an
    /// implicit NULL.
    ResultSet query();

    /// Binds and runs in one call.
    template <typename... Args>
    ResultSet query(const Args&... args) {
        bindAll(args...);
        return query();
    }

    /// Runs a statement that returns no rows and gives the affected row count.
    /// Throws UsageError if the statement does return rows, because a SELECT
    /// run through execute() is almost always a mistake.
    uint64_t execute();

    /// Binds and runs in one call.
    template <typename... Args>
    uint64_t execute(const Args&... args) {
        bindAll(args...);
        return execute();
    }

    /// The AUTO_INCREMENT value the last execution generated, or 0.
    uint64_t lastInsertId() const;

    /// Rows affected by the last execution.
    uint64_t affectedRows() const;

private:
    friend class Connection;

    explicit Statement(std::unique_ptr<detail::StatementImpl> implementation);

    Statement(const Statement&);
    Statement& operator=(const Statement&);

    void requireParameterCount(std::size_t given) const;

    void bindFrom(std::size_t) {}

    template <typename First, typename... Rest>
    void bindFrom(std::size_t index, const First& first, const Rest&... rest) {
        bind(index, first);
        bindFrom(index + 1, rest...);
    }

    std::unique_ptr<detail::StatementImpl> implementation_;
};

} // namespace mysqlw

#endif // MYSQLW_STATEMENT_HPP
