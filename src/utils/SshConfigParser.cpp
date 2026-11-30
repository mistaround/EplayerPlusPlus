#include "SshConfigParser.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>
#include <QUuid>
#include <algorithm>

namespace
{
constexpr int kMaxIncludeDepth = 8;

struct ConfigBlock
{
    QStringList patterns;  // Empty means global/implicit (matches all, e.g. before first Host)
    bool isMatchBlock = false;
    QString sourceFile;
    QList<QPair<QString, QString>> directives;  // lowercased key -> raw value
};

QStringList splitArguments(const QString &text)
{
    QStringList result;
    QString current;
    bool inQuote = false;
    bool tokenStarted = false;

    for (int i = 0; i < text.size(); ++i) {
        const QChar ch = text.at(i);
        if (ch == QLatin1Char('"')) {
            inQuote = !inQuote;
            tokenStarted = true;
            continue;
        }
        if (!inQuote && ch.isSpace()) {
            if (tokenStarted) {
                result.append(current);
                current.clear();
                tokenStarted = false;
            }
            continue;
        }
        current.append(ch);
        tokenStarted = true;
    }

    if (tokenStarted) {
        result.append(current);
    }
    return result;
}

bool parseDirectiveLine(const QString &rawLine, QString *keyOut, QString *valueOut)
{
    const QString line = rawLine.trimmed();
    if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
        return false;
    }

    // In ssh_config(5), keyword and argument are separated by whitespace or
    // optional whitespace around a single '='.
    int idx = 0;
    while (idx < line.size() && !line.at(idx).isSpace() && line.at(idx) != QLatin1Char('=')) {
        ++idx;
    }
    if (idx == 0) {
        return false;
    }

    const QString key = line.left(idx).toLower();
    while (idx < line.size() && line.at(idx).isSpace()) {
        ++idx;
    }
    if (idx < line.size() && line.at(idx) == QLatin1Char('=')) {
        ++idx;
        while (idx < line.size() && line.at(idx).isSpace()) {
            ++idx;
        }
    }

    const QString value = line.mid(idx).trimmed();
    if (value.isEmpty()) {
        return false;
    }

    *keyOut = key;
    *valueOut = value;
    return true;
}

QString unquoteSingleValue(const QString &value)
{
    const QString trimmed = value.trimmed();
    if (trimmed.size() >= 2 &&
        trimmed.startsWith(QLatin1Char('"')) &&
        trimmed.endsWith(QLatin1Char('"'))) {
        return trimmed.mid(1, trimmed.size() - 2);
    }
    return trimmed;
}

bool isWildcardOrNegated(const QString &pattern)
{
    return pattern.isEmpty() ||
           pattern.startsWith(QLatin1Char('!')) ||
           pattern.contains(QLatin1Char('*')) ||
           pattern.contains(QLatin1Char('?'));
}

bool wildcardMatch(const QString &pattern, const QString &text)
{
    // Convert ssh_config wildcard (* and ?) to anchored regex.
    QString regexStr;
    regexStr.reserve(pattern.size() * 2 + 2);
    regexStr.append(QLatin1Char('^'));
    for (const QChar ch : pattern) {
        if (ch == QLatin1Char('*')) {
            regexStr.append(QStringLiteral(".*"));
        } else if (ch == QLatin1Char('?')) {
            regexStr.append(QLatin1Char('.'));
        } else {
            regexStr.append(QRegularExpression::escape(QString(ch)));
        }
    }
    regexStr.append(QLatin1Char('$'));

    const QRegularExpression rx(regexStr, QRegularExpression::CaseInsensitiveOption);
    return rx.match(text).hasMatch();
}

bool hostMatchesPatterns(const QString &alias, const QStringList &patterns)
{
    if (patterns.isEmpty()) {
        return true;
    }

    bool positiveMatch = false;
    for (const QString &pat : patterns) {
        if (pat.startsWith(QLatin1Char('!'))) {
            const QString negated = pat.mid(1);
            if (!negated.isEmpty() && wildcardMatch(negated, alias)) {
                return false;
            }
        } else if (wildcardMatch(pat, alias)) {
            positiveMatch = true;
        }
    }
    return positiveMatch;
}

