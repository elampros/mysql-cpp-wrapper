#include "mysqlw/Types.hpp"

#include <cstdio>
#include <ostream>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <limits>
#include <sstream>

#include "mysqlw/Error.hpp"

namespace mysqlw {
namespace {

bool isDigit(char c) { return c >= '0' && c <= '9'; }

/// Reads exactly `count` digits starting at `position`, advancing it.
/// Returns false when there are not that many digits.
bool readFixedDigits(const std::string& text, std::size_t& position, int count, int& result) {
    if (position + static_cast<std::size_t>(count) > text.size()) { return false; }
    int value = 0;
    for (int index = 0; index < count; ++index) {
        const char c = text[position + static_cast<std::size_t>(index)];
        if (!isDigit(c)) { return false; }
        value = value * 10 + (c - '0');
    }
    position += static_cast<std::size_t>(count);
    result = value;
    return true;
}

bool expectCharacter(const std::string& text, std::size_t& position, char expected) {
    if (position >= text.size() || text[position] != expected) { return false; }
    ++position;
    return true;
}

/// Reads an optional ".ffffff" fraction and scales it to microseconds.
/// Fewer digits are padded, more than six are refused: the wrapper does not
/// round data behind the caller's back.
bool readOptionalFraction(const std::string& text, std::size_t& position, uint32_t& microseconds) {
    microseconds = 0;
    if (position >= text.size() || text[position] != '.') { return true; }
    ++position;
    std::size_t digits = 0;
    uint32_t value = 0;
    while (position < text.size() && isDigit(text[position])) {
        if (digits == 6) { return false; }
        value = value * 10 + static_cast<uint32_t>(text[position] - '0');
        ++digits;
        ++position;
    }
    if (digits == 0) { return false; }
    for (std::size_t index = digits; index < 6; ++index) { value *= 10; }
    microseconds = value;
    return true;
}

void requireRange(long long value, long long minimum, long long maximum, const char* what) {
    if (value < minimum || value > maximum) {
        std::ostringstream out;
        out << what << " " << value << " is outside the permitted range "
            << minimum << ".." << maximum;
        throw OutOfRangeError(out.str());
    }
}

} // namespace

// ---------------------------------------------------------------------------
// ColumnType
// ---------------------------------------------------------------------------

const char* toString(ColumnType type) {
    switch (type) {
        case ColumnType::Unknown:   return "Unknown";
        case ColumnType::Null:      return "NULL";
        case ColumnType::TinyInt:   return "TINYINT";
        case ColumnType::SmallInt:  return "SMALLINT";
        case ColumnType::MediumInt: return "MEDIUMINT";
        case ColumnType::Int:       return "INT";
        case ColumnType::BigInt:    return "BIGINT";
        case ColumnType::Year:      return "YEAR";
        case ColumnType::Decimal:   return "DECIMAL";
        case ColumnType::Float:     return "FLOAT";
        case ColumnType::Double:    return "DOUBLE";
        case ColumnType::Bit:       return "BIT";
        case ColumnType::Date:      return "DATE";
        case ColumnType::Time:      return "TIME";
        case ColumnType::DateTime:  return "DATETIME";
        case ColumnType::Timestamp: return "TIMESTAMP";
        case ColumnType::Char:      return "CHAR";
        case ColumnType::VarChar:   return "VARCHAR";
        case ColumnType::Text:      return "TEXT";
        case ColumnType::Binary:    return "BINARY";
        case ColumnType::VarBinary: return "VARBINARY";
        case ColumnType::Blob:      return "BLOB";
        case ColumnType::Enum:      return "ENUM";
        case ColumnType::Set:       return "SET";
        case ColumnType::Json:      return "JSON";
        case ColumnType::Geometry:  return "GEOMETRY";
    }
    return "Unknown";
}

bool isIntegerType(ColumnType type) {
    switch (type) {
        case ColumnType::TinyInt:
        case ColumnType::SmallInt:
        case ColumnType::MediumInt:
        case ColumnType::Int:
        case ColumnType::BigInt:
        case ColumnType::Year:
            return true;
        default:
            return false;
    }
}

bool isBinaryType(ColumnType type) {
    switch (type) {
        case ColumnType::Binary:
        case ColumnType::VarBinary:
        case ColumnType::Blob:
        case ColumnType::Bit:
        case ColumnType::Geometry:
            return true;
        default:
            return false;
    }
}

bool isTemporalType(ColumnType type) {
    switch (type) {
        case ColumnType::Date:
        case ColumnType::Time:
        case ColumnType::DateTime:
        case ColumnType::Timestamp:
            return true;
        default:
            return false;
    }
}

// ---------------------------------------------------------------------------
// Blob
// ---------------------------------------------------------------------------

Blob::Blob(const void* data, std::size_t size) {
    if (size == 0) { return; }
    if (data == NULL) {
        throw UsageError("Blob constructed from a null pointer with a non-zero size");
    }
    const unsigned char* begin = static_cast<const unsigned char*>(data);
    bytes_.assign(begin, begin + size);
}

Blob Blob::fromString(const std::string& text) {
    return Blob(text.empty() ? NULL : text.data(), text.size());
}

std::string Blob::toString() const {
    if (bytes_.empty()) { return std::string(); }
    return std::string(reinterpret_cast<const char*>(&bytes_[0]), bytes_.size());
}

std::string Blob::toHex() const {
    static const char kDigits[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes_.size() * 2);
    for (std::size_t index = 0; index < bytes_.size(); ++index) {
        out.push_back(kDigits[(bytes_[index] >> 4) & 0x0f]);
        out.push_back(kDigits[bytes_[index] & 0x0f]);
    }
    return out;
}

uint64_t Blob::toUInt64() const {
    if (bytes_.size() > 8) {
        std::ostringstream out;
        out << "cannot read " << bytes_.size() << " bytes as a 64 bit unsigned integer";
        throw OutOfRangeError(out.str());
    }
    uint64_t result = 0;
    for (std::size_t index = 0; index < bytes_.size(); ++index) {
        result = (result << 8) | static_cast<uint64_t>(bytes_[index]);
    }
    return result;
}

bool operator==(const Blob& a, const Blob& b) { return a.bytes() == b.bytes(); }
bool operator!=(const Blob& a, const Blob& b) { return !(a == b); }

// ---------------------------------------------------------------------------
// Date
// ---------------------------------------------------------------------------

Date::Date(int year, int month, int day)
    : year_(year), month_(month), day_(day) {
    requireRange(year, 0, 9999, "year");
    requireRange(month, 0, 12, "month");
    requireRange(day, 0, 31, "day");
}

bool Date::isValidCalendarDate() const {
    if (year_ < 1 || month_ < 1 || month_ > 12 || day_ < 1) { return false; }
    static const int kDaysPerMonth[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int limit = kDaysPerMonth[month_ - 1];
    if (month_ == 2) {
        const bool leap = (year_ % 4 == 0 && year_ % 100 != 0) || (year_ % 400 == 0);
        if (leap) { limit = 29; }
    }
    return day_ <= limit;
}

std::string Date::toString() const {
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d", year_, month_, day_);
    return std::string(buffer);
}

Date Date::parse(const std::string& text) {
    std::size_t position = 0;
    int year = 0;
    int month = 0;
    int day = 0;
    const bool ok = readFixedDigits(text, position, 4, year) &&
                    expectCharacter(text, position, '-') &&
                    readFixedDigits(text, position, 2, month) &&
                    expectCharacter(text, position, '-') &&
                    readFixedDigits(text, position, 2, day) &&
                    position == text.size();
    if (!ok) {
        throw TypeMismatchError("'" + text + "' is not a date of the form YYYY-MM-DD");
    }
    return Date(year, month, day);
}

bool operator==(const Date& a, const Date& b) {
    return a.year() == b.year() && a.month() == b.month() && a.day() == b.day();
}

bool operator!=(const Date& a, const Date& b) { return !(a == b); }

bool operator<(const Date& a, const Date& b) {
    if (a.year() != b.year()) { return a.year() < b.year(); }
    if (a.month() != b.month()) { return a.month() < b.month(); }
    return a.day() < b.day();
}

// ---------------------------------------------------------------------------
// Time
// ---------------------------------------------------------------------------

Time::Time(int hour, int minute, int second, uint32_t microsecond, bool negative)
    : negative_(negative), hour_(hour), minute_(minute), second_(second), microsecond_(microsecond) {
    // MySQL's TIME range is -838:59:59 .. 838:59:59.
    requireRange(hour, 0, 838, "hour");
    requireRange(minute, 0, 59, "minute");
    requireRange(second, 0, 59, "second");
    requireRange(static_cast<long long>(microsecond), 0, 999999, "microsecond");
}

int64_t Time::totalMicroseconds() const {
    const int64_t seconds = (static_cast<int64_t>(hour_) * 60 + minute_) * 60 + second_;
    const int64_t total = seconds * 1000000 + static_cast<int64_t>(microsecond_);
    return negative_ ? -total : total;
}

std::string Time::toString() const {
    char buffer[32];
    if (microsecond_ != 0) {
        std::snprintf(buffer, sizeof(buffer), "%s%02d:%02d:%02d.%06u",
                      negative_ ? "-" : "", hour_, minute_, second_,
                      static_cast<unsigned>(microsecond_));
    } else {
        std::snprintf(buffer, sizeof(buffer), "%s%02d:%02d:%02d",
                      negative_ ? "-" : "", hour_, minute_, second_);
    }
    return std::string(buffer);
}

Time Time::parse(const std::string& text) {
    std::size_t position = 0;
    bool negative = false;
    if (position < text.size() && (text[position] == '-' || text[position] == '+')) {
        negative = text[position] == '-';
        ++position;
    }

    // The hour part is one to three digits, because 838:59:59 is legal.
    std::size_t hourBegin = position;
    while (position < text.size() && isDigit(text[position])) { ++position; }
    const std::size_t hourDigits = position - hourBegin;
    if (hourDigits == 0 || hourDigits > 3) {
        throw TypeMismatchError("'" + text + "' is not a time of the form [-]HH:MM:SS[.ffffff]");
    }
    int hour = 0;
    for (std::size_t index = hourBegin; index < position; ++index) {
        hour = hour * 10 + (text[index] - '0');
    }

    int minute = 0;
    int second = 0;
    uint32_t microsecond = 0;
    const bool ok = expectCharacter(text, position, ':') &&
                    readFixedDigits(text, position, 2, minute) &&
                    expectCharacter(text, position, ':') &&
                    readFixedDigits(text, position, 2, second) &&
                    readOptionalFraction(text, position, microsecond) &&
                    position == text.size();
    if (!ok) {
        throw TypeMismatchError("'" + text + "' is not a time of the form [-]HH:MM:SS[.ffffff]");
    }
    return Time(hour, minute, second, microsecond, negative);
}

bool operator==(const Time& a, const Time& b) {
    return a.totalMicroseconds() == b.totalMicroseconds();
}

bool operator!=(const Time& a, const Time& b) { return !(a == b); }

bool operator<(const Time& a, const Time& b) {
    return a.totalMicroseconds() < b.totalMicroseconds();
}

// ---------------------------------------------------------------------------
// DateTime
// ---------------------------------------------------------------------------

DateTime::DateTime(int year, int month, int day,
                   int hour, int minute, int second, uint32_t microsecond)
    : date_(year, month, day), hour_(hour), minute_(minute), second_(second),
      microsecond_(microsecond) {
    requireRange(hour, 0, 23, "hour");
    requireRange(minute, 0, 59, "minute");
    requireRange(second, 0, 59, "second");
    requireRange(static_cast<long long>(microsecond), 0, 999999, "microsecond");
}

DateTime::DateTime(const Date& date, int hour, int minute, int second, uint32_t microsecond)
    : date_(date), hour_(hour), minute_(minute), second_(second), microsecond_(microsecond) {
    requireRange(hour, 0, 23, "hour");
    requireRange(minute, 0, 59, "minute");
    requireRange(second, 0, 59, "second");
    requireRange(static_cast<long long>(microsecond), 0, 999999, "microsecond");
}

bool DateTime::isZero() const {
    return date_.isZero() && hour_ == 0 && minute_ == 0 && second_ == 0 && microsecond_ == 0;
}

std::string DateTime::toString() const {
    char buffer[40];
    if (microsecond_ != 0) {
        std::snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d %02d:%02d:%02d.%06u",
                      date_.year(), date_.month(), date_.day(),
                      hour_, minute_, second_, static_cast<unsigned>(microsecond_));
    } else {
        std::snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d %02d:%02d:%02d",
                      date_.year(), date_.month(), date_.day(), hour_, minute_, second_);
    }
    return std::string(buffer);
}

