#ifndef SSHTYPES_H
#define SSHTYPES_H

#include <QDateTime>
#include <QJsonObject>
#include <QMetaType>
#include <QString>

/**
 * @brief Configuration for a remote SSH/SFTP server.
 */
struct SshServerConfig
{
    enum class AuthType {
        Auto = 0,       ///< Use ~/.ssh/config, ssh-agent, and default OpenSSH keys
        KeyFile = 1,    ///< Use an explicit private key file (+ optional passphrase)
        Password = 2    ///< Authenticate with a password via SSH_ASKPASS
    };

    QString id;
    QString name;
    QString configHost;      ///< Optional Host alias imported from ssh config
    QString configFilePath;  ///< Optional custom ssh config file path (empty = default)
    QString host;
    int port = 22;
    QString username;
    AuthType authType = AuthType::Auto;
    QString identityFile;
    QString password;        ///< Password or key passphrase (persisted only if rememberPassword)
    bool rememberPassword = false;
    QString proxyJump;
    QString initialPath = QStringLiteral("~");

    bool isValid() const;
    QString effectiveDisplayName() const;
    QString targetSummary() const;
    QString normalizedInitialPath() const;

    QJsonObject toJson(bool includeSecret = true) const;
    static SshServerConfig fromJson(const QJsonObject &object);

    bool operator==(const SshServerConfig &other) const;
    bool operator!=(const SshServerConfig &other) const { return !(*this == other); }
};

Q_DECLARE_METATYPE(SshServerConfig)

/**
 * @brief Metadata for a single remote filesystem entry returned via SFTP.
 */
struct SftpEntry
{
    QString name;
    QString fullRemotePath;
    bool isDir = false;
    bool isFile = false;
    bool isSymlink = false;
    quint64 size = 0;
    QDateTime modifiedUtc;
};

/**
 * @brief Utilities for virtual SSH paths of the form `ssh://<serverId>/<remotePath>`.
 *
 * Local paths pass through untouched where appropriate, while SSH paths preserve
 * POSIX semantics and never let QDir::cleanPath collapse the `ssh://` scheme.
 */
namespace SshPath
{

struct Parsed
{
    QString serverId;
    QString remotePath;
    bool valid = false;
};

bool isSshPath(const QString &path);
Parsed parse(const QString &path);
QString normalizeRemotePath(const QString &remotePath);
QString make(const QString &serverId, const QString &remotePath);
QString normalize(const QString &path);

QString serverId(const QString &path);
QString remotePath(const QString &path);
QString fileName(const QString &path);
QString parentPath(const QString &path);
QString join(const QString &dirPath, const QString &childName);
QString relativePath(const QString &folderPath, const QString &filePath);

/**
 * @brief Friendly short display name for a folder or file path (SSH or local).
 */
QString displayName(const QString &path, const QString &serverName = QString());

/**
 * @brief Human-readable location string (e.g. `gpu-box:/data/images` for SSH).
 */
QString displayLocation(const QString &path, const QString &serverName = QString());

} // namespace SshPath

#endif // SSHTYPES_H
