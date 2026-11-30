#include "SshTypes.h"

#include <QDir>
#include <QFileInfo>
#include <QStringList>
#include <QUuid>
#include <algorithm>

namespace
{
const QString kSshScheme = QStringLiteral("ssh://");

bool isSafeToken(const QString &value)
{
    if (value.isEmpty() || value.startsWith(QLatin1Char('-'))) {
        return false;
    }
    for (const QChar ch : value) {
        if (ch.isSpace() || ch.unicode() < 0x20 || ch.unicode() == 0x7F) {
            return false;
        }
    }
    return true;
}

QString authTypeToString(SshServerConfig::AuthType type)
{
    switch (type) {
    case SshServerConfig::AuthType::Auto:
        return QStringLiteral("auto");
    case SshServerConfig::AuthType::KeyFile:
        return QStringLiteral("keyfile");
    case SshServerConfig::AuthType::Password:
        return QStringLiteral("password");
    }
    return QStringLiteral("auto");
}

SshServerConfig::AuthType authTypeFromString(const QString &value)
{
    const QString lowered = value.trimmed().toLower();
    if (lowered == QStringLiteral("keyfile") || lowered == QStringLiteral("key")) {
        return SshServerConfig::AuthType::KeyFile;
    }
    if (lowered == QStringLiteral("password")) {
        return SshServerConfig::AuthType::Password;
    }
    return SshServerConfig::AuthType::Auto;
}
} // namespace

bool SshServerConfig::isValid() const
{
    const QString trimmedHost = host.trimmed();
    const QString trimmedConfigHost = configHost.trimmed();
    if (trimmedHost.isEmpty() && trimmedConfigHost.isEmpty()) {
        return false;
    }
    if (!trimmedHost.isEmpty() && !isSafeToken(trimmedHost)) {
        return false;
    }
    if (!trimmedConfigHost.isEmpty() && !isSafeToken(trimmedConfigHost)) {
        return false;
    }
    if (!username.trimmed().isEmpty() && !isSafeToken(username.trimmed())) {
        return false;
    }
    if (!proxyJump.trimmed().isEmpty() && !isSafeToken(proxyJump.trimmed())) {
        return false;
    }
    if (port < 1 || port > 65535) {
        return false;
    }
    if (authType == AuthType::KeyFile && identityFile.trimmed().isEmpty()) {
        return false;
    }
    return true;
}

QString SshServerConfig::effectiveDisplayName() const
{
    const QString trimmedName = name.trimmed();
    if (!trimmedName.isEmpty()) {
        return trimmedName;
    }
    const QString trimmedConfigHost = configHost.trimmed();
    if (!trimmedConfigHost.isEmpty()) {
        return trimmedConfigHost;
    }
    const QString trimmedHost = host.trimmed();
    const QString trimmedUser = username.trimmed();
    if (!trimmedUser.isEmpty() && !trimmedHost.isEmpty()) {
        return QStringLiteral("%1@%2").arg(trimmedUser, trimmedHost);
    }
    return trimmedHost;
}

QString SshServerConfig::targetSummary() const
{
    const QString targetHost = !host.trimmed().isEmpty()
        ? host.trimmed()
        : configHost.trimmed();
    if (targetHost.isEmpty()) {
        return QString();
    }

    QString result = username.trimmed().isEmpty()
        ? targetHost
        : QStringLiteral("%1@%2").arg(username.trimmed(), targetHost);
    if (port > 0 && port != 22) {
        result += QStringLiteral(":%1").arg(port);
    }
    return result;
}

QString SshServerConfig::normalizedInitialPath() const
{
    const QString trimmed = initialPath.trimmed();
    if (trimmed.isEmpty()) {
        return QStringLiteral("~");
    }
    return SshPath::normalizeRemotePath(trimmed);
}

QJsonObject SshServerConfig::toJson(bool includeSecret) const
{
    QJsonObject object;
    object.insert(QStringLiteral("id"), id.trimmed());
    object.insert(QStringLiteral("name"), name.trimmed());
    object.insert(QStringLiteral("configHost"), configHost.trimmed());
    object.insert(QStringLiteral("configFilePath"), configFilePath.trimmed());
    object.insert(QStringLiteral("host"), host.trimmed());
    object.insert(QStringLiteral("port"), std::clamp(port, 1, 65535));
    object.insert(QStringLiteral("username"), username.trimmed());
    object.insert(QStringLiteral("authType"), authTypeToString(authType));
    object.insert(QStringLiteral("identityFile"), identityFile.trimmed());
    object.insert(QStringLiteral("rememberPassword"), rememberPassword);
    object.insert(QStringLiteral("password"),
                  (includeSecret && rememberPassword) ? password : QString());
    object.insert(QStringLiteral("proxyJump"), proxyJump.trimmed());
    object.insert(QStringLiteral("initialPath"), normalizedInitialPath());
    return object;
}