DateTime DateTime::parse(const std::string& text) {
    std::size_t position = 0;
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
    uint32_t microsecond = 0;

    bool ok = readFixedDigits(text, position, 4, year) &&
              expectCharacter(text, position, '-') &&
              readFixedDigits(text, position, 2, month) &&
              expectCharacter(text, position, '-') &&
              readFixedDigits(text, position, 2, day);
    if (ok) {
        if (position < text.size() && (text[position] == ' ' || text[position] == 'T')) {
            ++position;
        } else {
            ok = false;
        }
    }
    ok = ok && readFixedDigits(text, position, 2, hour) &&
         expectCharacter(text, position, ':') &&
         readFixedDigits(text, position, 2, minute) &&
         expectCharacter(text, position, ':') &&
         readFixedDigits(text, position, 2, second) &&
         readOptionalFraction(text, position, microsecond) &&
         position == text.size();
    if (!ok) {
        throw TypeMismatchError("'" + text +
                                "' is not a timestamp of the form YYYY-MM-DD HH:MM:SS[.ffffff]");
    }
    return DateTime(year, month, day, hour, minute, second, microsecond);
}

bool operator==(const DateTime& a, const DateTime& b) {
    return a.date() == b.date() && a.hour() == b.hour() && a.minute() == b.minute() &&
           a.second() == b.second() && a.microsecond() == b.microsecond();
}

