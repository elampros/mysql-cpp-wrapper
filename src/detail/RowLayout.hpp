// src/detail/RowLayout.hpp - the column metadata shared by the rows of one
// result set, plus name lookup.
#ifndef MYSQLW_DETAIL_ROWLAYOUT_HPP
#define MYSQLW_DETAIL_ROWLAYOUT_HPP

#include <cstddef>

#include <map>
#include <string>
#include <vector>

#include "mysqlw/ColumnInfo.hpp"

namespace mysqlw {
namespace detail {

class RowLayout {
public:
    enum Lookup {
        Found,
        NotFound,
        Ambiguous  ///< More than one column has that name.
    };

    RowLayout() {}
    explicit RowLayout(std::vector<ColumnInfo> columns);

    std::size_t size() const { return columns_.size(); }
    const std::vector<ColumnInfo>& columns() const { return columns_; }
    const ColumnInfo& column(std::size_t index) const { return columns_[index]; }

    /// Looks a column up by the name it was selected as. Reports an ambiguous
    /// name rather than picking one: in a join, `id` can mean two things, and
    /// guessing is how the wrong column gets read for a year.
    Lookup lookup(const std::string& name, std::size_t& index) const;

private:
    std::vector<ColumnInfo> columns_;
    std::map<std::string, std::size_t> byName_;
    std::map<std::string, bool> duplicated_;
};

} // namespace detail
} // namespace mysqlw

#endif // MYSQLW_DETAIL_ROWLAYOUT_HPP
