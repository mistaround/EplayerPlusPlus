#ifndef SSHSERVERDIALOG_H
#define SSHSERVERDIALOG_H

#include "utils/SshConfigParser.h"
#include "utils/SshTypes.h"

#include <QDialog>
#include <QFutureWatcher>
#include <QList>

#include <atomic>
#include <memory>

class QAction;
class QButtonGroup;
class QCheckBox;
class QEvent;
class QFrame;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QToolButton;
class QWidget;
class SshService;

/**
 * @brief Fluent 2 modal dialog for adding or editing SSH servers.
 *
 * In Add mode, provides a segmented switcher between:
 *   1. Manual entry (connection card, 3-way auth card, directory & ProxyJump card, live test)
 *   2. Import from OpenSSH config (~/.ssh/config or a user-selected file, batch selection)
 *
 * In Edit mode, opens directly on the manual form pre-populated with the existing server.
 */
class SshServerDialog : public QDialog
{
    Q_OBJECT

public:
    enum class Mode {
        Add,
        Edit
    };

    enum TabIndex {
        ManualTab = 0,
        ImportTab = 1
    };

    explicit SshServerDialog(SshService *sshService,
                             QWidget *parent = nullptr,
                             TabIndex initialTab = ManualTab);

    SshServerDialog(SshService *sshService,
                    const SshServerConfig &existingServer,
                    QWidget *parent = nullptr);

    ~SshServerDialog() override;

    /**
     * @brief Servers produced when the dialog is accepted (1 in manual/edit mode, 1..N in import mode).
     */
    QList<SshServerConfig> resultServers() const { return m_resultServers; }

    /**
     * @brief Programmatically load an SSH config file into the Import tab (useful for UI and tests).
     */
    void loadSshConfigFile(const QString &filePath);

    /**
     * @brief Switch between Manual and Import tabs (Add mode only).
     */
    void setCurrentTab(TabIndex tab);

    /**
     * @brief Currently active tab index (always ManualTab in Edit mode).
     */
    TabIndex currentTab() const;

protected:
    void changeEvent(QEvent *event) override;

private slots:
    void onAuthTypeChanged();
    void onBrowseKeyFile();
    void onTestConnection();
    void onBrowseConfigFile();
    void onReloadConfigFile();
    void onFilterTextChanged(const QString &text);
    void onSelectAllConfigHosts();
    void onClearConfigSelection();
    void onConfirmClicked();
    void updateActionState();

private:
    enum class TestState {
        Idle,
        Testing,
        Success,
        Error
    };

    struct TestResult
    {
        bool ok = false;
        QString resolvedPath;
        QString error;
    };

    struct HostRowBinding
    {
        QListWidgetItem *item = nullptr;
        QFrame *rowWidget = nullptr;
        QCheckBox *checkBox = nullptr;
        qsizetype entryIndex = -1;
    };

    void setupUi(TabIndex initialTab);
    QWidget *createHeaderBar(TabIndex initialTab);
    QWidget *createManualPage();
    QWidget *createImportPage();
    QWidget *createFooterBar();
    void applyDialogStyle();
    void refreshThemeDependentIconsAndBadges();
    void setTestStatus(TestState state, const QString &text);
    void setConfigHostAssociation(const QString &configHost, const QString &configFilePath);
    void fillManualFromEntry(qsizetype entryIndex);
    void populateManualFields(const SshServerConfig &config);
    SshServerConfig::AuthType selectedAuthType() const;
    void setSelectedAuthType(SshServerConfig::AuthType authType);
    SshServerConfig buildManualConfig() const;
    QList<SshServerConfig> buildImportedConfigs() const;
    void populateConfigList();
    void applyConfigFilter();
    void updateHostRowVisualState(const HostRowBinding &binding);
    void updateImportStatusBadge();
    void cancelOngoingTest();

    SshService *m_sshService = nullptr;
    Mode m_mode = Mode::Add;
    SshServerConfig m_editingServer;
    QList<SshServerConfig> m_resultServers;

    // Header & segmented switcher
    QLabel *m_headerIconLabel = nullptr;
    QLabel *m_autoInfoIconLabel = nullptr;
    QButtonGroup *m_tabButtonGroup = nullptr;
    QToolButton *m_manualTabButton = nullptr;
    QToolButton *m_importTabButton = nullptr;
    QStackedWidget *m_pageStack = nullptr;

    // Manual entry fields
    QLineEdit *m_nameEdit = nullptr;
    QLineEdit *m_hostEdit = nullptr;
    QSpinBox *m_portSpin = nullptr;
    QLineEdit *m_usernameEdit = nullptr;
    QFrame *m_configHostBadge = nullptr;
    QLabel *m_configHostBadgeLabel = nullptr;
    QString m_manualConfigHost;
    QString m_manualConfigFilePath;

    QButtonGroup *m_authButtonGroup = nullptr;
    QToolButton *m_authAutoButton = nullptr;
    QToolButton *m_authKeyButton = nullptr;
    QToolButton *m_authPasswordButton = nullptr;
    QStackedWidget *m_authDetailStack = nullptr;
    QLineEdit *m_keyPathEdit = nullptr;
    QPushButton *m_keyBrowseButton = nullptr;
    QLineEdit *m_keyPassphraseEdit = nullptr;
    QAction *m_keyPassToggleAction = nullptr;
    QCheckBox *m_rememberKeyCheck = nullptr;
    QLineEdit *m_passwordEdit = nullptr;
    QAction *m_passwordToggleAction = nullptr;
    QCheckBox *m_rememberPasswordCheck = nullptr;
    QLabel *m_passwordHintLabel = nullptr;

    QLineEdit *m_proxyJumpEdit = nullptr;
    QLineEdit *m_initialPathEdit = nullptr;

    // Import from ssh config fields
    QLineEdit *m_configPathEdit = nullptr;
    QPushButton *m_configBrowseButton = nullptr;
    QPushButton *m_configReloadButton = nullptr;
    QLineEdit *m_configFilterEdit = nullptr;
    QStackedWidget *m_importListStack = nullptr;
    QListWidget *m_configList = nullptr;
    QLabel *m_configEmptyLabel = nullptr;
    QLabel *m_configStatusLabel = nullptr;
    QToolButton *m_selectAllButton = nullptr;
    QToolButton *m_clearSelectionButton = nullptr;
    QLineEdit *m_importInitialPathEdit = nullptr;
    QList<SshConfigEntry> m_parsedEntries;
    QList<HostRowBinding> m_hostRows;
    QString m_lastParseError;

    // Footer widgets
    QWidget *m_footerManualLeft = nullptr;
    QLabel *m_footerImportHint = nullptr;
    QPushButton *m_testButton = nullptr;
    QLabel *m_testStatusLabel = nullptr;
    TestState m_testState = TestState::Idle;
    QString m_testStatusText;
    QPushButton *m_confirmButton = nullptr;
    QPushButton *m_cancelButton = nullptr;

    // Async connection test state
    QFutureWatcher<TestResult> *m_testWatcher = nullptr;
    std::shared_ptr<std::atomic_bool> m_testCancelToken;
};

#endif // SSHSERVERDIALOG_H
