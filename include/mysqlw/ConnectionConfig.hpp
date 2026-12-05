// mysqlw/ConnectionConfig.hpp - everything needed to open a connection.
//
// The defaults are chosen for correctness rather than for compatibility with
// however the server happens to be configured:
//
//   * utf8mb4, so that four byte characters are not silently mangled;
//   * a strict sql_mode, so that a too-long string or an out of range number
//     is an error instead of a quietly truncated row;
//   * auto-reconnect OFF, because a reconnect in the middle of a transaction
//     turns a rollback into lost writes without telling anybody.
//
// Each of those can be changed, but you have to say so.
#ifndef MYSQLW_CONNECTIONCONFIG_HPP
#define MYSQLW_CONNECTIONCONFIG_HPP

#include <stdint.h>

#include <chrono>
#include <string>
#include <vector>

#include "mysqlw/Nullable.hpp"

namespace mysqlw {

/// Connection parameters. The setters return *this so that a configuration can
/// be built in one expression.
class ConnectionConfig {
public:
    ConnectionConfig();

    // -- Where to connect ---------------------------------------------------

    /// TCP host name or address. Ignored when a unix socket path is set.
    ConnectionConfig& host(std::string value);
    const std::string& host() const { return host_; }

    /// TCP port. Default 3306.
    ConnectionConfig& port(uint16_t value);
    uint16_t port() const { return port_; }

    /// Connect through a unix socket instead of TCP. Takes precedence over the
    /// host and port when set.
    ConnectionConfig& unixSocket(std::string path);
    const std::string& unixSocket() const { return unixSocket_; }

    // -- Who connects -------------------------------------------------------

    ConnectionConfig& user(std::string value);
    const std::string& user() const { return user_; }

    ConnectionConfig& password(std::string value);
    const std::string& password() const { return password_; }

    /// The default database. May be left empty.
    ConnectionConfig& database(std::string value);
    const std::string& database() const { return database_; }

    // -- Session settings ---------------------------------------------------

    /// Connection character set. Default "utf8mb4".
    ConnectionConfig& charset(std::string value);
    const std::string& charset() const { return charset_; }

    /// The sql_mode to set on connect. Defaults to
    /// "STRICT_ALL_TABLES,NO_ENGINE_SUBSTITUTION", which turns silent
    /// truncation and out of range values into errors. Set it to an empty
    /// Nullable to leave the server's own sql_mode alone.
    ConnectionConfig& sqlMode(Nullable<std::string> value);
    const Nullable<std::string>& sqlMode() const { return sqlMode_; }

    /// The session time zone, for example "+00:00". Empty by default, meaning
    /// the server's own. Worth setting explicitly when TIMESTAMP columns are
    /// read by processes in different time zones.
    ConnectionConfig& timeZone(Nullable<std::string> value);
    const Nullable<std::string>& timeZone() const { return timeZone_; }

    /// Statements run once, in order, immediately after connecting and after
    /// the settings above have been applied.
    ConnectionConfig& initCommands(std::vector<std::string> value);
    ConnectionConfig& addInitCommand(std::string value);
    const std::vector<std::string>& initCommands() const { return initCommands_; }

    // -- Timeouts -----------------------------------------------------------
    // Zero means "do not set it", leaving the client library's own default.

    ConnectionConfig& connectTimeout(std::chrono::seconds value);
    std::chrono::seconds connectTimeout() const { return connectTimeout_; }

    ConnectionConfig& readTimeout(std::chrono::seconds value);
    std::chrono::seconds readTimeout() const { return readTimeout_; }

    ConnectionConfig& writeTimeout(std::chrono::seconds value);
    std::chrono::seconds writeTimeout() const { return writeTimeout_; }

    // -- Protocol options ---------------------------------------------------

    /// Compress the wire protocol. Off by default.
    ConnectionConfig& compression(bool value);
    bool compression() const { return compression_; }

    /// Allow several statements in one call, separated by ';'. Off by default:
    /// it is rarely needed and it widens the blast radius of any mistake.
    ConnectionConfig& multiStatements(bool value);
    bool multiStatements() const { return multiStatements_; }

    /// Make affected-row counts report matched rows rather than changed rows
    /// (the C client's CLIENT_FOUND_ROWS). Off by default.
    ConnectionConfig& reportFoundRows(bool value);
    bool reportFoundRows() const { return reportFoundRows_; }

    /// Let the client library reconnect by itself after the connection drops.
    /// Off by default and strongly discouraged: a transparent reconnect loses
    /// any open transaction, temporary tables, session variables and locks,
    /// and the caller is not told. The pool reconnects explicitly instead.
    ConnectionConfig& autoReconnect(bool value);
    bool autoReconnect() const { return autoReconnect_; }

    // -- TLS ----------------------------------------------------------------

    /// Use TLS. The paths below are all optional; an empty path is not passed
    /// to the client library.
    ConnectionConfig& useTls(bool value);
    bool useTls() const { return useTls_; }

    ConnectionConfig& tlsCertificateAuthority(std::string path);
    const std::string& tlsCertificateAuthority() const { return tlsCertificateAuthority_; }

    ConnectionConfig& tlsCertificate(std::string path);
    const std::string& tlsCertificate() const { return tlsCertificate_; }

    ConnectionConfig& tlsKey(std::string path);
    const std::string& tlsKey() const { return tlsKey_; }

    ConnectionConfig& tlsCipherList(std::string value);
    const std::string& tlsCipherList() const { return tlsCipherList_; }

    /// Verify that the server's certificate matches the host we asked for.
    /// On by default when TLS is used, because TLS without it buys little.
    ConnectionConfig& verifyServerCertificate(bool value);
    bool verifyServerCertificate() const { return verifyServerCertificate_; }

    // -- Checking and logging -----------------------------------------------

    /// Throws UsageError when the configuration cannot describe a connection,
    /// for instance when both the host and the socket path are empty.
    /// Connection's constructor calls this for you.
    void validate() const;

    /// A description for logs and error messages. Never contains the password.
    std::string toSafeString() const;

private:
    std::string host_;
    uint16_t port_;
    std::string unixSocket_;
    std::string user_;
    std::string password_;
    std::string database_;
    std::string charset_;
    Nullable<std::string> sqlMode_;
    Nullable<std::string> timeZone_;
    std::vector<std::string> initCommands_;
    std::chrono::seconds connectTimeout_;
    std::chrono::seconds readTimeout_;
    std::chrono::seconds writeTimeout_;
    bool compression_;
    bool multiStatements_;
    bool reportFoundRows_;
    bool autoReconnect_;
    bool useTls_;
    std::string tlsCertificateAuthority_;
    std::string tlsCertificate_;
    std::string tlsKey_;
    std::string tlsCipherList_;
    bool verifyServerCertificate_;
};

} // namespace mysqlw

#endif // MYSQLW_CONNECTIONCONFIG_HPP
