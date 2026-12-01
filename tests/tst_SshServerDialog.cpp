#include <QtTest>
#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QScopeGuard>
#include <QSettings>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QToolButton>

#include "MockSftpDevice.h"
#include "services/SettingsManager.h"
#include "services/SshService.h"
#include "styles/FluentStyle.h"
#include "widgets/SshServerDialog.h"

class tst_SshServerDialog : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();
    void manualEntry_validatesAuthFieldsAndBuildsConfig();
    void manualEntry_asyncTestConnectionReportsSuccessAndError();
    void importFromSshConfig_filtersBatchImportsAndFillsManual();
    void editMode_preservesServerIdAndPrepopulatesFields();
    void lightAndDarkAppearance_adaptsPaletteCleanly();
};

void tst_SshServerDialog::init()
{
    QCoreApplication::setOrganizationName(QStringLiteral("ImageCompareTests"));
    QCoreApplication::setApplicationName(QStringLiteral("tst_SshServerDialog"));
    QSettings().clear();
}

void tst_SshServerDialog::cleanup()
{
    QSettings().clear();
}

void tst_SshServerDialog::manualEntry_validatesAuthFieldsAndBuildsConfig()
{
    SettingsManager settings;
    SshService sshService(&settings);
    SshServerDialog dialog(&sshService);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));

    auto *nameEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshNameEdit"));
    auto *hostEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshHostEdit"));
    auto *portSpin = dialog.findChild<QSpinBox *>(QStringLiteral("sshPortSpin"));
    auto *userEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshUserEdit"));
    auto *authAutoBtn = dialog.findChild<QToolButton *>(QStringLiteral("sshAuthAutoButton"));
    auto *authKeyBtn = dialog.findChild<QToolButton *>(QStringLiteral("sshAuthKeyButton"));
    auto *authPwBtn = dialog.findChild<QToolButton *>(QStringLiteral("sshAuthPasswordButton"));
    auto *keyEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshKeyPathEdit"));
    auto *keyPassEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshKeyPassphraseEdit"));
    auto *rememberKeyCheck = dialog.findChild<QCheckBox *>(QStringLiteral("sshRememberKeyCheck"));
    auto *pwEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshPasswordEdit"));
    auto *rememberPwCheck = dialog.findChild<QCheckBox *>(QStringLiteral("sshRememberPasswordCheck"));
    auto *initEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshInitialPathEdit"));
    auto *confirmBtn = dialog.findChild<QPushButton *>(QStringLiteral("sshDialogConfirmButton"));

    QVERIFY(nameEdit && hostEdit && portSpin && userEdit);
    QVERIFY(authAutoBtn && authKeyBtn && authPwBtn);
    QVERIFY(keyEdit && keyPassEdit && rememberKeyCheck && pwEdit && rememberPwCheck);
    QVERIFY(initEdit && confirmBtn);

    // Confirm disabled until host is entered
    QVERIFY(!confirmBtn->isEnabled());

    nameEdit->setText(QStringLiteral("Render Node"));
    hostEdit->setText(QStringLiteral("192.168.10.20"));
    portSpin->setValue(2222);
    userEdit->setText(QStringLiteral("render"));
    initEdit->setText(QStringLiteral("/mnt/frames"));
    QVERIFY(confirmBtn->isEnabled());

    // Quick path chip fills initial directory
    const auto chips = dialog.findChildren<QToolButton *>(QStringLiteral("sshQuickChip"));
    QVERIFY(!chips.isEmpty());
    QToolButton *dataChip = nullptr;
    for (QToolButton *chip : chips) {
        if (chip->text() == QStringLiteral("/data") && chip->isVisible()) {
            dataChip = chip;
            break;
        }
    }
    QVERIFY(dataChip != nullptr);
    dataChip->click();
    QCOMPARE(initEdit->text(), QStringLiteral("/data"));
    initEdit->setText(QStringLiteral("/mnt/frames"));

    // Switching to KeyFile disables confirm until key path is given
    authKeyBtn->click();
    QVERIFY(!confirmBtn->isEnabled());

    keyEdit->setText(QStringLiteral("~/.ssh/id_render"));
    keyPassEdit->setText(QStringLiteral("key-pass"));
    rememberKeyCheck->setChecked(true);
    QVERIFY(confirmBtn->isEnabled());

    // Switching to Password mode keeps password state independent and builds Password config
    authPwBtn->click();
    pwEdit->setText(QStringLiteral("my-pass"));
    rememberPwCheck->setChecked(true);
    QVERIFY(confirmBtn->isEnabled());

    confirmBtn->click();
    QCOMPARE(dialog.result(), QDialog::Accepted);

    const QList<SshServerConfig> results = dialog.resultServers();
    QCOMPARE(results.size(), 1);
    QCOMPARE(results[0].name, QStringLiteral("Render Node"));
    QCOMPARE(results[0].host, QStringLiteral("192.168.10.20"));
    QCOMPARE(results[0].port, 2222);
    QCOMPARE(results[0].username, QStringLiteral("render"));
    QCOMPARE(results[0].authType, SshServerConfig::AuthType::Password);
    QCOMPARE(results[0].password, QStringLiteral("my-pass"));
    QCOMPARE(results[0].rememberPassword, true);
    QCOMPARE(results[0].initialPath, QStringLiteral("/mnt/frames"));
}

