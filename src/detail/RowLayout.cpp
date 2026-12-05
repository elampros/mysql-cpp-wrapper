#include "detail/RowLayout.hpp"

#include <utility>

namespace mysqlw {
namespace detail {

RowLayout::RowLayout(std::vector<ColumnInfo> columns) : columns_(std::move(columns)) {
    for (std::size_t index = 0; index < columns_.size(); ++index) {
        const std::string& name = columns_[index].name();
        if (byName_.find(name) == byName_.end()) {
            byName_.insert(std::make_pair(name, index));
        } else {
            duplicated_[name] = true;
        }
    }
}

RowLayout::Lookup RowLayout::lookup(const std::string& name, std::size_t& index) const {
    if (duplicated_.find(name) != duplicated_.end()) { return Ambiguous; }
    const std::map<std::string, std::size_t>::const_iterator found = byName_.find(name);
    if (found == byName_.end()) { return NotFound; }
    index = found->second;
    return Found;
}

} // namespace detail
} // namespace mysqlw
