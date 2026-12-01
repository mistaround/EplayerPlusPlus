#ifndef SSHCONFIGPARSER_H
#define SSHCONFIGPARSER_H

#include "utils/SshTypes.h"

#include <QList>
#include <QString>
#include <QStringList>

/**
 * @brief A single concrete host entry resolved from an OpenSSH config file.
 */
struct SshConfigEntry
{
    QString alias;          ///< Concrete Host pattern (e.g., "prod-gpu")
    QString hostName;       ///< Resolved HostName (falls back to alias if omitted)
    QString user;
    int port = 22;
    QString identityFile;   ///< First configured IdentityFile (tilde-expanded)
    QString proxyJump;
    QString proxyCommand;
    QString sourceFile;     ///< Config file where this alias was declared
};

/**
 * @brief Parser for OpenSSH client configuration files (~/.ssh/config).
 *
 * Implements ssh_config(5) section scoping, wildcard/negated Host patterns,
 * first-value-wins resolution, Include globs (with cycle protection), and
 * quoted/equals-delimited directives.
 */
class SshConfigParser
{
public:
    static QString defaultConfigPath();

    static QList<SshConfigEntry> parseFile(const QString &filePath,
                                           QString *error = nullptr);

    static QList<SshConfigEntry> parseText(const QString &content,
                                           const QString &baseDir = QString(),
                                           const QString &sourceFile = QString(),
                                           QString *error = nullptr);

    static SshServerConfig toServerConfig(const SshConfigEntry &entry,
                                          const QString &initialPath = QStringLiteral("~"),
                                          const QString &configFilePath = QString());

    static QString expandTilde(const QString &path);
};

#endif // SSHCONFIGPARSER_H
