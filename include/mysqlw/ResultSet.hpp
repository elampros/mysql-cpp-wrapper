// mysqlw/ResultSet.hpp - the rows a query returned.
//
// Rows are materialised: by the time you hold a ResultSet the server is done
// with the statement and every value is in memory. That costs memory on a
// large result, and buys the thing we care about more: a row cannot become
// invalid while you are reading it, and the statement can be reused or thrown
// away without a thought.
//
// For results too large to hold, see Statement::stream() (planned).
#ifndef MYSQLW_RESULTSET_HPP
#define MYSQLW_RESULTSET_HPP

#include <stdint.h>

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "mysqlw/ColumnInfo.hpp"
#include "mysqlw/Nullable.hpp"
#include "mysqlw/Row.hpp"

namespace mysqlw {

class ResultSet {
public:
    typedef std::vector<Row>::const_iterator const_iterator;
    typedef const_iterator iterator;

    ResultSet();
    ResultSet(std::shared_ptr<const detail::RowLayout> layout,
              std::vector<Row> rows,
              uint64_t affectedRows,
              uint64_t lastInsertId);

    // -- Rows ---------------------------------------------------------------

    std::size_t size() const { return rows_.size(); }
    bool empty() const { return rows_.empty(); }

    /// Throws OutOfRangeError when `index` is past the last row.
    const Row& at(std::size_t index) const;
    const Row& operator[](std::size_t index) const { return at(index); }

    const_iterator begin() const { return rows_.begin(); }
    const_iterator end() const { return rows_.end(); }

    /// The only row. Throws OutOfRangeError when there is not exactly one, so
    /// "this lookup must find one record" needs no hand-written check.
    ///
    /// Returned by value on purpose. It is the one accessor people reach for
    /// on a temporary - `connection.query(...).single()` - and a reference
    /// into a result set that has already been destroyed is a bug the compiler
    /// cannot always catch. A Row is a vector of values and a shared pointer,
    /// so the copy is cheap, and `const Row& row = ...single();` is then safe
    /// because the temporary's lifetime is extended.
    Row single() const;

    /// The only row, or nothing. Throws when there is more than one.
    Nullable<Row> singleOrNone() const;

    /// The first column of the only row, as T. For SELECT COUNT(*) and friends.
    template <typename T>
    T scalar() const {
        return single().get<T>(static_cast<std::size_t>(0));
    }

    /// Like scalar<T>(), but a NULL yields an empty Nullable.
    template <typename T>
    Nullable<T> scalarOpt() const {
        return single().getOpt<T>(static_cast<std::size_t>(0));
    }

    // -- Columns ------------------------------------------------------------

    std::size_t columnCount() const;
    const ColumnInfo& column(std::size_t index) const;
    const ColumnInfo& column(const std::string& name) const;
    bool hasColumn(const std::string& name) const;
    std::vector<std::string> columnNames() const;

    // -- Statement outcome --------------------------------------------------

    /// Rows changed by the statement. For a SELECT this is the row count.
    /// Note that by default the server reports *changed* rows, so an UPDATE
    /// that writes the same values it found reports 0; set
    /// ConnectionConfig::reportFoundRows(true) to count matched rows instead.
    uint64_t affectedRows() const { return affectedRows_; }

    /// The AUTO_INCREMENT value the statement generated, or 0 if none.
    uint64_t lastInsertId() const { return lastInsertId_; }

private:
    std::shared_ptr<const detail::RowLayout> layout_;
    std::vector<Row> rows_;
    uint64_t affectedRows_;
    uint64_t lastInsertId_;
};

} // namespace mysqlw

#endif // MYSQLW_RESULTSET_HPP