QStringList resolveIncludePaths(const QString &patternArg, const QString &baseDir)
{
    QString expanded = SshConfigParser::expandTilde(patternArg);
    QFileInfo fi(expanded);
    if (!fi.isAbsolute()) {
        const QString root = baseDir.isEmpty()
            ? QDir(QDir::homePath()).filePath(QStringLiteral(".ssh"))
            : baseDir;
        expanded = QDir(root).filePath(expanded);
    }

    expanded = QDir::fromNativeSeparators(expanded);
    const bool hasGlob = expanded.contains(QLatin1Char('*')) || expanded.contains(QLatin1Char('?'));
    if (!hasGlob) {
        if (QFileInfo::exists(expanded) && QFileInfo(expanded).isFile()) {
            return {QFileInfo(expanded).absoluteFilePath()};
        }
        return {};
    }

    const int lastSlash = expanded.lastIndexOf(QLatin1Char('/'));
    const QString dirPath = lastSlash >= 0 ? expanded.left(lastSlash) : QStringLiteral(".");
    const QString filePattern = lastSlash >= 0 ? expanded.mid(lastSlash + 1) : expanded;

    QDir dir(dirPath);
    if (!dir.exists()) {
        return {};
    }

    const QFileInfoList entries = dir.entryInfoList(
        {filePattern},
        QDir::Files | QDir::Readable,
        QDir::Name);
    QStringList result;
    result.reserve(entries.size());
    for (const QFileInfo &entry : entries) {
        result.append(entry.absoluteFilePath());
    }
    return result;
}

QString expandHostNameTokens(const QString &hostName, const QString &alias)
{
    if (!hostName.contains(QLatin1Char('%'))) {
        return hostName;
    }

    QString out;
    out.reserve(hostName.size() + alias.size());
    for (int i = 0; i < hostName.size(); ++i) {
        if (hostName.at(i) == QLatin1Char('%') && i + 1 < hostName.size()) {
            const QChar next = hostName.at(i + 1);
            if (next == QLatin1Char('h')) {
                out.append(alias);
                ++i;
                continue;
            }
            if (next == QLatin1Char('%')) {
                out.append(QLatin1Char('%'));
                ++i;
                continue;
            }
        }
        out.append(hostName.at(i));
    }
    return out;
}