void tst_SshServerDialog::manualEntry_asyncTestConnectionReportsSuccessAndError()
{
    QTemporaryDir remoteRoot;
    QVERIFY(remoteRoot.isValid());

    SettingsManager settings;
    SshService sshService(&settings);
    const QString rootPath = remoteRoot.path();
    sshService.backend()->setTransportFactory(
        [rootPath](const SshServerConfig &cfg, const QString &, QString *error) {
            SshBackend::CustomTransport transport;
            if (cfg.host == QStringLiteral("bad.host")) {
                if (error) {
                    *error = QStringLiteral("Connection refused");
                }
                return transport;
            }
            transport.device = std::make_unique<MockSftpDevice>(
                rootPath, QStringLiteral("/home/tester"));
            return transport;
        });

    SshServerDialog dialog(&sshService);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));

    auto *hostEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshHostEdit"));
    auto *testBtn = dialog.findChild<QPushButton *>(QStringLiteral("sshTestButton"));
    auto *statusLabel = dialog.findChild<QLabel *>(QStringLiteral("sshTestStatusLabel"));
    QVERIFY(hostEdit && testBtn && statusLabel);

    hostEdit->setText(QStringLiteral("good.host"));
    testBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(statusLabel->text().contains(QStringLiteral("连接成功")), 5000);
    QVERIFY(statusLabel->text().contains(QStringLiteral("/home/tester")));

    hostEdit->setText(QStringLiteral("bad.host"));
    testBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(statusLabel->text().contains(QStringLiteral("连接失败")), 5000);
}

void tst_SshServerDialog::importFromSshConfig_filtersBatchImportsAndFillsManual()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString cfgPath = tempDir.filePath(QStringLiteral("ssh_config"));
    {
        QFile f(cfgPath);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write(
            "Host gpu-01\n"
            "  HostName 10.20.0.1\n"
            "  User ml\n"
            "  Port 2201\n"
            "  IdentityFile ~/.ssh/id_ml\n"
            "\n"
            "Host gpu-02\n"
            "  HostName 10.20.0.2\n"
            "  User ml\n"
            "  ProxyJump bastion\n"
            "\n"
            "Host storage-box\n"
            "  HostName 10.20.0.9\n"
            "  User ops\n"
            "\n"
            "Host *\n"
            "  Port 22\n"
        );
    }

    SettingsManager settings;
    SshService sshService(&settings);
    SshServerDialog dialog(&sshService, nullptr, SshServerDialog::ImportTab);
    dialog.loadSshConfigFile(cfgPath);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));

    auto *hostList = dialog.findChild<QListWidget *>(QStringLiteral("sshConfigHostList"));
    auto *filterEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshConfigFilterEdit"));
    auto *selectAllBtn = dialog.findChild<QToolButton *>(QStringLiteral("sshConfigSelectAllButton"));
    auto *initEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshImportInitialPathEdit"));
    auto *confirmBtn = dialog.findChild<QPushButton *>(QStringLiteral("sshDialogConfirmButton"));
    auto *hostEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshHostEdit"));
    auto *configBadge = dialog.findChild<QFrame *>(QStringLiteral("sshConfigHostBadge"));

    QVERIFY(hostList && filterEdit && selectAllBtn && initEdit && confirmBtn && hostEdit && configBadge);
    QCOMPARE(dialog.currentTab(), SshServerDialog::ImportTab);
    QCOMPARE(hostList->count(), 3);
    QVERIFY(!confirmBtn->isEnabled());

    // Filter to "gpu" -> only 2 items visible, Select All checks only visible ones
    filterEdit->setText(QStringLiteral("gpu"));
    QVERIFY(!hostList->item(0)->isHidden());
    QVERIFY(!hostList->item(1)->isHidden());
    QVERIFY(hostList->item(2)->isHidden());

    selectAllBtn->click();
    QVERIFY(confirmBtn->isEnabled());
    QVERIFY(confirmBtn->text().contains(QStringLiteral("2")));

    // Row-level "微调" pre-fills Manual tab from that entry and shows Config Host badge
    QWidget *row0Widget = hostList->itemWidget(hostList->item(0));
    QVERIFY(row0Widget != nullptr);
    auto *tweakBtn = row0Widget->findChild<QToolButton *>(QStringLiteral("sshHostFillManualButton"));
    QVERIFY(tweakBtn != nullptr);
    tweakBtn->click();
    QCOMPARE(dialog.currentTab(), SshServerDialog::ManualTab);
    QCOMPARE(hostEdit->text(), QStringLiteral("10.20.0.1"));
    QVERIFY(configBadge->isVisible());

    // Switch back to Import tab and batch import the 2 checked hosts
    dialog.setCurrentTab(SshServerDialog::ImportTab);
    QCOMPARE(dialog.currentTab(), SshServerDialog::ImportTab);
    initEdit->setText(QStringLiteral("/datasets"));
    confirmBtn->click();
    QCOMPARE(dialog.result(), QDialog::Accepted);

    const QList<SshServerConfig> imported = dialog.resultServers();
    QCOMPARE(imported.size(), 2);
    QCOMPARE(imported[0].configHost, QStringLiteral("gpu-01"));
    QCOMPARE(imported[0].port, 2201);
    QCOMPARE(imported[0].initialPath, QStringLiteral("/datasets"));
    QCOMPARE(imported[1].configHost, QStringLiteral("gpu-02"));
    QCOMPARE(imported[1].proxyJump, QStringLiteral("bastion"));
}

