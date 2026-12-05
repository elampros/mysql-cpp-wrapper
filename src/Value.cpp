#include "mysqlw/Value.hpp"

#include <cmath>
#include <ostream>
#include <sstream>

namespace mysqlw {
namespace {

/// The largest magnitude an integer can have and still be representable in a
/// double without loss: 2^53.
const int64_t kMaximumExactDouble = 9007199254740992LL;

std::string describe(ValueType type) { return std::string(toString(type)); }

} // namespace

const char* toString(ValueType type) {
    switch (type) {
        case ValueType::Null:     return "NULL";
        case ValueType::Int64:    return "Int64";
        case ValueType::UInt64:   return "UInt64";
        case ValueType::Double:   return "Double";
        case ValueType::String:   return "String";
        case ValueType::Blob:     return "Blob";
        case ValueType::Date:     return "Date";
        case ValueType::Time:     return "Time";
        case ValueType::DateTime: return "DateTime";
        case ValueType::Decimal:  return "Decimal";
    }
    return "NULL";
}

// ---------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------

Value::Value() : type_(ValueType::Null) {}
Value::Value(NullType) : type_(ValueType::Null) {}

Value::Value(bool value) : type_(ValueType::Int64) {
    scalar_.signedInteger = value ? 1 : 0;
}

Value::Value(int value) : type_(ValueType::Int64) {
    scalar_.signedInteger = value;
}

Value::Value(unsigned int value) : type_(ValueType::UInt64) {
    scalar_.unsignedInteger = value;
}

Value::Value(int64_t value) : type_(ValueType::Int64) {
    scalar_.signedInteger = value;
}

Value::Value(uint64_t value) : type_(ValueType::UInt64) {
    scalar_.unsignedInteger = value;
}

Value::Value(double value) : type_(ValueType::Double) {
    scalar_.real = value;
}

Value::Value(const std::string& text) : type_(ValueType::String), text_(text) {}

Value::Value(const char* text) : type_(ValueType::String) {
    if (text == NULL) {
        type_ = ValueType::Null;
    } else {
        text_ = text;
    }
}

Value::Value(const Blob& blob) : type_(ValueType::Blob), blob_(blob) {}

Value::Value(const Date& date) : type_(ValueType::Date) {
    scalar_.temporal.year = date.year();
    scalar_.temporal.month = static_cast<uint8_t>(date.month());
    scalar_.temporal.day = static_cast<uint8_t>(date.day());
    scalar_.temporal.hour = 0;
    scalar_.temporal.minute = 0;
    scalar_.temporal.second = 0;
    scalar_.temporal.micro = 0;
    scalar_.temporal.negative = false;
}

Value::Value(const Time& time) : type_(ValueType::Time) {
    scalar_.temporal.year = 0;
    scalar_.temporal.month = 0;
    scalar_.temporal.day = 0;
    scalar_.temporal.hour = time.hour();
    scalar_.temporal.minute = static_cast<uint8_t>(time.minute());
    scalar_.temporal.second = static_cast<uint8_t>(time.second());
    scalar_.temporal.micro = time.microsecond();
    scalar_.temporal.negative = time.isNegative();
}

Value::Value(const DateTime& dateTime) : type_(ValueType::DateTime) {
    scalar_.temporal.year = dateTime.year();
    scalar_.temporal.month = static_cast<uint8_t>(dateTime.month());
    scalar_.temporal.day = static_cast<uint8_t>(dateTime.day());
    scalar_.temporal.hour = dateTime.hour();
    scalar_.temporal.minute = static_cast<uint8_t>(dateTime.minute());
    scalar_.temporal.second = static_cast<uint8_t>(dateTime.second());
    scalar_.temporal.micro = dateTime.microsecond();
    scalar_.temporal.negative = false;
}

Value::Value(const Decimal& decimal) : type_(ValueType::Decimal), text_(decimal.text()) {}

// ---------------------------------------------------------------------------
// Exact accessors
// ---------------------------------------------------------------------------

void Value::requireType(ValueType expected, const char* what) const {
    if (type_ == ValueType::Null) {
        throw NullValueError(std::string("the value is NULL; ") + what +
                             " requires a value (use getOpt<T>() for nullable columns)");
    }
    if (type_ != expected) {
        throw TypeMismatchError(std::string(what) + " requires a " + describe(expected) +
                                " value but the column produced " + describe(type_));
    }
}

int64_t Value::asInt64() const {
    requireType(ValueType::Int64, "asInt64()");
    return scalar_.signedInteger;
}

uint64_t Value::asUInt64() const {
    requireType(ValueType::UInt64, "asUInt64()");
    return scalar_.unsignedInteger;
}

double Value::asDouble() const {
    requireType(ValueType::Double, "asDouble()");
    return scalar_.real;
}

const std::string& Value::asString() const {
    requireType(ValueType::String, "asString()");
    return text_;
}

const Blob& Value::asBlob() const {
    requireType(ValueType::Blob, "asBlob()");
    return blob_;
}

Date Value::asDate() const {
    requireType(ValueType::Date, "asDate()");
    return Date(scalar_.temporal.year, scalar_.temporal.month, scalar_.temporal.day);
}

Time Value::asTime() const {
    requireType(ValueType::Time, "asTime()");
    return Time(scalar_.temporal.hour, scalar_.temporal.minute, scalar_.temporal.second,
                scalar_.temporal.micro, scalar_.temporal.negative);
}

DateTime Value::asDateTime() const {
    requireType(ValueType::DateTime, "asDateTime()");
    return DateTime(scalar_.temporal.year, scalar_.temporal.month, scalar_.temporal.day,
                    scalar_.temporal.hour, scalar_.temporal.minute, scalar_.temporal.second,
                    scalar_.temporal.micro);
}

Decimal Value::asDecimal() const {
    requireType(ValueType::Decimal, "asDecimal()");
    return Decimal(text_);
}

// ---------------------------------------------------------------------------
// Checked conversions
// ---------------------------------------------------------------------------

namespace detail {

int64_t valueToSigned(const Value& value, int64_t minimum, int64_t maximum) {
    int64_t result = 0;
    switch (value.type()) {
        case ValueType::Null:
            throw NullValueError("the value is NULL; get<T>() requires a value "
                                 "(use getOpt<T>() for nullable columns)");
        case ValueType::Int64:
            result = value.scalar_.signedInteger;
            break;
        case ValueType::UInt64: {
            const uint64_t stored = value.scalar_.unsignedInteger;
            if (stored > static_cast<uint64_t>(std::numeric_limits<int64_t>::max())) {
                std::ostringstream out;
                out << "unsigned value " << stored << " does not fit a signed integer";
                throw OutOfRangeError(out.str());
            }
            result = static_cast<int64_t>(stored);
            break;
        }
        case ValueType::Decimal:
            // Exact: refused unless the decimal has no fractional part.
            result = value.asDecimal().toInt64();
            break;
        default:
            throw TypeMismatchError("an integer was requested but the column produced " +
                                    std::string(toString(value.type())));
    }

    if (result < minimum || result > maximum) {
        std::ostringstream out;
        out << "value " << result << " does not fit the requested integer type (range "
            << minimum << ".." << maximum << ")";
        throw OutOfRangeError(out.str());
    }
    return result;
}

uint64_t valueToUnsigned(const Value& value, uint64_t maximum) {
    uint64_t result = 0;
    switch (value.type()) {
        case ValueType::Null:
            throw NullValueError("the value is NULL; get<T>() requires a value "
                                 "(use getOpt<T>() for nullable columns)");
        case ValueType::UInt64:
            result = value.scalar_.unsignedInteger;
            break;
        case ValueType::Int64: {
            const int64_t stored = value.scalar_.signedInteger;
            if (stored < 0) {
                std::ostringstream out;
                out << "value " << stored << " is negative and cannot be read as unsigned";
                throw OutOfRangeError(out.str());
            }
            result = static_cast<uint64_t>(stored);
            break;
        }
        case ValueType::Decimal:
            result = value.asDecimal().toUInt64();
            break;
        default:
            throw TypeMismatchError("an unsigned integer was requested but the column produced " +
                                    std::string(toString(value.type())));
    }

    if (result > maximum) {
        std::ostringstream out;
        out << "value " << result << " does not fit the requested unsigned type (maximum "
            << maximum << ")";
        throw OutOfRangeError(out.str());
    }
    return result;
}

double valueToDouble(const Value& value) {
    switch (value.type()) {
        case ValueType::Null:
            throw NullValueError("the value is NULL; get<T>() requires a value "
                                 "(use getOpt<T>() for nullable columns)");
        case ValueType::Double:
            return value.scalar_.real;
        case ValueType::Int64: {
            const int64_t stored = value.scalar_.signedInteger;
            if (stored > kMaximumExactDouble || stored < -kMaximumExactDouble) {
                std::ostringstream out;
                out << "integer " << stored << " cannot be represented exactly as a double";
                throw OutOfRangeError(out.str());
            }
            return static_cast<double>(stored);
        }
        case ValueType::UInt64: {
            const uint64_t stored = value.scalar_.unsignedInteger;
            if (stored > static_cast<uint64_t>(kMaximumExactDouble)) {
                std::ostringstream out;
                out << "integer " << stored << " cannot be represented exactly as a double";
                throw OutOfRangeError(out.str());
            }
            return static_cast<double>(stored);
        }
        case ValueType::Decimal:
            throw TypeMismatchError("a DECIMAL column cannot be read as a double implicitly, "
                                    "because the conversion loses precision; use "
                                    "asDecimal().toDouble() to ask for it explicitly");
        default:
            throw TypeMismatchError("a floating point number was requested but the column produced " +
                                    std::string(toString(value.type())));
    }
}

bool valueToBool(const Value& value) {
    switch (value.type()) {
        case ValueType::Null:
            throw NullValueError("the value is NULL; get<bool>() requires a value "
                                 "(use getOpt<bool>() for nullable columns)");
        case ValueType::Int64:
        case ValueType::UInt64: {
            // Both representations are compared as signed: the only accepted
            // values are 0 and 1, which are representable either way.
            const int64_t stored = (value.type() == ValueType::Int64)
                                       ? value.scalar_.signedInteger
                                       : static_cast<int64_t>(value.scalar_.unsignedInteger &
                                                              0x7fffffffffffffffULL);
            if (stored == 0) { return false; }
            if (stored == 1) { return true; }
            std::ostringstream out;
            out << "value " << value.toDisplayString()
                << " is not a boolean; only 0 and 1 are accepted "
                << "(read it as an integer if the column stores other values)";
            throw OutOfRangeError(out.str());
        }
        default:
            throw TypeMismatchError("a bool was requested but the column produced " +
                                    std::string(toString(value.type())));
    }
}

float ValueCast<float>::from(const Value& value) {
    const double stored = valueToDouble(value);
    const float narrowed = static_cast<float>(stored);
    // Every float is exactly representable as a double, so a value that came
    // from a FLOAT column round trips. Anything else would lose precision and
    // is refused rather than silently rounded.
    if (std::isnan(stored)) { return narrowed; }
    if (static_cast<double>(narrowed) != stored) {
        std::ostringstream out;
        out.precision(17);
        out << "value " << stored << " cannot be represented exactly as a float; "
            << "read it as a double instead";
        throw OutOfRangeError(out.str());
    }
    return narrowed;
}

std::string ValueCast<std::string>::from(const Value& value) {
    switch (value.type()) {
        case ValueType::Null:
            throw NullValueError("the value is NULL; get<std::string>() requires a value "
                                 "(use getOpt<std::string>() for nullable columns)");
        case ValueType::String:
            return value.asString();
        case ValueType::Decimal:
            return value.asDecimal().text();
        case ValueType::Blob:
            throw TypeMismatchError("this is a binary column; read it with get<Blob>() so that "
                                    "the bytes are not mistaken for text");
        default:
            throw TypeMismatchError("a std::string was requested but the column produced " +
                                    std::string(toString(value.type())) +
                                    "; convert it explicitly if that is what you meant");
    }
}

Decimal ValueCast<Decimal>::from(const Value& value) {
    switch (value.type()) {
        case ValueType::Null:
            throw NullValueError("the value is NULL; get<Decimal>() requires a value "
                                 "(use getOpt<Decimal>() for nullable columns)");
        case ValueType::Decimal:
            return value.asDecimal();
        case ValueType::Int64:
            return Decimal::fromInt64(value.asInt64());
        case ValueType::UInt64:
            return Decimal::fromUInt64(value.asUInt64());
        default:
            throw TypeMismatchError("a Decimal was requested but the column produced " +
                                    std::string(toString(value.type())));
    }
}

} // namespace detail

// ---------------------------------------------------------------------------
// Display and comparison
// ---------------------------------------------------------------------------

std::string Value::toDisplayString(std::size_t maximumLength) const {
    std::ostringstream out;
    switch (type_) {
        case ValueType::Null:
            return "NULL";
        case ValueType::Int64:
            out << scalar_.signedInteger;
            break;
        case ValueType::UInt64:
            out << scalar_.unsignedInteger;
            break;
        case ValueType::Double:
            out.precision(17);
            out << scalar_.real;
            break;
        case ValueType::Decimal:
            out << text_;
            break;
        case ValueType::String: {
            std::string shown = text_;
            if (shown.size() > maximumLength) {
                shown = shown.substr(0, maximumLength) + "...";
            }
            out << "'" << shown << "'";
            break;
        }
        case ValueType::Blob: {
            std::string hex = blob_.toHex();
            const bool truncated = hex.size() > maximumLength;
            if (truncated) { hex = hex.substr(0, maximumLength); }
            out << "0x" << hex;
            if (truncated) { out << "... (" << blob_.size() << " bytes)"; }
            break;
        }
        case ValueType::Date:
            out << asDate().toString();
            break;
        case ValueType::Time:
            out << asTime().toString();
            break;
        case ValueType::DateTime:
            out << asDateTime().toString();
            break;
    }
    return out.str();
}

bool operator==(const Value& a, const Value& b) {
    if (a.type() != b.type()) { return false; }
    switch (a.type()) {
        case ValueType::Null:     return true;
        case ValueType::Int64:    return a.asInt64() == b.asInt64();
        case ValueType::UInt64:   return a.asUInt64() == b.asUInt64();
        case ValueType::Double:   return a.asDouble() == b.asDouble();
        case ValueType::String:   return a.asString() == b.asString();
        case ValueType::Blob:     return a.asBlob() == b.asBlob();
        case ValueType::Date:     return a.asDate() == b.asDate();
        case ValueType::Time:     return a.asTime() == b.asTime();
        case ValueType::DateTime: return a.asDateTime() == b.asDateTime();
        case ValueType::Decimal:  return a.asDecimal() == b.asDecimal();
    }
    return false;
}

bool operator!=(const Value& a, const Value& b) { return !(a == b); }

std::ostream& operator<<(std::ostream& stream, ValueType type) {
    return stream << toString(type);
}

std::ostream& operator<<(std::ostream& stream, const Value& value) {
    return stream << value.toDisplayString();
}

} // namespace mysqlw
