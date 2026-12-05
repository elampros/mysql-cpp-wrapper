#include "detail/ConnectionHandle.hpp"

#include <cstring>
#include <sstream>

#include "detail/ErrorMapping.hpp"
#include "detail/ThreadSetup.hpp"
#include "mysqlw/Error.hpp"

namespace mysqlw {
namespace detail {
namespace {

/// A session setting cannot be sent as a parameter, so its value is checked
/// before it goes into the statement text. These values come from the
/// program's own configuration rather than from input, but a configuration
/// file is input too, and the check costs nothing.
void requireSafeSettingValue(const std::string& value, const char* what) {
    for (std::size_t index = 0; index < value.size(); ++index) {
        const char c = value[index];
        const bool allowed = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                             (c >= '0' && c <= '9') || c == '_' || c == ',' || c == '-' ||
                             c == '+' || c == ':' || c == '/' || c == '.' || c == ' ';
        if (!allowed) {
            std::ostringstream out;
            out << what << " contains the character '" << c
                << "', which is not allowed in a session setting value";
            throw UsageError(out.str());
        }
    }
}

} // namespace

ConnectionHandle::ConnectionHandle(const ConnectionConfig& config)
    : config_(config), native_(NULL), broken_(false), inTransaction_(false), useDepth_(0) {
    config_.validate();
    connect();
}

ConnectionHandle::~ConnectionHandle() {
    if (native_ != NULL) {
        mysql_close(native_);
        native_ = NULL;
    }
}

MYSQL* ConnectionHandle::native() {
    if (native_ == NULL) {
        throw ConnectionError(0, std::string(), "the connection is closed",
                              config_.toSafeString(), false);
    }
    return native_;
}

void ConnectionHandle::markBroken(const std::string& reason) {
    if (!broken_) {
        broken_ = true;
        logMessage("mysqlw: connection marked unusable (" + reason + ") for " +
                   config_.toSafeString());
    }
}

void ConnectionHandle::close() {
    // Statements first: a native statement must not outlive its connection.
    // The statements are left in a state where any further use throws, which
    // is a great deal better than the use-after-free the C API would give us.
    std::vector<NativeStatementOwner*> statements;
    statements.swap(statements_);
    for (std::size_t index = 0; index < statements.size(); ++index) {
        statements[index]->detachFromConnection();
    }

    if (native_ != NULL) {
        mysql_close(native_);
        native_ = NULL;
    }
    inTransaction_ = false;
}

void ConnectionHandle::registerStatement(NativeStatementOwner* statement) {
    statements_.push_back(statement);
}

void ConnectionHandle::unregisterStatement(NativeStatementOwner* statement) {
    for (std::size_t index = 0; index < statements_.size(); ++index) {
        if (statements_[index] == statement) {
            statements_.erase(statements_.begin() + static_cast<std::ptrdiff_t>(index));
            return;
        }
    }
}

void ConnectionHandle::reopen() {
    close();
    broken_ = false;
    connect();
}

void ConnectionHandle::connect() {
    ensureReady();

    native_ = mysql_init(NULL);
    if (native_ == NULL) {
        throw LibraryError("mysql_init() failed; the client library could not allocate a connection");
    }

    applyOptions();

    unsigned long flags = 0;
    if (config_.multiStatements()) { flags |= CLIENT_MULTI_STATEMENTS; }
    if (config_.reportFoundRows()) { flags |= CLIENT_FOUND_ROWS; }

    const bool useSocket = !config_.unixSocket().empty();
    const char* host = useSocket ? NULL : config_.host().c_str();
    const char* socket = useSocket ? config_.unixSocket().c_str() : NULL;
    const char* user = config_.user().empty() ? NULL : config_.user().c_str();
    const char* password = config_.password().empty() ? NULL : config_.password().c_str();
    const char* database = config_.database().empty() ? NULL : config_.database().c_str();
    const unsigned int port = useSocket ? 0 : config_.port();

    if (mysql_real_connect(native_, host, user, password, database, port, socket, flags) == NULL) {
        // Take the error before closing: mysql_close resets it.
        const unsigned int code = mysql_errno(native_);
        const std::string state = mysql_sqlstate(native_) == NULL
                                      ? std::string()
                                      : std::string(mysql_sqlstate(native_));
        const std::string message = mysql_error(native_) == NULL
                                        ? std::string()
                                        : std::string(mysql_error(native_));
        mysql_close(native_);
        native_ = NULL;
        throwNativeError(code, state.c_str(), message.c_str(),
                         "connecting to " + config_.toSafeString());
    }

    // MYSQL_OPT_RECONNECT is reset by some client versions during connect, so
    // it is set again here. Leaving it on would let the library reconnect
    // between statements of a transaction, turning a rollback into a silent
    // partial commit.
    NativeBool reconnect = config_.autoReconnect() ? 1 : 0;
    mysql_options(native_, MYSQL_OPT_RECONNECT, &reconnect);

    applySessionSettings();
}

void ConnectionHandle::applyOptions() {
    if (config_.connectTimeout().count() > 0) {
        const unsigned int seconds = static_cast<unsigned int>(config_.connectTimeout().count());
        mysql_options(native_, MYSQL_OPT_CONNECT_TIMEOUT, &seconds);
    }
    if (config_.readTimeout().count() > 0) {
        const unsigned int seconds = static_cast<unsigned int>(config_.readTimeout().count());
        mysql_options(native_, MYSQL_OPT_READ_TIMEOUT, &seconds);
    }
    if (config_.writeTimeout().count() > 0) {
        const unsigned int seconds = static_cast<unsigned int>(config_.writeTimeout().count());
        mysql_options(native_, MYSQL_OPT_WRITE_TIMEOUT, &seconds);
    }

    if (!config_.charset().empty()) {
        mysql_options(native_, MYSQL_SET_CHARSET_NAME, config_.charset().c_str());
    }

    // Without this the client silently truncates a value that does not fit the
    // buffer it was given. We would rather know, and throw.
    NativeBool reportTruncation = 1;
    mysql_options(native_, MYSQL_REPORT_DATA_TRUNCATION, &reportTruncation);

    NativeBool reconnect = config_.autoReconnect() ? 1 : 0;
    mysql_options(native_, MYSQL_OPT_RECONNECT, &reconnect);

    if (config_.compression()) {
        mysql_options(native_, MYSQL_OPT_COMPRESS, NULL);
    }

    if (config_.useTls()) {
        mysql_ssl_set(native_,
                      config_.tlsKey().empty() ? NULL : config_.tlsKey().c_str(),
                      config_.tlsCertificate().empty() ? NULL : config_.tlsCertificate().c_str(),
                      config_.tlsCertificateAuthority().empty()
                          ? NULL
                          : config_.tlsCertificateAuthority().c_str(),
                      NULL,
                      config_.tlsCipherList().empty() ? NULL : config_.tlsCipherList().c_str());

        NativeBool verify = config_.verifyServerCertificate() ? 1 : 0;
        mysql_options(native_, MYSQL_OPT_SSL_VERIFY_SERVER_CERT, &verify);
    }
}

void ConnectionHandle::applySessionSettings() {
    if (config_.sqlMode().hasValue()) {
        const std::string& mode = config_.sqlMode().value();
        requireSafeSettingValue(mode, "sql_mode");
        executeInternal("SET SESSION sql_mode = '" + mode + "'");
    }

    if (config_.timeZone().hasValue()) {
        const std::string& zone = config_.timeZone().value();
        requireSafeSettingValue(zone, "time_zone");
        executeInternal("SET SESSION time_zone = '" + zone + "'");
    }

    const std::vector<std::string>& commands = config_.initCommands();
    for (std::size_t index = 0; index < commands.size(); ++index) {
        executeInternal(commands[index]);
    }
}

void ConnectionHandle::executeInternal(const std::string& sql) {
    MYSQL* connection = native();

    if (mysql_real_query(connection, sql.c_str(), static_cast<unsigned long>(sql.size())) != 0) {
        const unsigned int code = mysql_errno(connection);
        if (isConnectionFatal(code)) { markBroken("error " + std::to_string(code)); }
        throwFromConnection(connection, "running: " + sql);
    }

    drainResults();
}

void ConnectionHandle::drainResults() {
    MYSQL* connection = native();
    for (;;) {
        MYSQL_RES* result = mysql_store_result(connection);
        if (result != NULL) {
            mysql_free_result(result);
        } else if (mysql_errno(connection) != 0) {
            throwFromConnection(connection, "reading the result of an internal statement");
        }

        const int status = mysql_next_result(connection);
        if (status > 0) {
            throwFromConnection(connection, "moving to the next result");
        }
        if (status != 0) { break; }  // -1: no more results
    }
}

uint64_t ConnectionHandle::lastInsertId() {
    return static_cast<uint64_t>(mysql_insert_id(native()));
}

bool ConnectionHandle::ping() {
    if (native_ == NULL) { return false; }
    // mysql_ping reconnects when MYSQL_OPT_RECONNECT is on, which is exactly
    // why we keep that off by default: a health check must report the truth.
    if (mysql_ping(native_) != 0) {
        markBroken("ping failed: " + std::string(mysql_error(native_)));
        return false;
    }
    return true;
}

std::string ConnectionHandle::serverVersion() {
    const char* version = mysql_get_server_info(native());
    return version == NULL ? std::string() : std::string(version);
}

unsigned long ConnectionHandle::serverVersionNumber() {
    return mysql_get_server_version(native());
}

uint64_t ConnectionHandle::connectionId() {
    return static_cast<uint64_t>(mysql_thread_id(native()));
}

bool ConnectionHandle::resetForReuse() {
    if (native_ == NULL || broken_) { return false; }

    try {
        // Unconditionally, not only when we think a transaction is open: the
        // borrower may have started one with raw SQL, and inheriting someone
        // else's open transaction is the worst thing a pool can do.
        executeInternal("ROLLBACK");
        inTransaction_ = false;
        return true;
    } catch (const Error& error) {
        markBroken(std::string("could not reset the session: ") + error.what());
        return false;
    }
}

void ConnectionHandle::acquireUse() {
    std::unique_lock<std::mutex> lock(useMutex_);
    const std::thread::id self = std::this_thread::get_id();

    if (useDepth_ == 0) {
        useOwner_ = self;
        useDepth_ = 1;
        return;
    }
    if (useOwner_ == self) {
        ++useDepth_;
        return;
    }

    throw UsageError("this connection is already in use by another thread; a "
                     "Connection is not thread-safe. Give each thread its own "
                     "connection, or share a ConnectionPool",
                     config_.toSafeString());
}

void ConnectionHandle::releaseUse() {
    std::lock_guard<std::mutex> lock(useMutex_);
    if (useDepth_ > 0) { --useDepth_; }
}

} // namespace detail
} // namespace mysqlw
