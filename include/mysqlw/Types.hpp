// mysqlw/Types.hpp - the value types the wrapper exchanges with the database.
//
// Design notes, all of them in service of correctness:
//
//  * Blob is a distinct type from std::string, so a binary column and a text
//    column can never be confused, and embedded NUL bytes are never lost.
//  * Date/Time/DateTime keep every component the server can send, including
//    the zero date ('0000-00-00') that MySQL 5.x happily stores, and the
//    negative, beyond-24-hour TIME range (-838:59:59 .. 838:59:59).
//  * Decimal is exact text, never a double. DECIMAL(20,6) does not survive a
//    round trip through binary floating point and we refuse to pretend it does.
#ifndef MYSQLW_TYPES_HPP
#define MYSQLW_TYPES_HPP

#include <cstddef>
#include <stdint.h>

#include <iosfwd>
#include <string>
#include <vector>

// Every validating operation in this header reports failure by throwing one of
// the wrapper's exceptions, so the exception types belong to its interface.
#include "mysqlw/Error.hpp"

namespace mysqlw {

// ---------------------------------------------------------------------------
// Column types as reported by the server
// ---------------------------------------------------------------------------

/// The SQL type of a result column. Mirrors what the server reports; the
/// signedness lives separately in ColumnInfo::isUnsigned.
enum class ColumnType {
    Unknown,
    Null,
    TinyInt,
    SmallInt,
    MediumInt,
    Int,
    BigInt,
    Year,
    Decimal,
    Float,
    Double,
    Bit,
    Date,
    Time,
    DateTime,
    Timestamp,
    Char,
    VarChar,
    Text,
    Binary,
    VarBinary,
    Blob,
    Enum,
    Set,
    Json,
    Geometry
};

const char* toString(ColumnType type);

/// True for types the wrapper presents as an integer.
bool isIntegerType(ColumnType type);
/// True for types the wrapper presents as binary bytes rather than text.
bool isBinaryType(ColumnType type);
/// True for DATE, TIME, DATETIME and TIMESTAMP.
bool isTemporalType(ColumnType type);

// ---------------------------------------------------------------------------
// Blob
// ---------------------------------------------------------------------------

/// A sequence of raw bytes, as stored in BINARY/VARBINARY/BLOB/BIT columns.
class Blob {
public:
    typedef std::vector<unsigned char> Bytes;

    Blob() {}
    Blob(const void* data, std::size_t size);
    explicit Blob(Bytes bytes) : bytes_(std::move(bytes)) {}

    /// Copies the bytes of `text` verbatim, NUL bytes included.
    static Blob fromString(const std::string& text);

    const unsigned char* data() const { return bytes_.empty() ? NULL : &bytes_[0]; }
    std::size_t size() const { return bytes_.size(); }
    bool empty() const { return bytes_.empty(); }

    const Bytes& bytes() const { return bytes_; }
    Bytes& bytes() { return bytes_; }

    void clear() { bytes_.clear(); }

    /// The bytes as a std::string, verbatim. No charset interpretation.
    std::string toString() const;

    /// Lowercase hexadecimal, for logs and error messages.
    std::string toHex() const;

    /// Interprets the bytes as a big-endian unsigned integer, which is how the
    /// server sends BIT columns. Throws OutOfRangeError beyond 8 bytes.
    uint64_t toUInt64() const;

private:
    Bytes bytes_;
};

bool operator==(const Blob& a, const Blob& b);
bool operator!=(const Blob& a, const Blob& b);

// ---------------------------------------------------------------------------
// Temporal types
// ---------------------------------------------------------------------------

/// A calendar date, as stored in a DATE column.
///
/// The components are validated against the ranges the protocol can carry
/// (year 0..9999, month 0..12, day 0..31) but NOT against the calendar: MySQL
/// can be configured to store 2024-02-31 and the zero date 0000-00-00, and a
/// wrapper that cannot represent what the server holds is worse than useless.
/// Use isValidCalendarDate() when you need real calendar validity.
class Date {
public:
    Date() : year_(0), month_(0), day_(0) {}
    Date(int year, int month, int day);

    int year() const { return year_; }
    int month() const { return month_; }
    int day() const { return day_; }

    /// True for '0000-00-00'.
    bool isZero() const { return year_ == 0 && month_ == 0 && day_ == 0; }

    /// True when the date exists in the proleptic Gregorian calendar, leap
    /// years included. False for the zero date and for 2024-02-31.
    bool isValidCalendarDate() const;

    /// "YYYY-MM-DD".
    std::string toString() const;

    /// Parses "YYYY-MM-DD". Throws TypeMismatchError on anything else.
    static Date parse(const std::string& text);

private:
    int year_;
    int month_;
    int day_;
};

bool operator==(const Date& a, const Date& b);
bool operator!=(const Date& a, const Date& b);
bool operator<(const Date& a, const Date& b);

/// A time of day or a duration, as stored in a TIME column.
///
/// MySQL's TIME is a signed duration, not a clock reading: the range is
/// -838:59:59 to 838:59:59, so the hour field is not limited to 23 and the
/// sign is carried separately.
class Time {
public:
    Time() : negative_(false), hour_(0), minute_(0), second_(0), microsecond_(0) {}
    Time(int hour, int minute, int second, uint32_t microsecond = 0, bool negative = false);

