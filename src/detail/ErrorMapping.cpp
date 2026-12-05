#include "detail/ErrorMapping.hpp"

#include <cstring>

#include "mysqlw/Error.hpp"

namespace mysqlw {
namespace detail {
namespace {

// Server error numbers we react to by name. These are defined in the client's
// mysqld_error.h, but that header is not shipped by every package, and the
// numbers are part of the protocol and have never changed.
const unsigned int kErDupKey = 1022;              // can't write, duplicate key
const unsigned int kErBadNullError = 1048;        // column cannot be null
const unsigned int kErDupEntry = 1062;            // duplicate entry for key
const unsigned int kErDupUnique = 1169;           // duplicate on a unique index
const unsigned int kErNoReferencedRow = 1216;     // foreign key, parent missing
const unsigned int kErRowIsReferenced = 1217;     // foreign key, child exists
const unsigned int kErRowIsReferenced2 = 1451;
const unsigned int kErNoReferencedRow2 = 1452;
const unsigned int kErDupEntryWithKeyName = 1586;
const unsigned int kErCheckConstraintViolated = 4025;  // MariaDB
const unsigned int kErCheckConstraintViolatedMysql = 3819;

const unsigned int kErLockWaitTimeout = 1205;
const unsigned int kErLockDeadlock = 1213;

const unsigned int kErDataTooLong = 1406;
const unsigned int kErWarnDataOutOfRange = 1264;
const unsigned int kErWarnDataTruncated = 1265;
const unsigned int kErTruncatedWrongValue = 1292;

// Raised by the server while a connection is being set up. They are reported
// through the same channel as any other server error, but they are connection
// failures, not query failures, and no amount of retrying fixes them.
const unsigned int kErAccessDeniedToDatabase = 1044;
const unsigned int kErAccessDenied = 1045;
const unsigned int kErUnknownDatabase = 1049;
const unsigned int kErHostNotPrivileged = 1130;
const unsigned int kErHostIsBlocked = 1129;
const unsigned int kErNotSupportedAuthMode = 1251;
const unsigned int kErDatabaseAccessDenied = 1044;

const unsigned int kErServerShutdown = 1053;
const unsigned int kErTooManyConnections = 1040;
const unsigned int kErConnectionKilled = 1927;    // MariaDB
const unsigned int kErQueryInterrupted = 1317;

// Client error numbers, from errmsg.h. Everything in 2000..2999 is a client
// side error; these are the ones whose meaning we act on.
const unsigned int kCrUnknownError = 2000;
const unsigned int kCrConnectionError = 2002;      // local socket
const unsigned int kCrConnHostError = 2003;        // TCP
const unsigned int kCrUnknownHost = 2005;
const unsigned int kCrServerGone = 2006;
const unsigned int kCrServerHandshakeError = 2012;
const unsigned int kCrServerLost = 2013;
const unsigned int kCrCommandsOutOfSync = 2014;
const unsigned int kCrServerLostExtended = 2055;
const unsigned int kCrClientLimit = 2999;

bool startsWith(const char* text, const char* prefix) {
    if (text == NULL) { return false; }
    return std::strncmp(text, prefix, std::strlen(prefix)) == 0;
}

bool isConstraintViolation(unsigned int code, const char* sqlState) {
    switch (code) {
        case kErDupKey:
        case kErBadNullError:
        case kErDupEntry:
        case kErDupUnique:
        case kErNoReferencedRow:
        case kErRowIsReferenced:
        case kErRowIsReferenced2:
        case kErNoReferencedRow2:
        case kErDupEntryWithKeyName:
        case kErCheckConstraintViolated:
        case kErCheckConstraintViolatedMysql:
            return true;
        default:
            break;
    }
    // SQLSTATE class 23 is "integrity constraint violation", which catches
    // anything the list above misses, in any server version.
    return startsWith(sqlState, "23");
}

/// True for a server error raised while the connection was being established:
/// wrong credentials, no such database, host not allowed.
bool isAuthenticationFailure(unsigned int code, const char* sqlState) {
    switch (code) {
        case kErAccessDeniedToDatabase:
        case kErAccessDenied:
        case kErUnknownDatabase:
        case kErHostNotPrivileged:
        case kErHostIsBlocked:
        case kErNotSupportedAuthMode:
            return true;
        default:
            break;
    }
    // SQLSTATE class 28 is "invalid authorization specification", and 08 is
    // "connection exception".
    return startsWith(sqlState, "28");
}

bool isTruncation(unsigned int code, const char* sqlState) {
    switch (code) {
        case kErDataTooLong:
        case kErWarnDataOutOfRange:
        case kErWarnDataTruncated:
        case kErTruncatedWrongValue:
            return true;
        default:
            break;
    }
    // Class 22 is "data exception".
    return startsWith(sqlState, "22");
}

std::string messageOrDefault(const char* message, unsigned int code) {
    if (message != NULL && message[0] != '\0') { return std::string(message); }
    if (code == 0) { return std::string("the operation failed, with no message from the server"); }
    return std::string("error ") + std::to_string(code) + ", with no message from the server";
}

} // namespace

bool isConnectionFatal(unsigned int code) {
    switch (code) {
        case kCrConnectionError:
        case kCrConnHostError:
        case kCrUnknownHost:
        case kCrServerGone:
        case kCrServerHandshakeError:
        case kCrServerLost:
        case kCrCommandsOutOfSync:
        case kCrServerLostExtended:
        case kErServerShutdown:
        case kErConnectionKilled:
            return true;
        default:
            return false;
    }
}

void throwNativeError(unsigned int code,
                      const char* sqlState,
                      const char* message,
                      const std::string& context) {
    const std::string text = messageOrDefault(message, code);
    const std::string state = (sqlState == NULL) ? std::string() : std::string(sqlState);

    // Order matters: the specific cases first, the broad ones last.

    if (code == kErLockDeadlock || state == "40001") {
        throw DeadlockError(code, state, text, context);
    }

    if (code == kErLockWaitTimeout) {
        throw LockTimeoutError(code, state, text, context);
    }

    if (isConstraintViolation(code, sqlState)) {
        throw ConstraintError(code, state, text, context);
    }

    if (isTruncation(code, sqlState)) {
        throw DataError(ErrorCategory::Truncation, code, state, text, context);
    }

    if (isAuthenticationFailure(code, sqlState)) {
        // Being told "no" is not a transient condition.
        throw ConnectionError(code, state, text, context, false);
    }

    if (code == kErTooManyConnections) {
        // Not our fault and worth retrying in a moment.
        throw ConnectionError(code, state, text, context, true);
    }

    if (isConnectionFatal(code)) {
        // A lost connection is retryable: the transaction is gone, but
        // reconnecting and replaying it is the right response.
        const bool retryable = code != kCrUnknownHost && code != kCrServerHandshakeError;
        throw ConnectionError(code, state, text, context, retryable);
    }

    // SQLSTATE class 08 is "connection exception".
    if (startsWith(sqlState, "08")) {
        throw ConnectionError(code, state, text, context, true);
    }

    if (code == kErQueryInterrupted) {
        throw TimeoutError(code, state, text, context);
    }

    if (code >= kCrUnknownError && code <= kCrClientLimit) {
        // Some other client side problem: out of memory, bad parameters,
        // protocol confusion. Not retryable by itself.
        throw ConnectionError(code, state, text, context, false);
    }

    throw QueryError(code, state, text, context);
}

void throwFromConnection(MYSQL* connection, const std::string& context) {
    if (connection == NULL) {
        throw ConnectionError(0, std::string(), "the connection is closed", context, false);
    }
    throwNativeError(mysql_errno(connection),
                     mysql_sqlstate(connection),
                     mysql_error(connection),
                     context);
}

void throwFromStatement(MYSQL_STMT* statement, const std::string& context) {
    if (statement == NULL) {
        throw UsageError("the statement is not prepared", context);
    }
    throwNativeError(mysql_stmt_errno(statement),
                     mysql_stmt_sqlstate(statement),
                     mysql_stmt_error(statement),
                     context);
}

} // namespace detail
} // namespace mysqlw