void parseContentIntoBlocks(const QString &content,
                            const QString &baseDir,
                            const QString &sourceFile,
                            QList<ConfigBlock> &blocks,
                            QList<QPair<QString, QString>> &discoveredAliases,
                            QSet<QString> &seenAliasesLower,
                            QSet<QString> &visitedFiles,
                            int depth)
{
    if (depth > kMaxIncludeDepth) {
        return;
    }

    ConfigBlock currentBlock;
    currentBlock.sourceFile = sourceFile;

    auto flushCurrentBlock = [&]() {
        if (!currentBlock.isMatchBlock && !currentBlock.directives.isEmpty()) {
            blocks.append(currentBlock);
        }
        currentBlock.directives.clear();
    };

    QString mutableContent = content;
    QTextStream stream(&mutableContent, QIODevice::ReadOnly);
    while (!stream.atEnd()) {
        const QString line = stream.readLine();
        QString key;
        QString value;
        if (!parseDirectiveLine(line, &key, &value)) {
            continue;
        }

        if (key == QStringLiteral("host")) {
            flushCurrentBlock();
            currentBlock = ConfigBlock();
            currentBlock.sourceFile = sourceFile;
            currentBlock.patterns = splitArguments(value);
            currentBlock.isMatchBlock = false;

            for (const QString &pat : std::as_const(currentBlock.patterns)) {
                if (isWildcardOrNegated(pat)) {
                    continue;
                }
                const QString lowered = pat.toLower();
                if (!seenAliasesLower.contains(lowered)) {
                    seenAliasesLower.insert(lowered);
                    discoveredAliases.append({pat, sourceFile});
                }
            }
            continue;
        }

        if (key == QStringLiteral("match")) {
            flushCurrentBlock();
            currentBlock = ConfigBlock();
            currentBlock.sourceFile = sourceFile;
            currentBlock.isMatchBlock = true;
            continue;
        }

        if (key == QStringLiteral("include")) {
            // Note: In ssh_config(5), Include inside a Host/Match block is conditional,
            // while top-level Include is unconditional. Here we preserve block ordering
            // by flushing the current block and parsing included files inline.
            if (currentBlock.isMatchBlock) {
                continue;
            }
            const QStringList savedPatterns = currentBlock.patterns;
            flushCurrentBlock();

            const QStringList includeArgs = splitArguments(value);
            for (const QString &arg : includeArgs) {
                const QStringList paths = resolveIncludePaths(arg, baseDir);
                for (const QString &incPath : paths) {
                    const QString canonical = QFileInfo(incPath).canonicalFilePath();
                    const QString visitKey = canonical.isEmpty() ? incPath : canonical;
                    if (visitedFiles.contains(visitKey)) {
                        continue;
                    }
                    QFile incFile(incPath);
                    if (!incFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
                        continue;
                    }
                    visitedFiles.insert(visitKey);
                    const QString incContent = QString::fromUtf8(incFile.readAll());
                    parseContentIntoBlocks(incContent,
                                           QFileInfo(incPath).absolutePath(),
                                           incPath,
                                           blocks,
                                           discoveredAliases,
                                           seenAliasesLower,
                                           visitedFiles,
                                           depth + 1);
                    visitedFiles.remove(visitKey);
                }
            }

            currentBlock = ConfigBlock();
            currentBlock.sourceFile = sourceFile;
            currentBlock.patterns = savedPatterns;
            continue;
        }

        if (!currentBlock.isMatchBlock) {
            currentBlock.directives.append({key, value});
        }
    }

    flushCurrentBlock();
}

QList<SshConfigEntry> resolveEntries(const QList<ConfigBlock> &blocks,
                                     const QList<QPair<QString, QString>> &discoveredAliases)
{
    QList<SshConfigEntry> entries;
    entries.reserve(discoveredAliases.size());

    for (const auto &aliasPair : discoveredAliases) {
        SshConfigEntry entry;
        entry.alias = aliasPair.first;
        entry.sourceFile = aliasPair.second;

        bool hasHostName = false;
        bool hasUser = false;
        bool hasPort = false;
        bool hasIdentityFile = false;
        bool hasProxyJump = false;
        bool hasProxyCommand = false;

        for (const ConfigBlock &block : blocks) {
            if (block.isMatchBlock || !hostMatchesPatterns(entry.alias, block.patterns)) {
                continue;
            }
            for (const auto &directive : block.directives) {
                const QString &key = directive.first;
                const QString val = unquoteSingleValue(directive.second);
                if (key == QStringLiteral("hostname") && !hasHostName) {
                    entry.hostName = expandHostNameTokens(val, entry.alias);
                    hasHostName = true;
                } else if (key == QStringLiteral("user") && !hasUser) {
                    entry.user = val;
                    hasUser = true;
                } else if (key == QStringLiteral("port") && !hasPort) {
                    bool ok = false;
                    const int p = val.toInt(&ok);
                    if (ok && p >= 1 && p <= 65535) {
                        entry.port = p;
                        hasPort = true;
                    }
                } else if (key == QStringLiteral("identityfile") && !hasIdentityFile) {
                    const QString expanded = SshConfigParser::expandTilde(val);
                    if (!expanded.isEmpty()) {
                        entry.identityFile = expanded;
                        hasIdentityFile = true;
                    }
                } else if (key == QStringLiteral("proxyjump") && !hasProxyJump) {
                    if (val.compare(QStringLiteral("none"), Qt::CaseInsensitive) != 0) {
                        entry.proxyJump = val;
                    }
                    hasProxyJump = true;
                } else if (key == QStringLiteral("proxycommand") && !hasProxyCommand) {
                    if (val.compare(QStringLiteral("none"), Qt::CaseInsensitive) != 0) {
                        entry.proxyCommand = val;
                    }
                    hasProxyCommand = true;
                }
            }
        }

        if (entry.hostName.isEmpty()) {
            entry.hostName = entry.alias;
        }
        entries.append(entry);
    }

    return entries;
}
} // namespace

