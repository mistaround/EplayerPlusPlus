#include <QtTest>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include "utils/SshConfigParser.h"

class tst_SshConfigParser : public QObject
{
    Q_OBJECT

private slots:
    void parseBasicAndWildcardPrecedence();
    void parseMultiAliasNegationAndMatchBoundary();
    void parseEqualsQuotedAndTokenExpansion();
    void parseIncludeGlobsAndCycleGuard();
    void toServerConfig_mapsFieldsAccurately();
};

void tst_SshConfigParser::parseBasicAndWildcardPrecedence()
{
    const QString text = QStringLiteral(
        "# Global defaults before Host\n"
        "Port 2222\n"
        "\n"
        "Host gpu-a\n"
        "    HostName 10.0.0.10\n"
        "    User researcher\n"
        "    IdentityFile ~/.ssh/id_gpu\n"
        "\n"
        "Host gpu-b\n"
        "    HostName 10.0.0.11\n"
        "    Port 2200\n"
        "    ProxyJump bastion\n"
        "\n"
        "Host *\n"
        "    User fallback_user\n"
        "    Port 2299\n"
        "    IdentityFile ~/.ssh/id_default\n"
    );

    const QList<SshConfigEntry> entries = SshConfigParser::parseText(text);
    QCOMPARE(entries.size(), 2);

    // First-value-wins: top-level Port 2222 precedes gpu-a and Host *
    QCOMPARE(entries[0].alias, QStringLiteral("gpu-a"));
    QCOMPARE(entries[0].hostName, QStringLiteral("10.0.0.10"));
    QCOMPARE(entries[0].user, QStringLiteral("researcher"));
    QCOMPARE(entries[0].port, 2222);
    QVERIFY(entries[0].identityFile.endsWith(QStringLiteral("/.ssh/id_gpu")));

    // gpu-b inherits User and IdentityFile from Host *, keeps top-level Port 2222 (first wins)
    QCOMPARE(entries[1].alias, QStringLiteral("gpu-b"));
    QCOMPARE(entries[1].hostName, QStringLiteral("10.0.0.11"));
    QCOMPARE(entries[1].user, QStringLiteral("fallback_user"));
    QCOMPARE(entries[1].port, 2222);
    QCOMPARE(entries[1].proxyJump, QStringLiteral("bastion"));
    QVERIFY(entries[1].identityFile.endsWith(QStringLiteral("/.ssh/id_default")));
}

void tst_SshConfigParser::parseMultiAliasNegationAndMatchBoundary()
{
    const QString text = QStringLiteral(
        "Host web1 web2\n"
        "    User deploy\n"
        "\n"
        "Match host web1\n"
        "    User ignored_match_user\n"
        "    Port 9999\n"
        "\n"
        "Host web* !web2\n"
        "    Port 2201\n"
        "\n"
        "Host *\n"
        "    Port 22\n"
    );

    const QList<SshConfigEntry> entries = SshConfigParser::parseText(text);
    QCOMPARE(entries.size(), 2);

    QCOMPARE(entries[0].alias, QStringLiteral("web1"));
    QCOMPARE(entries[0].user, QStringLiteral("deploy"));
    QCOMPARE(entries[0].port, 2201);

    // web2 is excluded by !web2 so it falls through to Host * Port 22
    QCOMPARE(entries[1].alias, QStringLiteral("web2"));
    QCOMPARE(entries[1].user, QStringLiteral("deploy"));
    QCOMPARE(entries[1].port, 22);
}

void tst_SshConfigParser::parseEqualsQuotedAndTokenExpansion()
{
    const QString text = QStringLiteral(
        "Host alpha\n"
        "    hostname = %h.internal.example\n"
        "    USER=ops\n"
        "    PORT = 2022\n"
        "    IdentityFile \"~/.ssh/my key file\"\n"
        "    ProxyJump none\n"
    );

    const QList<SshConfigEntry> entries = SshConfigParser::parseText(text);
    QCOMPARE(entries.size(), 1);
    QCOMPARE(entries[0].hostName, QStringLiteral("alpha.internal.example"));
    QCOMPARE(entries[0].user, QStringLiteral("ops"));
    QCOMPARE(entries[0].port, 2022);
    QVERIFY(entries[0].identityFile.endsWith(QStringLiteral("/.ssh/my key file")));
    QVERIFY(entries[0].proxyJump.isEmpty());
}

void tst_SshConfigParser::parseIncludeGlobsAndCycleGuard()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    QVERIFY(QDir(tempDir.path()).mkpath(QStringLiteral("conf.d")));

    auto writeFile = [&](const QString &rel, const QString &body) {
        QFile f(tempDir.filePath(rel));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write(body.toUtf8());
    };

    writeFile(QStringLiteral("config"),
              QStringLiteral("Include conf.d/*.conf\n"
                             "Host main-box\n"
                             "    HostName 10.1.1.1\n"));
    writeFile(QStringLiteral("conf.d/a.conf"),
              QStringLiteral("Include ../config\n"
                             "Host child-a\n"
                             "    HostName 10.1.1.2\n"
                             "    User alice\n"));
    writeFile(QStringLiteral("conf.d/b.conf"),
              QStringLiteral("Host child-b\n"
                             "    HostName 10.1.1.3\n"
                             "    Port 2222\n"));

    QString error;
    const QList<SshConfigEntry> entries = SshConfigParser::parseFile(
        tempDir.filePath(QStringLiteral("config")), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(entries.size(), 3);
    QCOMPARE(entries[0].alias, QStringLiteral("child-a"));
    QCOMPARE(entries[0].user, QStringLiteral("alice"));
    QCOMPARE(entries[1].alias, QStringLiteral("child-b"));
    QCOMPARE(entries[1].port, 2222);
    QCOMPARE(entries[2].alias, QStringLiteral("main-box"));
}

void tst_SshConfigParser::toServerConfig_mapsFieldsAccurately()
{
    SshConfigEntry entry;
    entry.alias = QStringLiteral("lab-gpu");
    entry.hostName = QStringLiteral("192.168.50.9");
    entry.user = QStringLiteral("ml");
    entry.port = 2222;
    entry.identityFile = QStringLiteral("/home/ml/.ssh/id_ed25519");
    entry.proxyJump = QStringLiteral("jump-host");

    const SshServerConfig cfg = SshConfigParser::toServerConfig(
        entry, QStringLiteral("/data/outputs"), QStringLiteral("/custom/ssh_config"));
    QVERIFY(cfg.isValid());
    QVERIFY(!cfg.id.isEmpty());
    QCOMPARE(cfg.name, QStringLiteral("lab-gpu"));
    QCOMPARE(cfg.configHost, QStringLiteral("lab-gpu"));
    QCOMPARE(cfg.configFilePath, QStringLiteral("/custom/ssh_config"));
    QCOMPARE(cfg.host, QStringLiteral("192.168.50.9"));
    QCOMPARE(cfg.username, QStringLiteral("ml"));
    QCOMPARE(cfg.port, 2222);
    QCOMPARE(cfg.authType, SshServerConfig::AuthType::Auto);
    QCOMPARE(cfg.initialPath, QStringLiteral("/data/outputs"));
}

QTEST_MAIN(tst_SshConfigParser)
#include "tst_SshConfigParser.moc"