bool operator!=(const DateTime& a, const DateTime& b) { return !(a == b); }

bool operator<(const DateTime& a, const DateTime& b) {
    if (a.date() != b.date()) { return a.date() < b.date(); }
    if (a.hour() != b.hour()) { return a.hour() < b.hour(); }
    if (a.minute() != b.minute()) { return a.minute() < b.minute(); }
    if (a.second() != b.second()) { return a.second() < b.second(); }
    return a.microsecond() < b.microsecond();
}

// ---------------------------------------------------------------------------
// Decimal
// ---------------------------------------------------------------------------

Decimal::Decimal(const std::string& text) : text_(text) {
    // An optional sign, then digits, an optional point and more digits.
    // At least one digit must be present. No exponent: DECIMAL never has one.
    std::size_t position = 0;
    if (position < text.size() && (text[position] == '+' || text[position] == '-')) { ++position; }
    std::size_t digitsBefore = 0;
    while (position < text.size() && isDigit(text[position])) { ++position; ++digitsBefore; }
    std::size_t digitsAfter = 0;
    if (position < text.size() && text[position] == '.') {
        ++position;
        while (position < text.size() && isDigit(text[position])) { ++position; ++digitsAfter; }
    }
    if (position != text.size() || (digitsBefore == 0 && digitsAfter == 0)) {
        throw TypeMismatchError("'" + text + "' is not a decimal number");
    }
}

