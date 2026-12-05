#include "mysqlw/ColumnInfo.hpp"

#include <ostream>
#include <sstream>
#include <utility>

namespace mysqlw {

ColumnInfo::ColumnInfo()
    : type_(ColumnType::Unknown),
      valueType_(ValueType::Null),
      isUnsigned_(false),
      isNullable_(true),
      isPrimaryKey_(false),
      isAutoIncrement_(false),
      isBinary_(false),
      displayLength_(0),
      decimals_(0) {}

ColumnInfo::ColumnInfo(std::string name,
                       std::string originalName,
                       std::string table,
                       std::string originalTable,
                       std::string database,
                       ColumnType type,
                       ValueType valueType,
                       bool isUnsigned,
                       bool isNullable,
                       bool isPrimaryKey,
                       bool isAutoIncrement,
                       bool isBinary,
                       uint64_t displayLength,
                       unsigned int decimals)
    : name_(std::move(name)),
      originalName_(std::move(originalName)),
      table_(std::move(table)),
      originalTable_(std::move(originalTable)),
      database_(std::move(database)),
      type_(type),
      valueType_(valueType),
      isUnsigned_(isUnsigned),
      isNullable_(isNullable),
      isPrimaryKey_(isPrimaryKey),
      isAutoIncrement_(isAutoIncrement),
      isBinary_(isBinary),
      displayLength_(displayLength),
      decimals_(decimals) {}

std::string ColumnInfo::toString() const {
    std::ostringstream out;
    out << (name_.empty() ? "(unnamed)" : name_) << " " << mysqlw::toString(type_);
    if (isUnsigned_) { out << " UNSIGNED"; }
    if (!isNullable_) { out << " NOT NULL"; }
    return out.str();
}

std::ostream& operator<<(std::ostream& stream, const ColumnInfo& column) {
    return stream << column.toString();
}

} // namespace mysqlw