void tst_SshServerDialog::editMode_preservesServerIdAndPrepopulatesFields()
{
    SettingsManager settings;
    SshService sshService(&settings);

    SshServerConfig existing;
    existing.id = QStringLiteral("fixed-id-42");
    existing.name = QStringLiteral("Old Name");
    existing.configHost = QStringLiteral("old-alias");
    existing.host = QStringLiteral("10.0.0.1");
    existing.port = 2222;
    existing.username = QStringLiteral("bob");
    existing.initialPath = QStringLiteral("/var/data");

    SshServerDialog dialog(&sshService, existing);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));

    QVERIFY(dialog.findChild<QFrame *>(QStringLiteral("sshModeSwitcher")) == nullptr);
    auto *nameEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshNameEdit"));
    auto *hostEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshHostEdit"));
    auto *configBadge = dialog.findChild<QFrame *>(QStringLiteral("sshConfigHostBadge"));
    auto *confirmBtn = dialog.findChild<QPushButton *>(QStringLiteral("sshDialogConfirmButton"));
    QVERIFY(nameEdit && hostEdit && configBadge && confirmBtn);
    QCOMPARE(nameEdit->text(), QStringLiteral("Old Name"));
    QCOMPARE(hostEdit->text(), QStringLiteral("10.0.0.1"));
    QVERIFY(configBadge->isVisible());

    nameEdit->setText(QStringLiteral("New Name"));
    confirmBtn->click();
    QCOMPARE(dialog.result(), QDialog::Accepted);

    const QList<SshServerConfig> results = dialog.resultServers();
    QCOMPARE(results.size(), 1);
    QCOMPARE(results[0].id, QStringLiteral("fixed-id-42"));
    QCOMPARE(results[0].name, QStringLiteral("New Name"));
    QCOMPARE(results[0].configHost, QStringLiteral("old-alias"));
}

void tst_SshServerDialog::lightAndDarkAppearance_adaptsPaletteCleanly()
{
    const QPalette savedPalette = qApp->palette();
    const QFont savedFont = qApp->font();
    const QString savedStyle = qApp->styleSheet();
    const auto restore = qScopeGuard([&]() {
        qApp->setPalette(savedPalette);
        qApp->setFont(savedFont);
        qApp->setStyleSheet(savedStyle);
    });

    SettingsManager settings;
    SshService sshService(&settings);

    FluentStyle::applyGlobalStyle(qApp, false);
    SshServerDialog dialog(&sshService);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    QVERIFY(dialog.grab().toImage().pixelColor(4, 4).lightness() > 200);

    FluentStyle::applyGlobalStyle(qApp, true);
    QTRY_VERIFY(dialog.grab().toImage().pixelColor(4, 4).lightness() < 80);
}

QTEST_MAIN(tst_SshServerDialog)
#include "tst_SshServerDialog.moc"
