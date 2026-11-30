#include <QtTest>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTreeWidget>

#include "MockSftpDevice.h"
#include "services/SettingsManager.h"
#include "services/SshService.h"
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

    auto *nameEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshNameEdit"));
    auto *hostEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshHostEdit"));
    auto *portSpin = dialog.findChild<QSpinBox *>(QStringLiteral("sshPortSpin"));
    auto *userEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshUserEdit"));
    auto *authCombo = dialog.findChild<QComboBox *>(QStringLiteral("sshAuthCombo"));
    auto *keyEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshKeyPathEdit"));
    auto *pwEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshPasswordEdit"));
    auto *rememberCheck = dialog.findChild<QCheckBox *>(QStringLiteral("sshRememberPasswordCheck"));
    auto *initEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshInitialPathEdit"));
    auto *confirmBtn = dialog.findChild<QPushButton *>(QStringLiteral("sshDialogConfirmButton"));

    QVERIFY(nameEdit && hostEdit && portSpin && userEdit && authCombo);
    QVERIFY(keyEdit && pwEdit && rememberCheck && initEdit && confirmBtn);

    // Confirm disabled until host is entered
    QVERIFY(!confirmBtn->isEnabled());

    nameEdit->setText(QStringLiteral("Render Node"));
    hostEdit->setText(QStringLiteral("192.168.10.20"));
    portSpin->setValue(2222);
    userEdit->setText(QStringLiteral("render"));
    initEdit->setText(QStringLiteral("/mnt/frames"));
    QVERIFY(confirmBtn->isEnabled());

    // Switching to KeyFile disables confirm until key path is given
    const int keyIdx = authCombo->findData(static_cast<int>(SshServerConfig::AuthType::KeyFile));
    QVERIFY(keyIdx >= 0);
    authCombo->setCurrentIndex(keyIdx);
    QVERIFY(!confirmBtn->isEnabled());

    keyEdit->setText(QStringLiteral("~/.ssh/id_render"));
    QVERIFY(confirmBtn->isEnabled());

    // Switching to Password mode enables confirm and stores password choice
    const int pwIdx = authCombo->findData(static_cast<int>(SshServerConfig::AuthType::Password));
    QVERIFY(pwIdx >= 0);
    authCombo->setCurrentIndex(pwIdx);
    pwEdit->setText(QStringLiteral("my-pass"));
    rememberCheck->setChecked(true);
    QVERIFY(confirmBtn->isEnabled());

    QTest::mouseClick(confirmBtn, Qt::LeftButton);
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
    auto *hostEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshHostEdit"));
    auto *testBtn = dialog.findChild<QPushButton *>(QStringLiteral("sshTestButton"));
    auto *statusLabel = dialog.findChild<QLabel *>(QStringLiteral("sshTestStatusLabel"));
    QVERIFY(hostEdit && testBtn && statusLabel);

    hostEdit->setText(QStringLiteral("good.host"));
    QTest::mouseClick(testBtn, Qt::LeftButton);
    QTRY_VERIFY_WITH_TIMEOUT(statusLabel->text().contains(QStringLiteral("连接成功")), 5000);
    QVERIFY(statusLabel->text().contains(QStringLiteral("/home/tester")));

    hostEdit->setText(QStringLiteral("bad.host"));
    QTest::mouseClick(testBtn, Qt::LeftButton);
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

    auto *tabs = dialog.findChild<QTabWidget *>(QStringLiteral("sshServerTabWidget"));
    auto *tree = dialog.findChild<QTreeWidget *>(QStringLiteral("sshConfigHostTree"));
    auto *filterEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshConfigFilterEdit"));
    auto *selectAllBtn = dialog.findChild<QPushButton *>(QStringLiteral("sshConfigSelectAllButton"));
    auto *fillManualBtn = dialog.findChild<QPushButton *>(QStringLiteral("sshConfigFillManualButton"));
    auto *initEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshImportInitialPathEdit"));
    auto *confirmBtn = dialog.findChild<QPushButton *>(QStringLiteral("sshDialogConfirmButton"));
    auto *hostEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshHostEdit"));

    QVERIFY(tabs && tree && filterEdit && selectAllBtn && fillManualBtn && initEdit && confirmBtn && hostEdit);
    QCOMPARE(tree->topLevelItemCount(), 3);
    QVERIFY(!confirmBtn->isEnabled());

    // Filter to "gpu" -> only 2 items visible, Select All checks only visible ones
    filterEdit->setText(QStringLiteral("gpu"));
    QVERIFY(!tree->topLevelItem(0)->isHidden());
    QVERIFY(!tree->topLevelItem(1)->isHidden());
    QVERIFY(tree->topLevelItem(2)->isHidden());

    selectAllBtn->click();
    QVERIFY(confirmBtn->isEnabled());
    QVERIFY(confirmBtn->text().contains(QStringLiteral("2")));

    // "填入手动配置" pre-fills Manual tab from highlighted host
    tree->setCurrentItem(tree->topLevelItem(0));
    fillManualBtn->click();
    QCOMPARE(tabs->currentIndex(), static_cast<int>(SshServerDialog::ManualTab));
    QCOMPARE(hostEdit->text(), QStringLiteral("10.20.0.1"));

    // Switch back to Import tab and batch import the 2 checked hosts
    dialog.setCurrentTab(SshServerDialog::ImportTab);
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
    existing.host = QStringLiteral("10.0.0.1");
    existing.port = 2222;
    existing.username = QStringLiteral("bob");
    existing.initialPath = QStringLiteral("/var/data");

    SshServerDialog dialog(&sshService, existing);
    auto *nameEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshNameEdit"));
    auto *hostEdit = dialog.findChild<QLineEdit *>(QStringLiteral("sshHostEdit"));
    auto *confirmBtn = dialog.findChild<QPushButton *>(QStringLiteral("sshDialogConfirmButton"));
    QVERIFY(nameEdit && hostEdit && confirmBtn);
    QCOMPARE(nameEdit->text(), QStringLiteral("Old Name"));
    QCOMPARE(hostEdit->text(), QStringLiteral("10.0.0.1"));

    nameEdit->setText(QStringLiteral("New Name"));
    QTest::mouseClick(confirmBtn, Qt::LeftButton);
    QCOMPARE(dialog.result(), QDialog::Accepted);

    const QList<SshServerConfig> results = dialog.resultServers();
    QCOMPARE(results.size(), 1);
    QCOMPARE(results[0].id, QStringLiteral("fixed-id-42"));
    QCOMPARE(results[0].name, QStringLiteral("New Name"));
}

QTEST_MAIN(tst_SshServerDialog)
#include "tst_SshServerDialog.moc"
