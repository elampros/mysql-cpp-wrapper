// src/detail/StatementImpl.hpp - a native prepared statement.
#ifndef MYSQLW_DETAIL_STATEMENTIMPL_HPP
#define MYSQLW_DETAIL_STATEMENTIMPL_HPP

#include <stdint.h>

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "detail/ConnectionHandle.hpp"
#include "detail/Native.hpp"
#include "detail/RowLayout.hpp"
#include "detail/TypeMapping.hpp"
#include "mysqlw/ResultSet.hpp"
#include "mysqlw/Value.hpp"

namespace mysqlw {
namespace detail {

class StatementImpl : public NativeStatementOwner {
public:
    StatementImpl(std::shared_ptr<ConnectionHandle> handle, const std::string& sql);
    ~StatementImpl();

    const std::string& sql() const { return sql_; }
    std::size_t parameterCount() const { return parameters_.size(); }

    /// True when the prepared statement produces a result set. Known from the
    /// prepare, before anything is executed, which is what lets query() and
    /// execute() refuse each other's statements without side effects.
    bool producesRows() const { return producesRows_; }

    void bind(std::size_t index, const Value& value);
    void clearParameters();

    ResultSet query();
    uint64_t execute();

    uint64_t lastInsertId() const { return lastInsertId_; }
    uint64_t affectedRows() const { return affectedRows_; }

    void detachFromConnection();

private:
    StatementImpl(const StatementImpl&);
    StatementImpl& operator=(const StatementImpl&);

    /// One output column's buffers, living as long as the fetch loop.
    struct OutputColumn {
        OutputColumn() : length(0), isNull(0), error(0), variable(false),
                         valueType(ValueType::Null) {}

        std::vector<char> buffer;
        unsigned long length;
        NativeBool isNull;
        NativeBool error;
        bool variable;
        ValueType valueType;
    };

    MYSQL_STMT* requireStatement() const;
    void requireEveryParameterBound() const;
    void bindParameters();
    void runNative();
    ResultSet fetchAll(MYSQL_RES* metadata);
    Value readFixedColumn(const OutputColumn& column) const;
    Value readVariableColumn(unsigned int index, const OutputColumn& column);
    void discardRemainingResults();
    void closeNative();

    /// Reads the statement's error, marks the connection broken when the error
    /// means it is, and throws. Never returns.
    void fail(const std::string& what) const;

    std::shared_ptr<ConnectionHandle> handle_;
    std::string sql_;
    MYSQL_STMT* statement_;
    std::vector<ParameterSlot> parameters_;
    std::vector<MYSQL_BIND> parameterBinds_;
    std::vector<NativeBool> parameterNullFlags_;
    uint64_t affectedRows_;
    uint64_t lastInsertId_;
    bool producesRows_;
};

} // namespace detail
} // namespace mysqlw

#endif // MYSQLW_DETAIL_STATEMENTIMPL_HPP
