#include "mysqlw/ConnectionConfig.hpp"

#include <sstream>
#include <utility>

#include "mysqlw/Error.hpp"

namespace mysqlw {
namespace {

bool isPlainIdentifier(const std::string& text) {
    for (std::size_t index = 0; index < text.size(); ++index) {
        const char c = text[index];
        const bool allowed = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                             (c >= '0' && c <= '9') || c == '_';
        if (!allowed) { return false; }
    }
    return !text.empty();
}

} // namespace

ConnectionConfig::ConnectionConfig()
    : host_("localhost"),
      port_(3306),
      charset_("utf8mb4"),
      // Strict mode turns a value that does not fit into an error instead of a
      // quietly truncated row. NO_ENGINE_SUBSTITUTION stops the server from
      // silently giving us a different storage engine than the one asked for.
      sqlMode_(std::string("STRICT_ALL_TABLES,NO_ENGINE_SUBSTITUTION")),
      connectTimeout_(std::chrono::seconds(10)),
      readTimeout_(std::chrono::seconds(0)),
      writeTimeout_(std::chrono::seconds(0)),
      compression_(false),
      multiStatements_(false),
      reportFoundRows_(false),
      autoReconnect_(false),
      useTls_(false),
      verifyServerCertificate_(true) {}

ConnectionConfig& ConnectionConfig::host(std::string value) {
    host_ = std::move(value);
    return *this;
}

ConnectionConfig& ConnectionConfig::port(uint16_t value) {
    port_ = value;
    return *this;
}

ConnectionConfig& ConnectionConfig::unixSocket(std::string path) {
    unixSocket_ = std::move(path);
    return *this;
}

ConnectionConfig& ConnectionConfig::user(std::string value) {
    user_ = std::move(value);
    return *this;
}

ConnectionConfig& ConnectionConfig::password(std::string value) {
    password_ = std::move(value);
    return *this;
}

ConnectionConfig& ConnectionConfig::database(std::string value) {
    database_ = std::move(value);
    return *this;
}

ConnectionConfig& ConnectionConfig::charset(std::string value) {
    charset_ = std::move(value);
    return *this;
}

ConnectionConfig& ConnectionConfig::sqlMode(Nullable<std::string> value) {
    sqlMode_ = std::move(value);
    return *this;
}

ConnectionConfig& ConnectionConfig::timeZone(Nullable<std::string> value) {
    timeZone_ = std::move(value);
    return *this;
}

ConnectionConfig& ConnectionConfig::initCommands(std::vector<std::string> value) {
    initCommands_ = std::move(value);
    return *this;
}

ConnectionConfig& ConnectionConfig::addInitCommand(std::string value) {
    initCommands_.push_back(std::move(value));
    return *this;
}

ConnectionConfig& ConnectionConfig::connectTimeout(std::chrono::seconds value) {
    connectTimeout_ = value;
    return *this;
}

ConnectionConfig& ConnectionConfig::readTimeout(std::chrono::seconds value) {
    readTimeout_ = value;
    return *this;
}

ConnectionConfig& ConnectionConfig::writeTimeout(std::chrono::seconds value) {
    writeTimeout_ = value;
    return *this;
}

ConnectionConfig& ConnectionConfig::compression(bool value) {
    compression_ = value;
    return *this;
}

ConnectionConfig& ConnectionConfig::multiStatements(bool value) {
    multiStatements_ = value;
    return *this;
}

ConnectionConfig& ConnectionConfig::reportFoundRows(bool value) {
    reportFoundRows_ = value;
    return *this;
}

ConnectionConfig& ConnectionConfig::autoReconnect(bool value) {
    autoReconnect_ = value;
    return *this;
}

ConnectionConfig& ConnectionConfig::useTls(bool value) {
    useTls_ = value;
    return *this;
}

ConnectionConfig& ConnectionConfig::tlsCertificateAuthority(std::string path) {
    tlsCertificateAuthority_ = std::move(path);
    return *this;
}

ConnectionConfig& ConnectionConfig::tlsCertificate(std::string path) {
    tlsCertificate_ = std::move(path);
    return *this;
}

ConnectionConfig& ConnectionConfig::tlsKey(std::string path) {
    tlsKey_ = std::move(path);
    return *this;
}

ConnectionConfig& ConnectionConfig::tlsCipherList(std::string value) {
    tlsCipherList_ = std::move(value);
    return *this;
}

ConnectionConfig& ConnectionConfig::verifyServerCertificate(bool value) {
    verifyServerCertificate_ = value;
    return *this;
}

void ConnectionConfig::validate() const {
    if (unixSocket_.empty()) {
        if (host_.empty()) {
            throw UsageError("the configuration names neither a host nor a unix socket");
        }
        if (port_ == 0) {
            throw UsageError("the configuration uses TCP but the port is 0");
        }
    }

    if (!charset_.empty() && !isPlainIdentifier(charset_)) {
        throw UsageError("'" + charset_ + "' is not a valid character set name");
    }

    if (useTls_ && !tlsKey_.empty() && tlsCertificate_.empty()) {
        throw UsageError("a TLS key was given without a certificate");
    }
    if (useTls_ && !tlsCertificate_.empty() && tlsKey_.empty()) {
        throw UsageError("a TLS certificate was given without a key");
    }
}

std::string ConnectionConfig::toSafeString() const {
    std::ostringstream out;
    if (!user_.empty()) { out << user_ << "@"; }
    if (!unixSocket_.empty()) {
        out << "unix:" << unixSocket_;
    } else {
        out << host_ << ":" << port_;
    }
    out << "/" << (database_.empty() ? "(no database)" : database_);
    if (useTls_) { out << " (TLS)"; }
    return out.str();
}

} // namespace mysqlw