    bool isNegative() const { return negative_; }
    int hour() const { return hour_; }
    int minute() const { return minute_; }
    int second() const { return second_; }
    uint32_t microsecond() const { return microsecond_; }

    /// The whole value as a signed count of microseconds.
    int64_t totalMicroseconds() const;

    /// "HH:MM:SS" or "-HH:MM:SS.ffffff" when microseconds are non-zero.
    std::string toString() const;

    /// Parses "[-]HH:MM:SS[.ffffff]". Throws TypeMismatchError otherwise.
    static Time parse(const std::string& text);

private:
    bool negative_;
    int hour_;
    int minute_;
    int second_;
    uint32_t microsecond_;
};

bool operator==(const Time& a, const Time& b);
bool operator!=(const Time& a, const Time& b);
bool operator<(const Time& a, const Time& b);

/// A date and time of day, as stored in DATETIME and TIMESTAMP columns.
///
/// Unlike Time this is a clock reading: the hour is 0..23 and there is no sign.
/// Like Date it can hold the zero value, which MySQL 5.x stores.
class DateTime {
public:
    DateTime() : hour_(0), minute_(0), second_(0), microsecond_(0) {}
    DateTime(int year, int month, int day,
             int hour, int minute, int second, uint32_t microsecond = 0);
    DateTime(const Date& date, int hour, int minute, int second, uint32_t microsecond = 0);

    const Date& date() const { return date_; }
    int year() const { return date_.year(); }
    int month() const { return date_.month(); }
    int day() const { return date_.day(); }
    int hour() const { return hour_; }
    int minute() const { return minute_; }
    int second() const { return second_; }
    uint32_t microsecond() const { return microsecond_; }

    /// True for '0000-00-00 00:00:00'.
    bool isZero() const;

    /// True when the date part is a real calendar date.
    bool isValidCalendarDate() const { return date_.isValidCalendarDate(); }

    /// "YYYY-MM-DD HH:MM:SS", with ".ffffff" when microseconds are non-zero.
    std::string toString() const;

    /// Parses "YYYY-MM-DD HH:MM:SS[.ffffff]"; 'T' is accepted as the separator.
    static DateTime parse(const std::string& text);

private:
    Date date_;
    int hour_;
    int minute_;
    int second_;
    uint32_t microsecond_;
};

bool operator==(const DateTime& a, const DateTime& b);
bool operator!=(const DateTime& a, const DateTime& b);
bool operator<(const DateTime& a, const DateTime& b);

// ---------------------------------------------------------------------------
// Decimal
// ---------------------------------------------------------------------------

/// An exact decimal number, carried as text exactly as the server spells it.
///
/// DECIMAL columns exist precisely because binary floating point cannot
/// represent decimal fractions exactly, so this type never converts through
/// double on the way in or out. Conversions that can lose information are
/// available but must be asked for by name.
class Decimal {
public:
    Decimal() : text_("0") {}

    /// Throws TypeMismatchError when `text` is not a decimal literal, that is
    /// an optional sign, digits, an optional '.' and more digits. No exponent:
    /// the server never sends one for DECIMAL.
    explicit Decimal(const std::string& text);

    static Decimal fromInt64(int64_t value);
    static Decimal fromUInt64(uint64_t value);

    /// Exactly what the server sent, or what was handed to the constructor.
    const std::string& text() const { return text_; }

    /// The same number with redundant zeros and a redundant sign removed, so
    /// that "1.10", "+1.1" and "01.1" all give "1.1" and "-0.0" gives "0".
    /// This is what equality compares.
    std::string normalized() const;

    bool isZero() const;
    bool isNegative() const;

    /// True when there is no fractional part, so toInt64() can be exact.
    bool isIntegral() const;

    /// Exact when isIntegral() and the value fits; throws OutOfRangeError or
    /// TypeMismatchError otherwise.
    int64_t toInt64() const;
    uint64_t toUInt64() const;

    /// Lossy by nature; spelled out so that it is never accidental.
    double toDouble() const;
    long double toLongDouble() const;

private:
    std::string text_;
};

/// Compares numerically, so Decimal("1.10") == Decimal("1.1").
bool operator==(const Decimal& a, const Decimal& b);
bool operator!=(const Decimal& a, const Decimal& b);

// ---------------------------------------------------------------------------
// Stream insertion, for logging and for test diagnostics
// ---------------------------------------------------------------------------

std::ostream& operator<<(std::ostream& stream, ColumnType type);
std::ostream& operator<<(std::ostream& stream, const Blob& blob);
std::ostream& operator<<(std::ostream& stream, const Date& date);
std::ostream& operator<<(std::ostream& stream, const Time& time);
std::ostream& operator<<(std::ostream& stream, const DateTime& dateTime);
std::ostream& operator<<(std::ostream& stream, const Decimal& decimal);

} // namespace mysqlw

#endif // MYSQLW_TYPES_HPP