Decimal Decimal::fromInt64(int64_t value) {
    std::ostringstream out;
    out << value;
    return Decimal(out.str());
}

Decimal Decimal::fromUInt64(uint64_t value) {
    std::ostringstream out;
    out << value;
    return Decimal(out.str());
}

std::string Decimal::normalized() const {
    std::size_t position = 0;
    bool negative = false;
    if (position < text_.size() && (text_[position] == '+' || text_[position] == '-')) {
        negative = text_[position] == '-';
        ++position;
    }

    std::string integerPart;
    while (position < text_.size() && isDigit(text_[position])) {
        integerPart.push_back(text_[position]);
        ++position;
    }
    std::string fractionPart;
    if (position < text_.size() && text_[position] == '.') {
        ++position;
        while (position < text_.size() && isDigit(text_[position])) {
            fractionPart.push_back(text_[position]);
            ++position;
        }
    }

    std::size_t firstSignificant = integerPart.find_first_not_of('0');
    integerPart = (firstSignificant == std::string::npos)
                      ? std::string()
                      : integerPart.substr(firstSignificant);

    std::size_t lastSignificant = fractionPart.find_last_not_of('0');
    fractionPart = (lastSignificant == std::string::npos)
                       ? std::string()
                       : fractionPart.substr(0, lastSignificant + 1);

    if (integerPart.empty()) { integerPart = "0"; }

    std::string result;
    const bool isZeroValue = integerPart == "0" && fractionPart.empty();
    if (negative && !isZeroValue) { result.push_back('-'); }
    result += integerPart;
    if (!fractionPart.empty()) {
        result.push_back('.');
        result += fractionPart;
    }
    return result;
}

