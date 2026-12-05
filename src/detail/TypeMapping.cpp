#include "detail/TypeMapping.hpp"

#include <cstring>
#include <sstream>

#include "mysqlw/Error.hpp"

namespace mysqlw {
namespace detail {
namespace {

template <typename T>
void storeScalar(std::vector<char>& buffer, const T& value) {
    buffer.resize(sizeof(T));
    std::memcpy(&buffer[0], &value, sizeof(T));
}

/// Always leaves at least one byte allocated, so that the buffer pointer
/// handed to the client library is never null: an empty string parameter is
/// still a value, and must not look like a missing one.
void storeBytes(std::vector<char>& buffer, const char* data, std::size_t size) {
    buffer.assign(size == 0 ? 1u : size, '\0');
    if (size != 0) { std::memcpy(&buffer[0], data, size); }
}

MYSQL_TIME emptyNativeTime() {
    MYSQL_TIME native;
    std::memset(&native, 0, sizeof(native));
    return native;
}

} // namespace

// ---------------------------------------------------------------------------
// Result metadata
// ---------------------------------------------------------------------------

ColumnType columnTypeFromNative(enum_field_types nativeType,
                                unsigned int flags,
                                unsigned int characterSet) {
    const bool isBinary = characterSet == kBinaryCharacterSet;

    switch (nativeType) {
        case MYSQL_TYPE_NULL:
            return ColumnType::Null;

        case MYSQL_TYPE_TINY:
            return ColumnType::TinyInt;
        case MYSQL_TYPE_SHORT:
            return ColumnType::SmallInt;
        case MYSQL_TYPE_INT24:
            return ColumnType::MediumInt;
        case MYSQL_TYPE_LONG:
            return ColumnType::Int;
        case MYSQL_TYPE_LONGLONG:
            return ColumnType::BigInt;
        case MYSQL_TYPE_YEAR:
            return ColumnType::Year;

        case MYSQL_TYPE_DECIMAL:
        case MYSQL_TYPE_NEWDECIMAL:
            return ColumnType::Decimal;

        case MYSQL_TYPE_FLOAT:
            return ColumnType::Float;
        case MYSQL_TYPE_DOUBLE:
            return ColumnType::Double;

        case MYSQL_TYPE_BIT:
            return ColumnType::Bit;

        case MYSQL_TYPE_DATE:
        case MYSQL_TYPE_NEWDATE:
            return ColumnType::Date;
        case MYSQL_TYPE_TIME:
            return ColumnType::Time;
        case MYSQL_TYPE_DATETIME:
            return ColumnType::DateTime;
        case MYSQL_TYPE_TIMESTAMP:
            return ColumnType::Timestamp;

        case MYSQL_TYPE_STRING:
            // ENUM and SET arrive as STRING with a flag to say so.
            if ((flags & ENUM_FLAG) != 0) { return ColumnType::Enum; }
            if ((flags & SET_FLAG) != 0) { return ColumnType::Set; }
            return isBinary ? ColumnType::Binary : ColumnType::Char;

        case MYSQL_TYPE_VAR_STRING:
            if ((flags & ENUM_FLAG) != 0) { return ColumnType::Enum; }
            if ((flags & SET_FLAG) != 0) { return ColumnType::Set; }
            return isBinary ? ColumnType::VarBinary : ColumnType::VarChar;

        case MYSQL_TYPE_TINY_BLOB:
        case MYSQL_TYPE_MEDIUM_BLOB:
        case MYSQL_TYPE_LONG_BLOB:
        case MYSQL_TYPE_BLOB:
            return isBinary ? ColumnType::Blob : ColumnType::Text;

        case MYSQL_TYPE_GEOMETRY:
            return ColumnType::Geometry;

#ifdef MYSQL_TYPE_JSON
        case MYSQL_TYPE_JSON:
            return ColumnType::Json;
#endif

        default:
            return ColumnType::Unknown;
    }
}

ValueType valueTypeFor(ColumnType type, bool isUnsigned) {
    switch (type) {
        case ColumnType::Null:
            return ValueType::Null;

        case ColumnType::TinyInt:
        case ColumnType::SmallInt:
        case ColumnType::MediumInt:
        case ColumnType::Int:
        case ColumnType::BigInt:
        case ColumnType::Year:
            return isUnsigned ? ValueType::UInt64 : ValueType::Int64;

        case ColumnType::Decimal:
            return ValueType::Decimal;

        case ColumnType::Float:
        case ColumnType::Double:
            return ValueType::Double;

        case ColumnType::Date:
            return ValueType::Date;
        case ColumnType::Time:
            return ValueType::Time;
        case ColumnType::DateTime:
        case ColumnType::Timestamp:
            return ValueType::DateTime;

        case ColumnType::Char:
        case ColumnType::VarChar:
        case ColumnType::Text:
        case ColumnType::Enum:
        case ColumnType::Set:
        case ColumnType::Json:
            return ValueType::String;

        case ColumnType::Binary:
        case ColumnType::VarBinary:
        case ColumnType::Blob:
        case ColumnType::Bit:
        case ColumnType::Geometry:
            return ValueType::Blob;

        case ColumnType::Unknown:
            // Unknown types are handed over as bytes rather than guessed at.
            return ValueType::Blob;
    }
    return ValueType::Blob;
}

ColumnInfo columnInfoFromField(const MYSQL_FIELD& field) {
    const bool isUnsigned = (field.flags & UNSIGNED_FLAG) != 0;
    const ColumnType type = columnTypeFromNative(field.type, field.flags, field.charsetnr);

    const char* name = field.name == NULL ? "" : field.name;
    const char* originalName = field.org_name == NULL ? "" : field.org_name;
    const char* table = field.table == NULL ? "" : field.table;
    const char* originalTable = field.org_table == NULL ? "" : field.org_table;
    const char* database = field.db == NULL ? "" : field.db;

    return ColumnInfo(std::string(name, field.name_length),
                      std::string(originalName, field.org_name_length),
                      std::string(table, field.table_length),
                      std::string(originalTable, field.org_table_length),
                      std::string(database, field.db_length),
                      type,
                      valueTypeFor(type, isUnsigned),
                      isUnsigned,
                      (field.flags & NOT_NULL_FLAG) == 0,
                      (field.flags & PRI_KEY_FLAG) != 0,
                      (field.flags & AUTO_INCREMENT_FLAG) != 0,
                      field.charsetnr == kBinaryCharacterSet,
                      static_cast<uint64_t>(field.length),
                      field.decimals);
}

// ---------------------------------------------------------------------------
// Fetching
// ---------------------------------------------------------------------------

enum_field_types fetchBufferTypeFor(ValueType type) {
    switch (type) {
        case ValueType::Int64:
        case ValueType::UInt64:
            // Every integer width is fetched as 64 bits, which cannot truncate.
            return MYSQL_TYPE_LONGLONG;
        case ValueType::Double:
            return MYSQL_TYPE_DOUBLE;
        case ValueType::Date:
            return MYSQL_TYPE_DATE;
        case ValueType::Time:
            return MYSQL_TYPE_TIME;
        case ValueType::DateTime:
            return MYSQL_TYPE_DATETIME;
        case ValueType::String:
        case ValueType::Blob:
        case ValueType::Decimal:
            return MYSQL_TYPE_STRING;
        case ValueType::Null:
            // A column the server typed as NULL can only ever yield NULL, and
            // binding MYSQL_TYPE_NULL for output is not accepted by every
            // client version. A zero length string is, and the is_null flag
            // tells us what we need to know anyway.
            return MYSQL_TYPE_STRING;
    }
    return MYSQL_TYPE_STRING;
}

bool isVariableLength(ValueType type) {
    switch (type) {
        case ValueType::String:
        case ValueType::Blob:
        case ValueType::Decimal:
        case ValueType::Null:
            return true;
        default:
            return false;
    }
}

Date dateFromNative(const MYSQL_TIME& native) {
    return Date(static_cast<int>(native.year),
                static_cast<int>(native.month),
                static_cast<int>(native.day));
}

Time timeFromNative(const MYSQL_TIME& native) {
    // The client library folds the protocol's day field back into the hour
    // when it reads a TIME, so day is normally zero here. It is added in
    // anyway, so that a client which leaves it alone is also handled.
    const int hours = static_cast<int>(native.day) * 24 + static_cast<int>(native.hour);
    return Time(hours,
                static_cast<int>(native.minute),
                static_cast<int>(native.second),
                static_cast<uint32_t>(native.second_part),
                native.neg != 0);
}

DateTime dateTimeFromNative(const MYSQL_TIME& native) {
    return DateTime(static_cast<int>(native.year),
                    static_cast<int>(native.month),
                    static_cast<int>(native.day),
                    static_cast<int>(native.hour),
                    static_cast<int>(native.minute),
                    static_cast<int>(native.second),
                    static_cast<uint32_t>(native.second_part));
}

// ---------------------------------------------------------------------------
// Binding parameters
// ---------------------------------------------------------------------------

void encodeParameter(const Value& value, ParameterSlot& slot) {
    slot.bound = true;
    slot.isNull = false;
    slot.isUnsigned = false;
    slot.length = 0;
    slot.buffer.clear();

    switch (value.type()) {
        case ValueType::Null: {
            slot.isNull = true;
            slot.type = MYSQL_TYPE_NULL;
            break;
        }

        case ValueType::Int64: {
            const int64_t stored = value.asInt64();
            slot.type = MYSQL_TYPE_LONGLONG;
            storeScalar(slot.buffer, stored);
            slot.length = sizeof(stored);
            break;
        }

        case ValueType::UInt64: {
            const uint64_t stored = value.asUInt64();
            slot.type = MYSQL_TYPE_LONGLONG;
            slot.isUnsigned = true;
            storeScalar(slot.buffer, stored);
            slot.length = sizeof(stored);
            break;
        }

        case ValueType::Double: {
            const double stored = value.asDouble();
            slot.type = MYSQL_TYPE_DOUBLE;
            storeScalar(slot.buffer, stored);
            slot.length = sizeof(stored);
            break;
        }

        case ValueType::String: {
            const std::string& text = value.asString();
            slot.type = MYSQL_TYPE_STRING;
            storeBytes(slot.buffer, text.data(), text.size());
            slot.length = static_cast<unsigned long>(text.size());
            break;
        }

        case ValueType::Blob: {
            const Blob& blob = value.asBlob();
            slot.type = MYSQL_TYPE_BLOB;
            storeBytes(slot.buffer, reinterpret_cast<const char*>(blob.data()), blob.size());
            slot.length = static_cast<unsigned long>(blob.size());
            break;
        }

        case ValueType::Decimal: {
            // Sent as the exact text the Decimal holds, typed as a decimal, so
            // that the server parses it rather than a floating point value.
            const std::string text = value.asDecimal().text();
            slot.type = MYSQL_TYPE_NEWDECIMAL;
            storeBytes(slot.buffer, text.data(), text.size());
            slot.length = static_cast<unsigned long>(text.size());
            break;
        }

        case ValueType::Date: {
            MYSQL_TIME native = emptyNativeTime();
            const Date date = value.asDate();
            native.year = static_cast<unsigned int>(date.year());
            native.month = static_cast<unsigned int>(date.month());
            native.day = static_cast<unsigned int>(date.day());
            native.time_type = MYSQL_TIMESTAMP_DATE;
            slot.type = MYSQL_TYPE_DATE;
            storeScalar(slot.buffer, native);
            slot.length = sizeof(native);
            break;
        }

        case ValueType::Time: {
            MYSQL_TIME native = emptyNativeTime();
            const Time time = value.asTime();

            // The binary protocol carries a TIME's hour in a single byte and
            // puts whole days in a separate four byte field, so an hour of 838
            // sent as-is arrives as 838 & 0xff, which is 70. The client library
            // does not split it for us on the way out, although it does
            // recombine day and hour on the way in. So we split it here.
            const int totalHours = time.hour();
            native.day = static_cast<unsigned int>(totalHours / 24);
            native.hour = static_cast<unsigned int>(totalHours % 24);

            native.minute = static_cast<unsigned int>(time.minute());
            native.second = static_cast<unsigned int>(time.second());
            native.second_part = time.microsecond();
            native.neg = time.isNegative() ? 1 : 0;
            native.time_type = MYSQL_TIMESTAMP_TIME;
            slot.type = MYSQL_TYPE_TIME;
            storeScalar(slot.buffer, native);
            slot.length = sizeof(native);
            break;
        }

        case ValueType::DateTime: {
            MYSQL_TIME native = emptyNativeTime();
            const DateTime dateTime = value.asDateTime();
            native.year = static_cast<unsigned int>(dateTime.year());
            native.month = static_cast<unsigned int>(dateTime.month());
            native.day = static_cast<unsigned int>(dateTime.day());
            native.hour = static_cast<unsigned int>(dateTime.hour());
            native.minute = static_cast<unsigned int>(dateTime.minute());
            native.second = static_cast<unsigned int>(dateTime.second());
            native.second_part = dateTime.microsecond();
            native.time_type = MYSQL_TIMESTAMP_DATETIME;
            slot.type = MYSQL_TYPE_DATETIME;
            storeScalar(slot.buffer, native);
            slot.length = sizeof(native);
            break;
        }
    }
}

void fillParameterBind(MYSQL_BIND& bind, ParameterSlot& slot, NativeBool& isNullFlag) {
    std::memset(&bind, 0, sizeof(bind));
    isNullFlag = slot.isNull ? 1 : 0;

    bind.buffer_type = slot.type;
    bind.is_null = &isNullFlag;
    bind.is_unsigned = slot.isUnsigned ? 1 : 0;

    if (slot.isNull) {
        bind.buffer = NULL;
        bind.buffer_length = 0;
        bind.length = NULL;
        return;
    }

    // buffer_length is the data length for an input parameter, which is what
    // slot.length holds; the allocation itself may be larger.
    bind.buffer = slot.buffer.empty() ? NULL : &slot.buffer[0];
    bind.buffer_length = slot.length;
    bind.length = &slot.length;
}

} // namespace detail
} // namespace mysqlw