QString SshConfigParser::defaultConfigPath()
{
    return QDir::cleanPath(QDir(QDir::homePath()).filePath(QStringLiteral(".ssh/config")));
}

QString SshConfigParser::expandTilde(const QString &path)
{
    const QString trimmed = path.trimmed();
    if (trimmed == QStringLiteral("~")) {
        return QDir::homePath();
    }
    if (trimmed.startsWith(QStringLiteral("~/")) || trimmed.startsWith(QStringLiteral("~\\"))) {
        return QDir::cleanPath(QDir::homePath() + QLatin1Char('/') + trimmed.mid(2));
    }
    return trimmed;
}

QList<SshConfigEntry> SshConfigParser::parseFile(const QString &filePath, QString *error)
{
    const QString expanded = expandTilde(filePath);
    QFile file(expanded);
    if (!file.exists()) {
        if (error) {
            *error = QObject::tr("SSH 配置文件不存在：%1").arg(QDir::toNativeSeparators(expanded));
        }
        return {};
    }
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error) {
            *error = QObject::tr("无法读取 SSH 配置文件：%1（%2）")
                         .arg(QDir::toNativeSeparators(expanded), file.errorString());
        }
        return {};
    }

    const QString content = QString::fromUtf8(file.readAll());
    const QFileInfo fi(expanded);
    QList<ConfigBlock> blocks;
    QList<QPair<QString, QString>> aliases;
    QSet<QString> seenAliases;
    QSet<QString> visitedFiles;
    const QString canonical = fi.canonicalFilePath();
    visitedFiles.insert(canonical.isEmpty() ? fi.absoluteFilePath() : canonical);

    parseContentIntoBlocks(content,
                           fi.absolutePath(),
                           fi.absoluteFilePath(),
                           blocks,
                           aliases,
                           seenAliases,
                           visitedFiles,
                           0);
    return resolveEntries(blocks, aliases);
}

QList<SshConfigEntry> SshConfigParser::parseText(const QString &content,
                                                 const QString &baseDir,
                                                 const QString &sourceFile,
                                                 QString *error)
{
    if (error) {
        error->clear();
    }
    QList<ConfigBlock> blocks;
    QList<QPair<QString, QString>> aliases;
    QSet<QString> seenAliases;
    QSet<QString> visitedFiles;
    parseContentIntoBlocks(content,
                           baseDir,
                           sourceFile,
                           blocks,
                           aliases,
                           seenAliases,
                           visitedFiles,
                           0);
    return resolveEntries(blocks, aliases);
}

SshServerConfig SshConfigParser::toServerConfig(const SshConfigEntry &entry,
                                                const QString &initialPath,
                                                const QString &configFilePath)
{
    SshServerConfig config;
    config.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    config.name = entry.alias;
    config.configHost = entry.alias;

    const QString cleanedConfig = configFilePath.trimmed().isEmpty()
        ? QString()
        : QDir::cleanPath(expandTilde(configFilePath));
    if (!cleanedConfig.isEmpty() && cleanedConfig != defaultConfigPath()) {
        config.configFilePath = cleanedConfig;
    }

    config.host = entry.hostName.isEmpty() ? entry.alias : entry.hostName;
    config.port = std::clamp(entry.port, 1, 65535);
    config.username = entry.user;
    config.identityFile = entry.identityFile;
    config.proxyJump = entry.proxyJump;
    // Keep AuthType::Auto so OpenSSH applies ssh_config, ssh-agent, ProxyCommand, etc.
    config.authType = SshServerConfig::AuthType::Auto;
    config.initialPath = initialPath.trimmed().isEmpty()
        ? QStringLiteral("~")
        : SshPath::normalizeRemotePath(initialPath);
    return config;
}