SshServerConfig SshServerConfig::fromJson(const QJsonObject &object)
{
    SshServerConfig config;
    config.id = object.value(QStringLiteral("id")).toString().trimmed();
    if (config.id.isEmpty()) {
        config.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    config.name = object.value(QStringLiteral("name")).toString().trimmed();
    config.configHost = object.value(QStringLiteral("configHost")).toString().trimmed();
    config.configFilePath = object.value(QStringLiteral("configFilePath")).toString().trimmed();
    config.host = object.value(QStringLiteral("host")).toString().trimmed();
    config.port = std::clamp(object.value(QStringLiteral("port")).toInt(22), 1, 65535);
    config.username = object.value(QStringLiteral("username")).toString().trimmed();
    config.authType = authTypeFromString(object.value(QStringLiteral("authType")).toString());
    config.identityFile = object.value(QStringLiteral("identityFile")).toString().trimmed();
    config.rememberPassword = object.value(QStringLiteral("rememberPassword")).toBool(false);
    config.password = config.rememberPassword
        ? object.value(QStringLiteral("password")).toString()
        : QString();
    config.proxyJump = object.value(QStringLiteral("proxyJump")).toString().trimmed();
    const QString initial = object.value(QStringLiteral("initialPath")).toString().trimmed();
    config.initialPath = initial.isEmpty()
        ? QStringLiteral("~")
        : SshPath::normalizeRemotePath(initial);
    if (config.name.isEmpty()) {
        config.name = config.effectiveDisplayName();
    }
    return config;
}

bool SshServerConfig::operator==(const SshServerConfig &other) const
{
    return id == other.id &&
           name == other.name &&
           configHost == other.configHost &&
           configFilePath == other.configFilePath &&
           host == other.host &&
           port == other.port &&
           username == other.username &&
           authType == other.authType &&
           identityFile == other.identityFile &&
           password == other.password &&
           rememberPassword == other.rememberPassword &&
           proxyJump == other.proxyJump &&
           initialPath == other.initialPath;
}

namespace SshPath
{

bool isSshPath(const QString &path)
{
    return path.trimmed().startsWith(kSshScheme);
}

QString normalizeRemotePath(const QString &remotePath)
{
    QString p = remotePath.trimmed();
    p.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (p.isEmpty()) {
        return QStringLiteral("/");
    }

    const bool tildePrefix = (p == QStringLiteral("~") || p.startsWith(QStringLiteral("~/")));
    QString remainder = tildePrefix ? p.mid(1) : p;
    const QStringList rawParts = remainder.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QStringList cleanParts;
    cleanParts.reserve(rawParts.size());
    for (const QString &part : rawParts) {
        if (part == QStringLiteral(".")) {
            continue;
        }
        if (part == QStringLiteral("..")) {
            if (!cleanParts.isEmpty()) {
                cleanParts.removeLast();
            }
            continue;
        }
        cleanParts.append(part);
    }

    if (tildePrefix) {
        return cleanParts.isEmpty()
            ? QStringLiteral("~")
            : QStringLiteral("~/") + cleanParts.join(QLatin1Char('/'));
    }

    return cleanParts.isEmpty()
        ? QStringLiteral("/")
        : QLatin1Char('/') + cleanParts.join(QLatin1Char('/'));
}

Parsed parse(const QString &path)
{
    Parsed parsed;
    const QString trimmed = path.trimmed();
    if (!trimmed.startsWith(kSshScheme)) {
        return parsed;
    }

    const QString rest = trimmed.mid(kSshScheme.size());
    const int slashIdx = rest.indexOf(QLatin1Char('/'));
    if (slashIdx < 0) {
        if (rest.isEmpty()) {
            return parsed;
        }
        parsed.serverId = rest;
        parsed.remotePath = QStringLiteral("/");
        parsed.valid = true;
        return parsed;
    }

    parsed.serverId = rest.left(slashIdx);
    if (parsed.serverId.isEmpty()) {
        return parsed;
    }

    QString rawRemote = rest.mid(slashIdx);
    // Preserve ssh://<id>/~ and ssh://<id>/~/...
    if (rawRemote == QStringLiteral("/~") || rawRemote.startsWith(QStringLiteral("/~/"))) {
        rawRemote.remove(0, 1);
    }
    parsed.remotePath = normalizeRemotePath(rawRemote);
    parsed.valid = true;
    return parsed;
}

QString make(const QString &serverId, const QString &remotePath)
{
    const QString cleanId = serverId.trimmed();
    if (cleanId.isEmpty()) {
        return QString();
    }

    const QString cleanRemote = normalizeRemotePath(remotePath);
    if (cleanRemote.startsWith(QLatin1Char('/'))) {
        return kSshScheme + cleanId + cleanRemote;
    }
    return kSshScheme + cleanId + QLatin1Char('/') + cleanRemote;
}

QString normalize(const QString &path)
{
    if (isSshPath(path)) {
        const Parsed parsed = parse(path);
        return parsed.valid ? make(parsed.serverId, parsed.remotePath) : QString();
    }

    const QString trimmed = QDir::fromNativeSeparators(path.trimmed());
    if (trimmed.isEmpty()) {
        return QString();
    }
    if (QDir::isAbsolutePath(trimmed)) {
        return QDir::cleanPath(trimmed);
    }
    return QDir::cleanPath(QDir::current().absoluteFilePath(trimmed));
}

QString serverId(const QString &path)
{
    return parse(path).serverId;
}

QString remotePath(const QString &path)
{
    return parse(path).remotePath;
}

QString fileName(const QString &path)
{
    if (isSshPath(path)) {
        const Parsed parsed = parse(path);
        if (!parsed.valid) {
            return QString();
        }
        if (parsed.remotePath == QStringLiteral("/") || parsed.remotePath == QStringLiteral("~")) {
            return parsed.remotePath;
        }
        const int lastSlash = parsed.remotePath.lastIndexOf(QLatin1Char('/'));
        return lastSlash >= 0 ? parsed.remotePath.mid(lastSlash + 1) : parsed.remotePath;
    }

    const QString name = QFileInfo(path).fileName();
    return name.isEmpty() ? QDir(path).dirName() : name;
}

QString parentPath(const QString &path)
{
    if (isSshPath(path)) {
        const Parsed parsed = parse(path);
        if (!parsed.valid) {
            return QString();
        }
        if (parsed.remotePath == QStringLiteral("/") || parsed.remotePath == QStringLiteral("~")) {
            return make(parsed.serverId, parsed.remotePath);
        }
        const int lastSlash = parsed.remotePath.lastIndexOf(QLatin1Char('/'));
        if (lastSlash <= 0) {
            return make(parsed.serverId, QStringLiteral("/"));
        }
        return make(parsed.serverId, parsed.remotePath.left(lastSlash));
    }

    return QFileInfo(path).absolutePath();
}

QString join(const QString &dirPath, const QString &childName)
{
    const QString cleanChild = QDir::fromNativeSeparators(childName.trimmed());
    if (isSshPath(dirPath)) {
        const Parsed parsed = parse(dirPath);
        if (!parsed.valid) {
            return QString();
        }
        if (cleanChild.isEmpty()) {
            return make(parsed.serverId, parsed.remotePath);
        }
        QString combined = parsed.remotePath;
        if (!combined.endsWith(QLatin1Char('/'))) {
            combined += QLatin1Char('/');
        }
        combined += cleanChild;
        return make(parsed.serverId, combined);
    }

    return QDir(dirPath).filePath(cleanChild);
}

QString relativePath(const QString &folderPath, const QString &filePath)
{
    if (isSshPath(folderPath) && isSshPath(filePath)) {
        const Parsed folder = parse(folderPath);
        const Parsed file = parse(filePath);
        if (!folder.valid || !file.valid || folder.serverId != file.serverId) {
            return normalize(filePath);
        }
        QString prefix = folder.remotePath;
        if (!prefix.endsWith(QLatin1Char('/'))) {
            prefix += QLatin1Char('/');
        }
        if (file.remotePath.startsWith(prefix)) {
            return file.remotePath.mid(prefix.size());
        }
        if (file.remotePath == folder.remotePath) {
            return QString();
        }
        return normalize(filePath);
    }

    const QDir folderDir(folderPath);
    QString relative = QDir::fromNativeSeparators(
        QDir::cleanPath(folderDir.relativeFilePath(filePath)));
    if (relative == QStringLiteral("..") || relative.startsWith(QStringLiteral("../"))) {
        relative = QDir::fromNativeSeparators(filePath);
    }
    return relative;
}

QString displayName(const QString &path, const QString &serverName)
{
    if (isSshPath(path)) {
        const Parsed parsed = parse(path);
        if (!parsed.valid) {
            return path;
        }
        if (parsed.remotePath == QStringLiteral("/") || parsed.remotePath == QStringLiteral("~")) {
            if (!serverName.trimmed().isEmpty()) {
                return QStringLiteral("%1 (%2)").arg(serverName.trimmed(), parsed.remotePath);
            }
            return parsed.remotePath;
        }
        const int lastSlash = parsed.remotePath.lastIndexOf(QLatin1Char('/'));
        return lastSlash >= 0 ? parsed.remotePath.mid(lastSlash + 1) : parsed.remotePath;
    }

    const QString name = QDir(path).dirName();
    return name.isEmpty() ? path : name;
}

QString displayLocation(const QString &path, const QString &serverName)
{
    if (isSshPath(path)) {
        const Parsed parsed = parse(path);
        if (!parsed.valid) {
            return path;
        }
        const QString prefix = serverName.trimmed().isEmpty()
            ? parsed.serverId
            : serverName.trimmed();
        return QStringLiteral("%1:%2").arg(prefix, parsed.remotePath);
    }

    return QDir::toNativeSeparators(path);
}

} // namespace SshPath
