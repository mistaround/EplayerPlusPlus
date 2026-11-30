#ifndef SSHSERVERDIALOG_H
#define SSHSERVERDIALOG_H

#include "utils/SshConfigParser.h"
#include "utils/SshTypes.h"

#include <QDialog>
#include <QFutureWatcher>
#include <QList>

#include <atomic>
#include <memory>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTabWidget;
class QTreeWidget;
class QTreeWidgetItem;
class QWidget;
class SshService;

/**
 * @brief Dialog for adding or editing SSH servers.
 *
 * In Add mode, provides two tabs:
 *   1. Manual entry (host, port, user, auth type, key/password, ProxyJump, initial path, test connection)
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

private slots:
    void onAuthTypeChanged();
    void onBrowseKeyFile();
    void onTestConnection();
    void onBrowseConfigFile();
    void onReloadConfigFile();
    void onFilterTextChanged(const QString &text);
    void onSelectAllConfigHosts();
    void onClearConfigSelection();
    void onFillManualFromSelectedConfig();
    void onConfirmClicked();
    void updateActionState();

private:
    struct TestResult
    {
        bool ok = false;
        QString resolvedPath;
        QString error;
    };

    void setupUi(TabIndex initialTab);
    QWidget *createManualPage();
    QWidget *createImportPage();
    void populateManualFields(const SshServerConfig &config);
    SshServerConfig buildManualConfig() const;
    QList<SshServerConfig> buildImportedConfigs() const;
    void populateConfigTree();
    void applyConfigFilter();
    void cancelOngoingTest();

    SshService *m_sshService = nullptr;
    Mode m_mode = Mode::Add;
    SshServerConfig m_editingServer;
    QList<SshServerConfig> m_resultServers;

    QTabWidget *m_tabWidget = nullptr;

    // Manual entry fields
    QLineEdit *m_nameEdit = nullptr;
    QLineEdit *m_hostEdit = nullptr;
    QSpinBox *m_portSpin = nullptr;
    QLineEdit *m_usernameEdit = nullptr;
    QComboBox *m_authCombo = nullptr;
    QWidget *m_keyRowWidget = nullptr;
    QLabel *m_keyRowLabel = nullptr;
    QLineEdit *m_keyPathEdit = nullptr;
    QPushButton *m_keyBrowseButton = nullptr;
    QWidget *m_passwordRowWidget = nullptr;
    QLabel *m_passwordRowLabel = nullptr;
    QLineEdit *m_passwordEdit = nullptr;
    QCheckBox *m_rememberPasswordCheck = nullptr;
    QLabel *m_passwordHintLabel = nullptr;
    QLineEdit *m_proxyJumpEdit = nullptr;
    QLineEdit *m_initialPathEdit = nullptr;
    QWidget *m_configHostRowWidget = nullptr;
    QLabel *m_configHostRowLabel = nullptr;
    QLineEdit *m_configHostEdit = nullptr;
    QString m_manualConfigFilePath;
    QPushButton *m_testButton = nullptr;
    QLabel *m_testStatusLabel = nullptr;

    // Import from ssh config fields
    QLineEdit *m_configPathEdit = nullptr;
    QPushButton *m_configBrowseButton = nullptr;
    QPushButton *m_configReloadButton = nullptr;
    QLineEdit *m_configFilterEdit = nullptr;
    QTreeWidget *m_configTree = nullptr;
    QLabel *m_configStatusLabel = nullptr;
    QPushButton *m_selectAllButton = nullptr;
    QPushButton *m_clearSelectionButton = nullptr;
    QPushButton *m_fillManualButton = nullptr;
    QLineEdit *m_importInitialPathEdit = nullptr;
    QList<SshConfigEntry> m_parsedEntries;

    // Dialog buttons
    QPushButton *m_confirmButton = nullptr;
    QPushButton *m_cancelButton = nullptr;

    // Async connection test state
    QFutureWatcher<TestResult> *m_testWatcher = nullptr;
    std::shared_ptr<std::atomic_bool> m_testCancelToken;
};

#endif // SSHSERVERDIALOG_H
