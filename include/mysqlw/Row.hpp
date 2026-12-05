// mysqlw/Row.hpp - one row of a result set.
//
// A Row owns its values and shares the column metadata with the result set it
// came from. It therefore stays valid after the statement and even the
// connection are gone, which removes a whole class of lifetime bug: there is
// no way to read a row out of a cursor that has already moved on.
#ifndef MYSQLW_ROW_HPP
#define MYSQLW_ROW_HPP

#include <cstddef>

#include <memory>
#include <string>
#include <vector>

#include "mysqlw/ColumnInfo.hpp"
#include "mysqlw/Error.hpp"
#include "mysqlw/Nullable.hpp"
#include "mysqlw/Value.hpp"

namespace mysqlw {

namespace detail {

/// The column metadata shared by every row of one result set. Defined inside
/// the library; a Row only ever holds a pointer to it.
class RowLayout;

/// Converts and, when the conversion fails, adds the column to the message.
/// An error that says "column 3 'amount' (DECIMAL)" is worth a great deal
/// more at three in the morning than one that says "type mismatch".
template <typename T>
T convertWithContext(const Value& value, const std::string& context) {
    try {
        return value.get<T>();
    } catch (const NullValueError& error) {
        throw NullValueError(error.message(), context);
    } catch (const TypeMismatchError& error) {
        throw TypeMismatchError(error.message(), context);
    } catch (const OutOfRangeError& error) {
        throw OutOfRangeError(error.message(), context);
    }
}

} // namespace detail

class Row {
public:
    Row();
    Row(std::shared_ptr<const detail::RowLayout> layout, std::vector<Value> values);

    std::size_t size() const { return values_.size(); }
    bool empty() const { return values_.empty(); }

    // -- Access by position -------------------------------------------------

    /// Throws OutOfRangeError when `index` is past the last column.
    const Value& at(std::size_t index) const;
    const Value& operator[](std::size_t index) const { return at(index); }

    // -- Access by name -----------------------------------------------------

    /// Throws OutOfRangeError when no column has that name, and also when more
    /// than one does: an ambiguous lookup in a join is a bug waiting to
    /// happen, so it is reported rather than resolved arbitrarily.
    const Value& at(const std::string& name) const;
    const Value& operator[](const std::string& name) const { return at(name); }

    /// The position of a column, by name. Same rules as at(name).
    std::size_t columnIndex(const std::string& name) const;

    /// True when exactly one column has that name.
    bool hasColumn(const std::string& name) const;

    // -- Typed access -------------------------------------------------------

    bool isNull(std::size_t index) const { return at(index).isNull(); }
    bool isNull(const std::string& name) const { return at(name).isNull(); }

    /// The value as T. Throws, naming the column, when the value is NULL or
    /// cannot become a T exactly. See Value::get<T>() for the exact rules.
    template <typename T>
    T get(std::size_t index) const {
        return detail::convertWithContext<T>(at(index), describeColumn(index));
    }

    template <typename T>
    T get(const std::string& name) const {
        const std::size_t index = columnIndex(name);
        return detail::convertWithContext<T>(values_[index], describeColumn(index));
    }

    /// Like get<T>(), but a NULL yields an empty Nullable.
    template <typename T>
    Nullable<T> getOpt(std::size_t index) const {
        const Value& value = at(index);
        if (value.isNull()) { return Nullable<T>(); }
        return Nullable<T>(detail::convertWithContext<T>(value, describeColumn(index)));
    }

    template <typename T>
    Nullable<T> getOpt(const std::string& name) const {
        const std::size_t index = columnIndex(name);
        if (values_[index].isNull()) { return Nullable<T>(); }
        return Nullable<T>(detail::convertWithContext<T>(values_[index], describeColumn(index)));
    }

    // -- Metadata -----------------------------------------------------------

    std::size_t columnCount() const;
    const ColumnInfo& column(std::size_t index) const;
    const ColumnInfo& column(const std::string& name) const;

    /// "column 3 'amount' (DECIMAL)", as used in error messages.
    std::string describeColumn(std::size_t index) const;

    /// Every column as "name=value", for logs. Long values are abbreviated.
    std::string toString() const;

private:
    std::shared_ptr<const detail::RowLayout> layout_;
    std::vector<Value> values_;
};

} // namespace mysqlw

#endif // MYSQLW_ROW_HPP
