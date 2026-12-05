// mysqlw/ColumnInfo.hpp - what the server said about a result column.
#ifndef MYSQLW_COLUMNINFO_HPP
#define MYSQLW_COLUMNINFO_HPP

#include <stdint.h>

#include <iosfwd>
#include <string>

#include "mysqlw/Types.hpp"
#include "mysqlw/Value.hpp"

namespace mysqlw {

/// Metadata for one column of a result set.
///
/// `name()` is what you select it as, so it is what you look a column up by;
/// `originalName()` is the column's own name in the table. For
/// `SELECT total AS sum_due FROM invoices`, name() is "sum_due" and
/// originalName() is "total".
class ColumnInfo {
public:
    ColumnInfo();

    ColumnInfo(std::string name,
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
               unsigned int decimals);

    const std::string& name() const { return name_; }
    const std::string& originalName() const { return originalName_; }
    const std::string& table() const { return table_; }
    const std::string& originalTable() const { return originalTable_; }
    const std::string& database() const { return database_; }

    /// The SQL type the server reported.
    ColumnType type() const { return type_; }

    /// The type the wrapper will produce for values of this column, so you can
    /// tell in advance which get<T>() calls will work.
    ValueType valueType() const { return valueType_; }

    bool isUnsigned() const { return isUnsigned_; }
    bool isNullable() const { return isNullable_; }
    bool isPrimaryKey() const { return isPrimaryKey_; }
    bool isAutoIncrement() const { return isAutoIncrement_; }

    /// True when the column holds bytes rather than characters, which is how
    /// BINARY/VARBINARY/BLOB are told apart from CHAR/VARCHAR/TEXT.
    bool isBinary() const { return isBinary_; }

    /// The declared maximum length, in bytes.
    uint64_t displayLength() const { return displayLength_; }

    /// The number of decimal places, for DECIMAL and the temporal types.
    unsigned int decimals() const { return decimals_; }

    /// "name INT UNSIGNED NOT NULL", for logs and error messages.
    std::string toString() const;

private:
    std::string name_;
    std::string originalName_;
    std::string table_;
    std::string originalTable_;
    std::string database_;
    ColumnType type_;
    ValueType valueType_;
    bool isUnsigned_;
    bool isNullable_;
    bool isPrimaryKey_;
    bool isAutoIncrement_;
    bool isBinary_;
    uint64_t displayLength_;
    unsigned int decimals_;
};

std::ostream& operator<<(std::ostream& stream, const ColumnInfo& column);

} // namespace mysqlw

#endif // MYSQLW_COLUMNINFO_HPP
