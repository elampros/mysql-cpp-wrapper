#include "mysqlw/Row.hpp"

#include <sstream>
#include <utility>

#include "detail/RowLayout.hpp"

namespace mysqlw {

Row::Row() {}

Row::Row(std::shared_ptr<const detail::RowLayout> layout, std::vector<Value> values)
    : layout_(std::move(layout)), values_(std::move(values)) {}

const Value& Row::at(std::size_t index) const {
    if (index >= values_.size()) {
        std::ostringstream out;
        out << "column " << index << " does not exist; the row has " << values_.size()
            << (values_.size() == 1 ? " column" : " columns");
        throw OutOfRangeError(out.str());
    }
    return values_[index];
}

std::size_t Row::columnIndex(const std::string& name) const {
    if (!layout_) {
        throw OutOfRangeError("this row has no column metadata, so '" + name +
                              "' cannot be looked up by name");
    }

    std::size_t index = 0;
    switch (layout_->lookup(name, index)) {
        case detail::RowLayout::Found:
            return index;

        case detail::RowLayout::Ambiguous: {
            std::ostringstream out;
            out << "more than one column is called '" << name
                << "'; give them different aliases in the query, or read them by position";
            throw OutOfRangeError(out.str());
        }

        case detail::RowLayout::NotFound:
        default: {
            std::ostringstream out;
            out << "the row has no column called '" << name << "'; it has ";
            if (layout_->size() == 0) {
                out << "none";
            } else {
                for (std::size_t position = 0; position < layout_->size(); ++position) {
                    if (position != 0) { out << ", "; }
                    out << "'" << layout_->column(position).name() << "'";
                }
            }
            throw OutOfRangeError(out.str());
        }
    }
}

const Value& Row::at(const std::string& name) const { return values_[columnIndex(name)]; }

bool Row::hasColumn(const std::string& name) const {
    if (!layout_) { return false; }
    std::size_t index = 0;
    return layout_->lookup(name, index) == detail::RowLayout::Found;
}

std::size_t Row::columnCount() const { return layout_ ? layout_->size() : values_.size(); }

const ColumnInfo& Row::column(std::size_t index) const {
    if (!layout_ || index >= layout_->size()) {
        std::ostringstream out;
        out << "column " << index << " does not exist; the row has " << columnCount()
            << (columnCount() == 1 ? " column" : " columns");
        throw OutOfRangeError(out.str());
    }
    return layout_->column(index);
}

const ColumnInfo& Row::column(const std::string& name) const { return column(columnIndex(name)); }

std::string Row::describeColumn(std::size_t index) const {
    std::ostringstream out;
    out << "column " << index;
    if (layout_ && index < layout_->size()) {
        const ColumnInfo& info = layout_->column(index);
        out << " '" << info.name() << "' (" << mysqlw::toString(info.type());
        if (info.isUnsigned()) { out << " UNSIGNED"; }
        out << ")";
    }
    return out.str();
}

std::string Row::toString() const {
    std::ostringstream out;
    for (std::size_t index = 0; index < values_.size(); ++index) {
        if (index != 0) { out << ", "; }
        if (layout_ && index < layout_->size()) {
            out << layout_->column(index).name();
        } else {
            out << index;
        }
        out << "=" << values_[index].toDisplayString();
    }
    return out.str();
}

} // namespace mysqlw
