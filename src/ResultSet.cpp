#include "mysqlw/ResultSet.hpp"

#include <sstream>
#include <utility>

#include "detail/RowLayout.hpp"
#include "mysqlw/Error.hpp"

namespace mysqlw {

ResultSet::ResultSet() : affectedRows_(0), lastInsertId_(0) {}

ResultSet::ResultSet(std::shared_ptr<const detail::RowLayout> layout,
                     std::vector<Row> rows,
                     uint64_t affectedRows,
                     uint64_t lastInsertId)
    : layout_(std::move(layout)),
      rows_(std::move(rows)),
      affectedRows_(affectedRows),
      lastInsertId_(lastInsertId) {}

const Row& ResultSet::at(std::size_t index) const {
    if (index >= rows_.size()) {
        std::ostringstream out;
        out << "row " << index << " does not exist; the result has " << rows_.size()
            << (rows_.size() == 1 ? " row" : " rows");
        throw OutOfRangeError(out.str());
    }
    return rows_[index];
}

const Row& ResultSet::single() const {
    if (rows_.size() != 1) {
        std::ostringstream out;
        out << "expected exactly one row but the query returned " << rows_.size();
        throw OutOfRangeError(out.str());
    }
    return rows_[0];
}

Nullable<Row> ResultSet::singleOrNone() const {
    if (rows_.empty()) { return Nullable<Row>(); }
    if (rows_.size() > 1) {
        std::ostringstream out;
        out << "expected at most one row but the query returned " << rows_.size();
        throw OutOfRangeError(out.str());
    }
    return Nullable<Row>(rows_[0]);
}

std::size_t ResultSet::columnCount() const { return layout_ ? layout_->size() : 0; }

const ColumnInfo& ResultSet::column(std::size_t index) const {
    if (!layout_ || index >= layout_->size()) {
        std::ostringstream out;
        out << "column " << index << " does not exist; the result has " << columnCount()
            << (columnCount() == 1 ? " column" : " columns");
        throw OutOfRangeError(out.str());
    }
    return layout_->column(index);
}

const ColumnInfo& ResultSet::column(const std::string& name) const {
    if (!layout_) {
        throw OutOfRangeError("this result has no columns, so '" + name +
                              "' cannot be looked up");
    }

    std::size_t index = 0;
    switch (layout_->lookup(name, index)) {
        case detail::RowLayout::Found:
            return layout_->column(index);
        case detail::RowLayout::Ambiguous:
            throw OutOfRangeError("more than one column is called '" + name +
                                  "'; give them different aliases in the query");
        case detail::RowLayout::NotFound:
        default:
            throw OutOfRangeError("the result has no column called '" + name + "'");
    }
}

bool ResultSet::hasColumn(const std::string& name) const {
    if (!layout_) { return false; }
    std::size_t index = 0;
    return layout_->lookup(name, index) == detail::RowLayout::Found;
}

std::vector<std::string> ResultSet::columnNames() const {
    std::vector<std::string> names;
    if (!layout_) { return names; }
    names.reserve(layout_->size());
    for (std::size_t index = 0; index < layout_->size(); ++index) {
        names.push_back(layout_->column(index).name());
    }
    return names;
}

} // namespace mysqlw
