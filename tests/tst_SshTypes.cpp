#include <QtTest>

#include "utils/SshTypes.h"

class tst_SshTypes : public QObject
{
    Q_OBJECT

private slots:
    void serverConfig_validation();
    void serverConfig_jsonRoundTrip_respectsRememberPassword();
    void sshPath_parseMakeNormalize();
    void sshPath_fileNameParentJoinRelative();
    void sshPath_displayHelpers();
};

void tst_SshTypes::serverConfig_validation()
{
    SshServerConfig cfg;
    QVERIFY(!cfg.isValid());

    cfg.host = QStringLiteral("192.168.1.50");
    cfg.port = 22;
    QVERIFY(cfg.isValid());

    // Reject option-injection style leading '-' tokens
    cfg.host = QStringLiteral("-oProxyCommand=evil");
    QVERIFY(!cfg.isValid());

    cfg.host = QStringLiteral("gpu.example.com");
    cfg.username = QStringLiteral("-baduser");
    QVERIFY(!cfg.isValid());

    cfg.username = QStringLiteral("alice");
    cfg.port = 0;
    QVERIFY(!cfg.isValid());
    cfg.port = 65536;
    QVERIFY(!cfg.isValid());
    cfg.port = 2222;
    QVERIFY(cfg.isValid());

    // KeyFile auth requires an identityFile
    cfg.authType = SshServerConfig::AuthType::KeyFile;
    QVERIFY(!cfg.isValid());
    cfg.identityFile = QStringLiteral("~/.ssh/id_ed25519");
    QVERIFY(cfg.isValid());

    QCOMPARE(cfg.effectiveDisplayName(), QStringLiteral("alice@gpu.example.com"));
    QCOMPARE(cfg.targetSummary(), QStringLiteral("alice@gpu.example.com:2222"));

    cfg.name = QStringLiteral("Lab GPU");
    QCOMPARE(cfg.effectiveDisplayName(), QStringLiteral("Lab GPU"));
}

void tst_SshTypes::serverConfig_jsonRoundTrip_respectsRememberPassword()
{
    SshServerConfig cfg;
    cfg.id = QStringLiteral("srv-1");
    cfg.name = QStringLiteral("Prod Box");
    cfg.host = QStringLiteral("10.0.0.8");
    cfg.port = 2200;
    cfg.username = QStringLiteral("deploy");
    cfg.authType = SshServerConfig::AuthType::Password;
    cfg.password = QStringLiteral("s3cr3t");
    cfg.rememberPassword = false;
    cfg.proxyJump = QStringLiteral("bastion");
    cfg.initialPath = QStringLiteral("/data/exp1/");

    const QJsonObject noSecretJson = cfg.toJson(true);
    const SshServerConfig loadedNoSecret = SshServerConfig::fromJson(noSecretJson);
    QCOMPARE(loadedNoSecret.id, QStringLiteral("srv-1"));
    QCOMPARE(loadedNoSecret.name, QStringLiteral("Prod Box"));
    QCOMPARE(loadedNoSecret.host, QStringLiteral("10.0.0.8"));
    QCOMPARE(loadedNoSecret.port, 2200);
    QCOMPARE(loadedNoSecret.username, QStringLiteral("deploy"));
    QCOMPARE(loadedNoSecret.authType, SshServerConfig::AuthType::Password);
    QCOMPARE(loadedNoSecret.password, QString());
    QCOMPARE(loadedNoSecret.rememberPassword, false);
    QCOMPARE(loadedNoSecret.proxyJump, QStringLiteral("bastion"));
    QCOMPARE(loadedNoSecret.initialPath, QStringLiteral("/data/exp1"));

    cfg.rememberPassword = true;
    const SshServerConfig loadedWithSecret = SshServerConfig::fromJson(cfg.toJson(true));
    QCOMPARE(loadedWithSecret.password, QStringLiteral("s3cr3t"));
    QCOMPARE(loadedWithSecret.rememberPassword, true);
}

void tst_SshTypes::sshPath_parseMakeNormalize()
{
    QVERIFY(SshPath::isSshPath(QStringLiteral("ssh://srv-1/data/images")));
    QVERIFY(!SshPath::isSshPath(QStringLiteral("/local/path")));

    const auto root = SshPath::parse(QStringLiteral("ssh://srv-1/"));
    QVERIFY(root.valid);
    QCOMPARE(root.serverId, QStringLiteral("srv-1"));
    QCOMPARE(root.remotePath, QStringLiteral("/"));

    const auto tilde = SshPath::parse(QStringLiteral("ssh://srv-1/~"));
    QVERIFY(tilde.valid);
    QCOMPARE(tilde.remotePath, QStringLiteral("~"));

    const auto tildeSub = SshPath::parse(QStringLiteral("ssh://srv-1/~/datasets//exp1/../exp2/"));
    QVERIFY(tildeSub.valid);
    QCOMPARE(tildeSub.remotePath, QStringLiteral("~/datasets/exp2"));

    QCOMPARE(SshPath::make(QStringLiteral("srv-1"), QStringLiteral("/data//a/../b/")),
             QStringLiteral("ssh://srv-1/data/b"));
    QCOMPARE(SshPath::make(QStringLiteral("srv-1"), QStringLiteral("~")),
             QStringLiteral("ssh://srv-1/~"));
    QCOMPARE(SshPath::normalize(QStringLiteral("ssh://srv-1/a//b/")),
             QStringLiteral("ssh://srv-1/a/b"));
}

void tst_SshTypes::sshPath_fileNameParentJoinRelative()
{
    const QString dir = QStringLiteral("ssh://srv-1/data/exp1");
    const QString file = SshPath::join(dir, QStringLiteral("frame 01.png"));
    QCOMPARE(file, QStringLiteral("ssh://srv-1/data/exp1/frame 01.png"));
    QCOMPARE(SshPath::fileName(file), QStringLiteral("frame 01.png"));
    QCOMPARE(SshPath::parentPath(file), dir);
    QCOMPARE(SshPath::parentPath(QStringLiteral("ssh://srv-1/data")), QStringLiteral("ssh://srv-1/"));
    QCOMPARE(SshPath::relativePath(dir, file), QStringLiteral("frame 01.png"));
    QCOMPARE(SshPath::relativePath(QStringLiteral("ssh://srv-1/"),
                                   QStringLiteral("ssh://srv-1/a/b.jpg")),
             QStringLiteral("a/b.jpg"));
}

void tst_SshTypes::sshPath_displayHelpers()
{
    QCOMPARE(SshPath::displayName(QStringLiteral("ssh://srv-1/data/exp1"), QStringLiteral("GPU")),
             QStringLiteral("exp1"));
    QCOMPARE(SshPath::displayName(QStringLiteral("ssh://srv-1/"), QStringLiteral("GPU")),
             QStringLiteral("GPU (/)"));
    QCOMPARE(SshPath::displayLocation(QStringLiteral("ssh://srv-1/data/exp1"), QStringLiteral("GPU")),
             QStringLiteral("GPU:/data/exp1"));
}

QTEST_MAIN(tst_SshTypes)
#include "tst_SshTypes.moc"
