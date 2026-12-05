// mysqlw/Value.hpp - one field of one row, typed, without any MySQL headers.
//
// A Value is what the wrapper fetched, already decoded from the wire format.
// Access is deliberately strict: get<T>() succeeds only when T can hold the
// stored value exactly, and throws otherwise. There is no silent truncation,
// no implicit string-to-number parsing and no NULL-becomes-zero.
#ifndef MYSQLW_VALUE_HPP
#define MYSQLW_VALUE_HPP

#include <iosfwd>
#include <limits>
#include <string>

#include "mysqlw/Error.hpp"
#include "mysqlw/Nullable.hpp"
#include "mysqlw/Types.hpp"

namespace mysqlw {

/// The storage type the wrapper chose for a fetched field, derived from the
/// column's SQL type. Independent of the C++ type you later ask for.
enum class ValueType {
    Null,
    Int64,     ///< Signed integer columns, and YEAR.
    UInt64,    ///< Integer columns declared UNSIGNED.
    Double,    ///< FLOAT and DOUBLE.
    String,    ///< CHAR, VARCHAR, TEXT, ENUM, SET, JSON (character data).
    Blob,      ///< BINARY, VARBINARY, BLOB, BIT, GEOMETRY (byte data).
    Date,      ///< DATE.
    Time,      ///< TIME.
    DateTime,  ///< DATETIME and TIMESTAMP.
    Decimal    ///< DECIMAL and NUMERIC, as exact text.
};

const char* toString(ValueType type);

class Value;

namespace detail {

/// Declared here, specialised below; produces T from a Value or throws.
/// The primary template exists only to give a readable compiler error.
template <typename T>
struct ValueCast {
    // The condition is dependent on T so that it only fires on instantiation.
    static_assert(sizeof(T) == 0,
                  "mysqlw: Value::get<T>() does not support this type. Supported: "
                  "bool, the signed and unsigned integer types, float, double, "
                  "std::string, Blob, Date, Time, DateTime, Decimal.");
};

int64_t  valueToSigned(const Value& value, int64_t minimum, int64_t maximum);
uint64_t valueToUnsigned(const Value& value, uint64_t maximum);
double   valueToDouble(const Value& value);
bool     valueToBool(const Value& value);

} // namespace detail

/// A single field of a result row.
class Value {
public:
    /// Creates a NULL value.
    Value();
    Value(NullType);

    explicit Value(bool value);
    /// Present so that Value(5) is not ambiguous between the wider overloads.
    explicit Value(int value);
    explicit Value(unsigned int value);
    explicit Value(int64_t value);
    explicit Value(uint64_t value);
    explicit Value(double value);
    explicit Value(const std::string& text);
    explicit Value(const char* text);
    explicit Value(const Blob& blob);
    explicit Value(const Date& date);
    explicit Value(const Time& time);
    explicit Value(const DateTime& dateTime);
    explicit Value(const Decimal& decimal);

    ValueType type() const { return type_; }
    bool isNull() const { return type_ == ValueType::Null; }

    // -- Exact accessors ----------------------------------------------------
    // Each throws NullValueError when the value is NULL and
    // TypeMismatchError when the stored type is not the one asked for.

    int64_t asInt64() const;
    uint64_t asUInt64() const;
    double asDouble() const;
    const std::string& asString() const;
    const Blob& asBlob() const;
    Date asDate() const;
    Time asTime() const;
    DateTime asDateTime() const;
    Decimal asDecimal() const;

    // -- Checked conversions ------------------------------------------------

    /// The value as T. Throws NullValueError on NULL, TypeMismatchError when
    /// the conversion is not meaningful, OutOfRangeError when the value does
    /// not fit T exactly.
    template <typename T>
    T get() const { return detail::ValueCast<T>::from(*this); }

    /// Like get<T>(), but a NULL yields an empty Nullable rather than throwing.
    template <typename T>
    Nullable<T> getOpt() const {
        if (isNull()) { return Nullable<T>(); }
        return Nullable<T>(get<T>());
    }

    /// A readable rendering for logs and error messages. Byte data is shown as
    /// hex and long values are abbreviated, so this is never a round trip.
    std::string toDisplayString(std::size_t maximumLength = 64) const;

private:
    friend int64_t detail::valueToSigned(const Value&, int64_t, int64_t);
    friend uint64_t detail::valueToUnsigned(const Value&, uint64_t);
    friend double detail::valueToDouble(const Value&);
    friend bool detail::valueToBool(const Value&);

    /// Plain-old-data part of the payload, so that Value stays cheap to copy
    /// for the common numeric and temporal cases.
    struct Temporal {
        int32_t year;
        int32_t hour;     ///< Signed and unbounded by 24 because TIME needs it.
        uint32_t micro;
        uint8_t month;
        uint8_t day;
        uint8_t minute;
        uint8_t second;
        bool negative;    ///< TIME only.
    };

    union Scalar {
        int64_t signedInteger;
        uint64_t unsignedInteger;
        double real;
        Temporal temporal;
        Scalar() : signedInteger(0) {}
    };

    void requireType(ValueType expected, const char* what) const;