bool Decimal::isZero() const { return normalized() == "0"; }

bool Decimal::isNegative() const {
    const std::string value = normalized();
    return !value.empty() && value[0] == '-';
}

bool Decimal::isIntegral() const { return normalized().find('.') == std::string::npos; }

int64_t Decimal::toInt64() const {
    const std::string value = normalized();
    if (value.find('.') != std::string::npos) {
        throw TypeMismatchError("decimal '" + text_ + "' has a fractional part and cannot be an integer");
    }
    errno = 0;
    char* end = NULL;
    const long long parsed = std::strtoll(value.c_str(), &end, 10);
    if (errno == ERANGE || end == NULL || *end != '\0') {
        throw OutOfRangeError("decimal '" + text_ + "' does not fit a 64 bit signed integer");
    }
    return static_cast<int64_t>(parsed);
}

uint64_t Decimal::toUInt64() const {
    const std::string value = normalized();
    if (value.find('.') != std::string::npos) {
        throw TypeMismatchError("decimal '" + text_ + "' has a fractional part and cannot be an integer");
    }
    if (!value.empty() && value[0] == '-') {
        throw OutOfRangeError("decimal '" + text_ + "' is negative and cannot be unsigned");
    }
    errno = 0;
    char* end = NULL;
    const unsigned long long parsed = std::strtoull(value.c_str(), &end, 10);
    if (errno == ERANGE || end == NULL || *end != '\0') {
        throw OutOfRangeError("decimal '" + text_ + "' does not fit a 64 bit unsigned integer");
    }
    return static_cast<uint64_t>(parsed);
}

double Decimal::toDouble() const {
    return static_cast<double>(toLongDouble());
}

long double Decimal::toLongDouble() const {
    errno = 0;
    char* end = NULL;
    const long double parsed = std::strtold(text_.c_str(), &end);
    if (end == NULL || *end != '\0') {
        throw TypeMismatchError("decimal '" + text_ + "' could not be converted to a floating point number");
    }
    return parsed;
}

bool operator==(const Decimal& a, const Decimal& b) { return a.normalized() == b.normalized(); }
bool operator!=(const Decimal& a, const Decimal& b) { return !(a == b); }

// ---------------------------------------------------------------------------
// Stream insertion
// ---------------------------------------------------------------------------

std::ostream& operator<<(std::ostream& stream, ColumnType type) {
    return stream << toString(type);
}

std::ostream& operator<<(std::ostream& stream, const Blob& blob) {
    return stream << "0x" << blob.toHex();
}

std::ostream& operator<<(std::ostream& stream, const Date& date) {
    return stream << date.toString();
}

std::ostream& operator<<(std::ostream& stream, const Time& time) {
    return stream << time.toString();
}

std::ostream& operator<<(std::ostream& stream, const DateTime& dateTime) {
    return stream << dateTime.toString();
}

std::ostream& operator<<(std::ostream& stream, const Decimal& decimal) {
    return stream << decimal.text();
}

} // namespace mysqlw
