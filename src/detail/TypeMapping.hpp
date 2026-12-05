// src/detail/TypeMapping.hpp - between the C API's types and the wrapper's.
#ifndef MYSQLW_DETAIL_TYPEMAPPING_HPP
#define MYSQLW_DETAIL_TYPEMAPPING_HPP

#include <vector>

#include "detail/Native.hpp"
#include "mysqlw/ColumnInfo.hpp"
#include "mysqlw/Types.hpp"
#include "mysqlw/Value.hpp"

namespace mysqlw {
namespace detail {

// -- Result metadata --------------------------------------------------------

/// What the server says a column is, in the wrapper's vocabulary. The binary
/// character set, not the BINARY flag, decides whether a string type is bytes
/// or characters: the flag is set for BLOBs regardless of their charset, which
/// is a classic source of mangled text.
ColumnType columnTypeFromNative(enum_field_types nativeType,
                                unsigned int flags,
                                unsigned int characterSet);

/// The storage the wrapper will produce for values of such a column.
ValueType valueTypeFor(ColumnType type, bool isUnsigned);

ColumnInfo columnInfoFromField(const MYSQL_FIELD& field);

// -- Fetching ---------------------------------------------------------------

/// The buffer type to bind for a column that produces `type`.
enum_field_types fetchBufferTypeFor(ValueType type);

/// True when the value's length is not known before the row is read, so that
/// it has to be fetched in a second pass with an exactly sized buffer.
bool isVariableLength(ValueType type);

Date dateFromNative(const MYSQL_TIME& native);
Time timeFromNative(const MYSQL_TIME& native);
DateTime dateTimeFromNative(const MYSQL_TIME& native);

// -- Binding parameters -----------------------------------------------------

/// One bound parameter, holding its own copy of the data so that nothing the
/// caller owns has to outlive the bind() call.
struct ParameterSlot {
    ParameterSlot()
        : bound(false), isNull(true), type(MYSQL_TYPE_NULL), isUnsigned(false), length(0) {}

    bool bound;
    bool isNull;
    enum_field_types type;
    bool isUnsigned;
    std::vector<char> buffer;
    unsigned long length;
};

/// Copies `value` into `slot`, choosing the wire type for it.
void encodeParameter(const Value& value, ParameterSlot& slot);

/// Points `bind` at the slot's buffer. The slot must outlive the bind.
void fillParameterBind(MYSQL_BIND& bind, ParameterSlot& slot, NativeBool& isNullFlag);

} // namespace detail
} // namespace mysqlw

#endif // MYSQLW_DETAIL_TYPEMAPPING_HPP