    ValueType type_;
    Scalar scalar_;
    std::string text_;  ///< String and Decimal payload.
    Blob blob_;         ///< Blob payload.
};

/// Compares type and payload. Two NULLs compare equal here, unlike SQL.
bool operator==(const Value& a, const Value& b);
bool operator!=(const Value& a, const Value& b);

std::ostream& operator<<(std::ostream& stream, ValueType type);
std::ostream& operator<<(std::ostream& stream, const Value& value);

// ---------------------------------------------------------------------------
// toValue: turning ordinary C++ values into parameters
// ---------------------------------------------------------------------------
//
// Statement::bind() funnels every parameter through these, which is why there
// is exactly one place where a C++ type's mapping to SQL is decided. To bind a
// type of your own, write a toValue() overload for it in the namespace where
// the type lives; bind() finds it by argument-dependent lookup.

inline Value toValue(NullType) { return Value(); }
inline Value toValue(bool value) { return Value(value); }
inline Value toValue(signed char value) { return Value(static_cast<int64_t>(value)); }
inline Value toValue(short value) { return Value(static_cast<int64_t>(value)); }
inline Value toValue(int value) { return Value(static_cast<int64_t>(value)); }
inline Value toValue(long value) { return Value(static_cast<int64_t>(value)); }
inline Value toValue(long long value) { return Value(static_cast<int64_t>(value)); }
inline Value toValue(unsigned char value) { return Value(static_cast<uint64_t>(value)); }
inline Value toValue(unsigned short value) { return Value(static_cast<uint64_t>(value)); }
inline Value toValue(unsigned int value) { return Value(static_cast<uint64_t>(value)); }
inline Value toValue(unsigned long value) { return Value(static_cast<uint64_t>(value)); }
inline Value toValue(unsigned long long value) { return Value(static_cast<uint64_t>(value)); }
/// A float widens to a double exactly, so nothing is lost on the way in.
inline Value toValue(float value) { return Value(static_cast<double>(value)); }
inline Value toValue(double value) { return Value(value); }
/// A null pointer binds as SQL NULL rather than as an empty string.
inline Value toValue(const char* value) { return Value(value); }
inline Value toValue(const std::string& value) { return Value(value); }
inline Value toValue(const Blob& value) { return Value(value); }
inline Value toValue(const Date& value) { return Value(value); }
inline Value toValue(const Time& value) { return Value(value); }
inline Value toValue(const DateTime& value) { return Value(value); }
inline Value toValue(const Decimal& value) { return Value(value); }
inline Value toValue(const Value& value) { return value; }

/// An empty Nullable binds as SQL NULL.
template <typename T>
Value toValue(const Nullable<T>& value) {
    if (value.isNull()) { return Value(); }
    return toValue(value.value());
}

// ---------------------------------------------------------------------------
// get<T>() specialisations
// ---------------------------------------------------------------------------

namespace detail {

#define MYSQLW_DEFINE_SIGNED_CAST(TYPE, MINIMUM, MAXIMUM)                      \
    template <>                                                                \
    struct ValueCast<TYPE> {                                                   \
        static TYPE from(const Value& value) {                                 \
            return static_cast<TYPE>(                                          \
                valueToSigned(value,                                           \
                              static_cast<int64_t>(MINIMUM),                   \
                              static_cast<int64_t>(MAXIMUM)));                 \
        }                                                                      \
    }

#define MYSQLW_DEFINE_UNSIGNED_CAST(TYPE, MAXIMUM)                             \
    template <>                                                                \
    struct ValueCast<TYPE> {                                                   \
        static TYPE from(const Value& value) {                                 \
            return static_cast<TYPE>(                                          \
                valueToUnsigned(value, static_cast<uint64_t>(MAXIMUM)));       \
        }                                                                      \
    }

// The fundamental types are listed rather than the <stdint.h> aliases so that
// both LP64 and ILP32 are covered without duplicate specialisations.
MYSQLW_DEFINE_SIGNED_CAST(signed char, -0x80, 0x7f);
MYSQLW_DEFINE_SIGNED_CAST(short, -0x8000, 0x7fff);
MYSQLW_DEFINE_SIGNED_CAST(int, (-0x7fffffff - 1), 0x7fffffff);
MYSQLW_DEFINE_SIGNED_CAST(long, std::numeric_limits<long>::min(), std::numeric_limits<long>::max());
MYSQLW_DEFINE_SIGNED_CAST(long long, std::numeric_limits<long long>::min(), std::numeric_limits<long long>::max());

MYSQLW_DEFINE_UNSIGNED_CAST(unsigned char, 0xffu);
MYSQLW_DEFINE_UNSIGNED_CAST(unsigned short, 0xffffu);
MYSQLW_DEFINE_UNSIGNED_CAST(unsigned int, 0xffffffffu);
MYSQLW_DEFINE_UNSIGNED_CAST(unsigned long, std::numeric_limits<unsigned long>::max());
MYSQLW_DEFINE_UNSIGNED_CAST(unsigned long long, std::numeric_limits<unsigned long long>::max());

#undef MYSQLW_DEFINE_SIGNED_CAST
#undef MYSQLW_DEFINE_UNSIGNED_CAST

template <>
struct ValueCast<bool> {
    static bool from(const Value& value) { return valueToBool(value); }
};

template <>
struct ValueCast<float> {
    static float from(const Value& value);
};

template <>
struct ValueCast<double> {
    static double from(const Value& value) { return valueToDouble(value); }
};

template <>
struct ValueCast<std::string> {
    static std::string from(const Value& value);
};

template <>
struct ValueCast<Blob> {
    static Blob from(const Value& value) { return value.asBlob(); }
};

template <>
struct ValueCast<Date> {
    static Date from(const Value& value) { return value.asDate(); }
};

template <>
struct ValueCast<Time> {
    static Time from(const Value& value) { return value.asTime(); }
};

template <>
struct ValueCast<DateTime> {
    static DateTime from(const Value& value) { return value.asDateTime(); }
};

template <>
struct ValueCast<Decimal> {
    static Decimal from(const Value& value);
};

} // namespace detail

} // namespace mysqlw

#endif // MYSQLW_VALUE_HPP
