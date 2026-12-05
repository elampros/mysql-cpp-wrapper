#include "detail/StatementImpl.hpp"

#include <cstring>
#include <sstream>
#include <utility>

#include "detail/ErrorMapping.hpp"
#include "detail/ThreadSetup.hpp"
#include "mysqlw/Error.hpp"

namespace mysqlw {
namespace detail {
namespace {

/// How many bytes a fixed-size column needs in its output buffer.
std::size_t fixedBufferSize(ValueType type) {
    switch (type) {
        case ValueType::Int64:
        case ValueType::UInt64:
            return sizeof(int64_t);
        case ValueType::Double:
            return sizeof(double);
        case ValueType::Date:
        case ValueType::Time:
        case ValueType::DateTime:
            return sizeof(MYSQL_TIME);
        default:
            return 0;
    }
}

const my_ulonglong kUnknownRowCount = static_cast<my_ulonglong>(-1);

} // namespace

StatementImpl::StatementImpl(std::shared_ptr<ConnectionHandle> handle, const std::string& sql)
    : handle_(std::move(handle)), sql_(sql), statement_(NULL), affectedRows_(0),
      lastInsertId_(0), producesRows_(false) {
    ensureReady();
    UseScope scope(*handle_);

    MYSQL* connection = handle_->native();

    statement_ = mysql_stmt_init(connection);
    if (statement_ == NULL) {
        throwFromConnection(connection, "preparing: " + sql_);
    }

    if (mysql_stmt_prepare(statement_, sql_.c_str(), static_cast<unsigned long>(sql_.size())) != 0) {
        // Read the error before closing the statement, which clears it.
        const unsigned int code = mysql_stmt_errno(statement_);
        const std::string state = mysql_stmt_sqlstate(statement_) == NULL
                                      ? std::string()
                                      : std::string(mysql_stmt_sqlstate(statement_));
        const std::string message = mysql_stmt_error(statement_) == NULL
                                        ? std::string()
                                        : std::string(mysql_stmt_error(statement_));
        mysql_stmt_close(statement_);
        statement_ = NULL;
        if (isConnectionFatal(code)) {
            handle_->markBroken("error " + std::to_string(code) + " while preparing a statement");
        }
        throwNativeError(code, state.c_str(), message.c_str(), "preparing: " + sql_);
    }

    parameters_.resize(static_cast<std::size_t>(mysql_stmt_param_count(statement_)));

    // The prepare response carries the result set's shape, so we already know
    // whether this statement returns rows. Finding out now rather than after
    // executing is what makes "query() on an INSERT" an error that changes
    // nothing: the mistake is caught before the row is written.
    producesRows_ = mysql_stmt_field_count(statement_) > 0;

    handle_->registerStatement(this);
}

StatementImpl::~StatementImpl() {
    if (statement_ != NULL) {
        handle_->unregisterStatement(this);
        closeNative();
    }
}

void StatementImpl::closeNative() {
    if (statement_ == NULL) { return; }
    // Only safe while the connection is open; a closed connection has already
    // detached us through detachFromConnection().
    mysql_stmt_close(statement_);
    statement_ = NULL;
}

void StatementImpl::detachFromConnection() {
    // Called by ConnectionHandle::close(), which is about to free the MYSQL.
    closeNative();
}

MYSQL_STMT* StatementImpl::requireStatement() const {
    if (statement_ == NULL) {
        throw UsageError("this statement can no longer be used because its connection was closed",
                         sql_);
    }
    return statement_;
}

void StatementImpl::fail(const std::string& what) const {
    MYSQL_STMT* statement = requireStatement();
    const unsigned int code = mysql_stmt_errno(statement);
    if (isConnectionFatal(code)) {
        handle_->markBroken("error " + std::to_string(code) + " while " + what);
    }
    throwFromStatement(statement, what + ": " + sql_);
}

// ---------------------------------------------------------------------------
// Parameters
// ---------------------------------------------------------------------------

void StatementImpl::bind(std::size_t index, const Value& value) {
    requireStatement();
    if (index >= parameters_.size()) {
        std::ostringstream out;
        out << "parameter " << index << " does not exist; the statement has "
            << parameters_.size()
            << (parameters_.size() == 1 ? " placeholder" : " placeholders");
        throw OutOfRangeError(out.str(), sql_);
    }
    encodeParameter(value, parameters_[index]);
}

void StatementImpl::clearParameters() {
    for (std::size_t index = 0; index < parameters_.size(); ++index) {
        parameters_[index] = ParameterSlot();
    }
}

void StatementImpl::requireEveryParameterBound() const {
    for (std::size_t index = 0; index < parameters_.size(); ++index) {
        if (!parameters_[index].bound) {
            std::ostringstream out;
            out << "parameter " << index << " of " << parameters_.size()
                << " was never bound; an unbound parameter is a mistake rather than "
                   "an implicit NULL, so bind mysqlw::null if that is what you meant";
            throw UsageError(out.str(), sql_);
        }
    }
}

void StatementImpl::bindParameters() {
    if (parameters_.empty()) { return; }

    parameterBinds_.assign(parameters_.size(), MYSQL_BIND());
    parameterNullFlags_.assign(parameters_.size(), 0);

    for (std::size_t index = 0; index < parameters_.size(); ++index) {
        fillParameterBind(parameterBinds_[index], parameters_[index], parameterNullFlags_[index]);
    }

    if (mysql_stmt_bind_param(requireStatement(), &parameterBinds_[0]) != 0) {
        fail("binding the parameters of");
    }
}

// ---------------------------------------------------------------------------
// Execution
// ---------------------------------------------------------------------------

void StatementImpl::runNative() {
    requireEveryParameterBound();
    bindParameters();

    affectedRows_ = 0;
    lastInsertId_ = 0;

    if (mysql_stmt_execute(requireStatement()) != 0) {
        fail("executing");
    }
}

uint64_t StatementImpl::execute() {
    UseScope scope(*handle_);
    ensureReady();

    if (producesRows_) {
        throw UsageError("this statement returns rows; run it with query() rather than execute()",
                         sql_);
    }

    runNative();

    MYSQL_STMT* statement = requireStatement();

    MYSQL_RES* metadata = mysql_stmt_result_metadata(statement);
    if (metadata != NULL) {
        // The statement returns rows. Consume them before complaining, so that
        // the connection is left usable rather than out of step.
        mysql_free_result(metadata);
        mysql_stmt_store_result(statement);
        mysql_stmt_free_result(statement);
        discardRemainingResults();
        // Reached only when the prepare did not announce a result set but the
        // execution produced one, which a stored procedure call can do.
        throw UsageError("this statement produced rows when it was run; use query() for it",
                         sql_);
    }

    const my_ulonglong affected = mysql_stmt_affected_rows(statement);
    affectedRows_ = (affected == kUnknownRowCount) ? 0 : static_cast<uint64_t>(affected);
    lastInsertId_ = static_cast<uint64_t>(mysql_stmt_insert_id(statement));

    discardRemainingResults();
    mysql_stmt_free_result(statement);
    return affectedRows_;
}

ResultSet StatementImpl::query() {
    UseScope scope(*handle_);
    ensureReady();

    if (!producesRows_) {
        throw UsageError("this statement returns no rows; run it with execute() rather than query()",
                         sql_);
    }

    runNative();

    MYSQL_STMT* statement = requireStatement();

    MYSQL_RES* metadata = mysql_stmt_result_metadata(statement);
    if (metadata == NULL) {
        discardRemainingResults();
        mysql_stmt_free_result(statement);
        throw UsageError("this statement produced no rows when it was run; use execute() for it",
                         sql_);
    }

    ResultSet result;
    try {
        result = fetchAll(metadata);
    } catch (...) {
        mysql_free_result(metadata);
        mysql_stmt_free_result(statement);
        throw;
    }

    mysql_free_result(metadata);
    discardRemainingResults();
    mysql_stmt_free_result(statement);
    return result;
}

ResultSet StatementImpl::fetchAll(MYSQL_RES* metadata) {
    MYSQL_STMT* statement = requireStatement();

    const unsigned int columnCount = mysql_num_fields(metadata);
    MYSQL_FIELD* fields = mysql_fetch_fields(metadata);

    std::vector<ColumnInfo> columns;
    columns.reserve(columnCount);
    for (unsigned int index = 0; index < columnCount; ++index) {
        columns.push_back(columnInfoFromField(fields[index]));
    }

    std::shared_ptr<const RowLayout> layout(new RowLayout(std::move(columns)));

    std::vector<OutputColumn> outputs(columnCount);
    std::vector<MYSQL_BIND> binds(columnCount);

    for (unsigned int index = 0; index < columnCount; ++index) {
        OutputColumn& output = outputs[index];
        output.valueType = layout->column(index).valueType();
        output.variable = isVariableLength(output.valueType);

        MYSQL_BIND& bind = binds[index];
        std::memset(&bind, 0, sizeof(bind));
        bind.buffer_type = fetchBufferTypeFor(output.valueType);
        bind.is_null = &output.isNull;
        bind.length = &output.length;
        bind.error = &output.error;
        bind.is_unsigned = (output.valueType == ValueType::UInt64) ? 1 : 0;

        if (output.variable) {
            // Deliberately a zero length buffer: the fetch then reports the
            // value's real length through bind.length without copying
            // anything, and the value is read in a second pass with a buffer
            // of exactly the right size. This is the only approach that is
            // correct for TEXT and BLOB, whose length is not known in advance.
            // One byte is allocated so that the pointer is never null.
            output.buffer.resize(1);
            bind.buffer = &output.buffer[0];
            bind.buffer_length = 0;
        } else {
            output.buffer.resize(fixedBufferSize(output.valueType));
            bind.buffer = output.buffer.empty() ? NULL : &output.buffer[0];
            bind.buffer_length = static_cast<unsigned long>(output.buffer.size());
        }
    }

    if (columnCount > 0 && mysql_stmt_bind_result(statement, &binds[0]) != 0) {
        fail("binding the result columns of");
    }

    // Buffer the whole result on the client. This is what lets a Row outlive
    // the statement, and it frees the server and the connection immediately.
    if (mysql_stmt_store_result(statement) != 0) {
        fail("buffering the result of");
    }

    const my_ulonglong rowCount = mysql_stmt_num_rows(statement);

    std::vector<Row> rows;
    if (rowCount != kUnknownRowCount) {
        rows.reserve(static_cast<std::size_t>(rowCount));
    }

    for (;;) {
        const int status = mysql_stmt_fetch(statement);
        if (status == MYSQL_NO_DATA) { break; }
        if (status == 1) { fail("fetching a row of"); }
        // status is 0, or MYSQL_DATA_TRUNCATED because of the zero length
        // buffers above, which is expected and handled per column.

        std::vector<Value> values;
        values.reserve(columnCount);

        for (unsigned int index = 0; index < columnCount; ++index) {
            OutputColumn& output = outputs[index];
            if (output.isNull != 0 || output.valueType == ValueType::Null) {
                values.push_back(Value());
            } else if (output.variable) {
                values.push_back(readVariableColumn(index, output));
            } else {
                if (output.error != 0) {
                    std::ostringstream out;
                    out << "the server's value for " << layout->column(index).toString()
                        << " did not fit the buffer bound for it";
                    throw TruncationError(out.str(), sql_);
                }
                values.push_back(readFixedColumn(output));
            }
        }

        rows.push_back(Row(layout, std::move(values)));
    }

    const uint64_t reportedRows = static_cast<uint64_t>(rows.size());
    lastInsertId_ = static_cast<uint64_t>(mysql_stmt_insert_id(statement));
    affectedRows_ = reportedRows;

    return ResultSet(layout, std::move(rows), reportedRows, lastInsertId_);
}

Value StatementImpl::readFixedColumn(const OutputColumn& column) const {
    switch (column.valueType) {
        case ValueType::Int64: {
            int64_t stored = 0;
            std::memcpy(&stored, &column.buffer[0], sizeof(stored));
            return Value(stored);
        }
        case ValueType::UInt64: {
            uint64_t stored = 0;
            std::memcpy(&stored, &column.buffer[0], sizeof(stored));
            return Value(stored);
        }
        case ValueType::Double: {
            double stored = 0.0;
            std::memcpy(&stored, &column.buffer[0], sizeof(stored));
            return Value(stored);
        }
        case ValueType::Date: {
            MYSQL_TIME native;
            std::memcpy(&native, &column.buffer[0], sizeof(native));
            return Value(dateFromNative(native));
        }
        case ValueType::Time: {
            MYSQL_TIME native;
            std::memcpy(&native, &column.buffer[0], sizeof(native));
            return Value(timeFromNative(native));
        }
        case ValueType::DateTime: {
            MYSQL_TIME native;
            std::memcpy(&native, &column.buffer[0], sizeof(native));
            return Value(dateTimeFromNative(native));
        }
        default:
            return Value();
    }
}

Value StatementImpl::readVariableColumn(unsigned int index, const OutputColumn& column) {
    const unsigned long length = column.length;

    if (length == 0) {
        // Present but empty, which is not the same as NULL.
        switch (column.valueType) {
            case ValueType::String:
                return Value(std::string());
            case ValueType::Blob:
                return Value(Blob());
            case ValueType::Decimal:
                // An empty DECIMAL is not something the server sends, but if it
                // ever did, zero is the only sensible reading of nothing.
                return Value(Decimal("0"));
            default:
                return Value();
        }
    }

    std::vector<char> data(length);
    unsigned long realLength = 0;
    NativeBool isNull = 0;
    NativeBool error = 0;

    MYSQL_BIND bind;
    std::memset(&bind, 0, sizeof(bind));
    bind.buffer_type = MYSQL_TYPE_STRING;
    bind.buffer = &data[0];
    bind.buffer_length = length;
    bind.length = &realLength;
    bind.is_null = &isNull;
    bind.error = &error;

    if (mysql_stmt_fetch_column(requireStatement(), &bind, index, 0) != 0) {
        std::ostringstream out;
        out << "re-reading column " << index << " of";
        fail(out.str());
    }

    if (error != 0) {
        std::ostringstream out;
        out << "column " << index << " was truncated while being read, even though "
            << length << " bytes were allocated for it";
        throw TruncationError(out.str(), sql_);
    }

    if (isNull != 0) { return Value(); }

    const unsigned long used = realLength < length ? realLength : length;

    switch (column.valueType) {
        case ValueType::String:
            return Value(std::string(&data[0], used));
        case ValueType::Blob:
            return Value(Blob(&data[0], used));
        case ValueType::Decimal:
            return Value(Decimal(std::string(&data[0], used)));
        default:
            return Value();
    }
}

void StatementImpl::discardRemainingResults() {
    // A stored procedure, or a multi-statement call, can leave further results
    // on the connection. They have to be read off before anything else can be
    // sent, or the connection is out of step with the server for good.
    MYSQL* connection = handle_->native();
    MYSQL_STMT* statement = statement_;
    if (statement == NULL) { return; }

    while (mysql_more_results(connection) != 0) {
        const int status = mysql_stmt_next_result(statement);
        if (status > 0) {
            fail("reading a further result of");
        }
        if (status != 0) { break; }
        mysql_stmt_store_result(statement);
        mysql_stmt_free_result(statement);
    }
}

} // namespace detail
} // namespace mysqlw
