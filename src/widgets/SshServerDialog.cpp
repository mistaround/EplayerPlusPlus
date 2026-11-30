#include "SshServerDialog.h"

#include "services/SshService.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSet>
#include <QSpinBox>
#include <QTabWidget>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QUuid>
#include <QVBoxLayout>
#include <QtConcurrent>

#include <utility>

SshServerDialog::SshServerDialog(SshService *sshService,
                                 QWidget *parent,
                                 TabIndex initialTab)
    : QDialog(parent)
    , m_sshService(sshService)
    , m_mode(Mode::Add)
{
    setupUi(initialTab);
    onAuthTypeChanged();
    loadSshConfigFile(SshConfigParser::defaultConfigPath());
    updateActionState();
}

SshServerDialog::SshServerDialog(SshService *sshService,
                                 const SshServerConfig &existingServer,
                                 QWidget *parent)
    : QDialog(parent)
    , m_sshService(sshService)
    , m_mode(Mode::Edit)
    , m_editingServer(existingServer)
{
    setupUi(ManualTab);
    populateManualFields(existingServer);
    onAuthTypeChanged();
    updateActionState();
}

SshServerDialog::~SshServerDialog()
{
    cancelOngoingTest();
}

void SshServerDialog::setupUi(TabIndex initialTab)
{
    setObjectName(QStringLiteral("sshServerDialog"));
    setWindowTitle(m_mode == Mode::Edit
                       ? tr("编辑 SSH 服务器")
                       : tr("添加 SSH 服务器"));
    setModal(true);
    resize(680, 500);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 16);
    root->setSpacing(12);

    if (m_mode == Mode::Add) {
        m_tabWidget = new QTabWidget(this);
        m_tabWidget->setObjectName(QStringLiteral("sshServerTabWidget"));
        m_tabWidget->addTab(createManualPage(), tr("手动输入"));
        m_tabWidget->addTab(createImportPage(), tr("从 SSH Config 导入"));
        m_tabWidget->setCurrentIndex(static_cast<int>(initialTab));
        root->addWidget(m_tabWidget, 1);

        connect(m_tabWidget, &QTabWidget::currentChanged,
                this, &SshServerDialog::updateActionState);
    } else {
        root->addWidget(createManualPage(), 1);
    }

    auto *buttonRow = new QHBoxLayout();
    buttonRow->addStretch();
    m_confirmButton = new QPushButton(m_mode == Mode::Edit ? tr("保存") : tr("添加"), this);
    m_confirmButton->setObjectName(QStringLiteral("sshDialogConfirmButton"));
    m_confirmButton->setDefault(true);
    m_cancelButton = new QPushButton(tr("取消"), this);
    m_cancelButton->setObjectName(QStringLiteral("sshDialogCancelButton"));
    buttonRow->addWidget(m_confirmButton);
    buttonRow->addWidget(m_cancelButton);
    root->addLayout(buttonRow);

    connect(m_confirmButton, &QPushButton::clicked,
            this, &SshServerDialog::onConfirmClicked);
    connect(m_cancelButton, &QPushButton::clicked,
            this, &QDialog::reject);
}

QWidget *SshServerDialog::createManualPage()
{
    auto *page = new QWidget(this);
    page->setObjectName(QStringLiteral("sshManualPage"));

    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(8, 12, 8, 4);
    layout->setSpacing(10);

    auto *form = new QFormLayout();
    form->setLabelAlignment(Qt::AlignRight);
    form->setHorizontalSpacing(12);
    form->setVerticalSpacing(10);

    m_nameEdit = new QLineEdit(page);
    m_nameEdit->setObjectName(QStringLiteral("sshNameEdit"));
    m_nameEdit->setPlaceholderText(tr("可选，留空自动使用主机名（例如：GPU 服务器）"));
    form->addRow(tr("显示名称"), m_nameEdit);

    m_hostEdit = new QLineEdit(page);
    m_hostEdit->setObjectName(QStringLiteral("sshHostEdit"));
    m_hostEdit->setPlaceholderText(tr("IP 地址或域名（例如：192.168.1.100）"));
    form->addRow(tr("主机地址"), m_hostEdit);

    m_portSpin = new QSpinBox(page);
    m_portSpin->setObjectName(QStringLiteral("sshPortSpin"));
    m_portSpin->setRange(1, 65535);
    m_portSpin->setValue(22);
    m_portSpin->setMaximumWidth(120);
    form->addRow(tr("端口"), m_portSpin);

    m_usernameEdit = new QLineEdit(page);
    m_usernameEdit->setObjectName(QStringLiteral("sshUserEdit"));
    m_usernameEdit->setPlaceholderText(tr("登录用户名（例如：ubuntu）"));
    form->addRow(tr("用户名"), m_usernameEdit);

    m_authCombo = new QComboBox(page);
    m_authCombo->setObjectName(QStringLiteral("sshAuthCombo"));
    m_authCombo->addItem(tr("自动（SSH Config / Agent / 默认密钥）"),
                         static_cast<int>(SshServerConfig::AuthType::Auto));
    m_authCombo->addItem(tr("私钥文件"),
                         static_cast<int>(SshServerConfig::AuthType::KeyFile));
    m_authCombo->addItem(tr("密码"),
                         static_cast<int>(SshServerConfig::AuthType::Password));
    form->addRow(tr("认证方式"), m_authCombo);

    m_keyRowWidget = new QWidget(page);
    auto *keyLayout = new QHBoxLayout(m_keyRowWidget);
    keyLayout->setContentsMargins(0, 0, 0, 0);
    keyLayout->setSpacing(6);
    m_keyPathEdit = new QLineEdit(m_keyRowWidget);
    m_keyPathEdit->setObjectName(QStringLiteral("sshKeyPathEdit"));
    m_keyPathEdit->setPlaceholderText(tr("例如：~/.ssh/id_ed25519"));
    m_keyBrowseButton = new QPushButton(tr("浏览…"), m_keyRowWidget);
    m_keyBrowseButton->setObjectName(QStringLiteral("sshKeyBrowseButton"));
    keyLayout->addWidget(m_keyPathEdit, 1);
    keyLayout->addWidget(m_keyBrowseButton);
    m_keyRowLabel = new QLabel(tr("私钥文件"), page);
    form->addRow(m_keyRowLabel, m_keyRowWidget);

    m_passwordRowWidget = new QWidget(page);
    auto *pwLayout = new QVBoxLayout(m_passwordRowWidget);
    pwLayout->setContentsMargins(0, 0, 0, 0);
    pwLayout->setSpacing(6);
    auto *pwInputRow = new QHBoxLayout();
    pwInputRow->setContentsMargins(0, 0, 0, 0);
    pwInputRow->setSpacing(8);
    m_passwordEdit = new QLineEdit(m_passwordRowWidget);
    m_passwordEdit->setObjectName(QStringLiteral("sshPasswordEdit"));
    m_passwordEdit->setEchoMode(QLineEdit::Password);
    m_passwordEdit->setPlaceholderText(tr("输入 SSH 登录密码"));
    m_rememberPasswordCheck = new QCheckBox(tr("记住密码"), m_passwordRowWidget);
    m_rememberPasswordCheck->setObjectName(QStringLiteral("sshRememberPasswordCheck"));
    pwInputRow->addWidget(m_passwordEdit, 1);
    pwInputRow->addWidget(m_rememberPasswordCheck);
    pwLayout->addLayout(pwInputRow);

    m_passwordHintLabel = new QLabel(
        tr("未勾选“记住密码”时密码仅在本次运行期间保留于内存；勾选后会以明文保存在本机 QSettings 中。"),
        m_passwordRowWidget);
    m_passwordHintLabel->setObjectName(QStringLiteral("sshPasswordHintLabel"));
    m_passwordHintLabel->setWordWrap(true);
    pwLayout->addWidget(m_passwordHintLabel);

    m_passwordRowLabel = new QLabel(tr("密码"), page);
    form->addRow(m_passwordRowLabel, m_passwordRowWidget);

    m_proxyJumpEdit = new QLineEdit(page);
    m_proxyJumpEdit->setObjectName(QStringLiteral("sshProxyJumpEdit"));
    m_proxyJumpEdit->setPlaceholderText(tr("可选，跳板机（例如：bastion 或 user@jump:22）"));
    form->addRow(tr("跳板机"), m_proxyJumpEdit);

    m_initialPathEdit = new QLineEdit(page);
    m_initialPathEdit->setObjectName(QStringLiteral("sshInitialPathEdit"));
    m_initialPathEdit->setText(QStringLiteral("~"));
    m_initialPathEdit->setPlaceholderText(tr("远程浏览起点目录（例如：~、/ 或 /data/images）"));
    form->addRow(tr("初始目录"), m_initialPathEdit);

    m_configHostRowWidget = new QWidget(page);
    auto *cfgHostLayout = new QHBoxLayout(m_configHostRowWidget);
    cfgHostLayout->setContentsMargins(0, 0, 0, 0);
    m_configHostEdit = new QLineEdit(m_configHostRowWidget);
    m_configHostEdit->setObjectName(QStringLiteral("sshConfigHostEdit"));
    m_configHostEdit->setPlaceholderText(tr("可选，关联的 SSH Config Host 别名"));
    cfgHostLayout->addWidget(m_configHostEdit);
    m_configHostRowLabel = new QLabel(tr("Config Host"), page);
    form->addRow(m_configHostRowLabel, m_configHostRowWidget);
    m_configHostRowLabel->setVisible(false);
    m_configHostRowWidget->setVisible(false);

    layout->addLayout(form);

    auto *testRow = new QHBoxLayout();
    testRow->setSpacing(10);
    m_testButton = new QPushButton(tr("测试连接"), page);
    m_testButton->setObjectName(QStringLiteral("sshTestButton"));
    m_testStatusLabel = new QLabel(tr("未测试"), page);
    m_testStatusLabel->setObjectName(QStringLiteral("sshTestStatusLabel"));
    m_testStatusLabel->setWordWrap(true);
    testRow->addWidget(m_testButton);
    testRow->addWidget(m_testStatusLabel, 1);
    layout->addLayout(testRow);

    layout->addStretch();

    connect(m_authCombo, &QComboBox::currentIndexChanged,
            this, &SshServerDialog::onAuthTypeChanged);
    connect(m_keyBrowseButton, &QPushButton::clicked,
            this, &SshServerDialog::onBrowseKeyFile);
    connect(m_testButton, &QPushButton::clicked,
            this, &SshServerDialog::onTestConnection);

    connect(m_nameEdit, &QLineEdit::textChanged, this, &SshServerDialog::updateActionState);
    connect(m_hostEdit, &QLineEdit::textChanged, this, &SshServerDialog::updateActionState);
    connect(m_usernameEdit, &QLineEdit::textChanged, this, &SshServerDialog::updateActionState);
    connect(m_keyPathEdit, &QLineEdit::textChanged, this, &SshServerDialog::updateActionState);
    connect(m_proxyJumpEdit, &QLineEdit::textChanged, this, &SshServerDialog::updateActionState);
    connect(m_configHostEdit, &QLineEdit::textChanged, this, &SshServerDialog::updateActionState);
    connect(m_portSpin, &QSpinBox::valueChanged, this, &SshServerDialog::updateActionState);

    return page;
}

QWidget *SshServerDialog::createImportPage()
{
    auto *page = new QWidget(this);
    page->setObjectName(QStringLiteral("sshImportPage"));

    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(8, 12, 8, 4);
    layout->setSpacing(8);

    auto *pathRow = new QHBoxLayout();
    pathRow->setSpacing(6);
    auto *pathLabel = new QLabel(tr("配置文件"), page);
    m_configPathEdit = new QLineEdit(page);
    m_configPathEdit->setObjectName(QStringLiteral("sshConfigPathEdit"));
    m_configPathEdit->setPlaceholderText(SshConfigParser::defaultConfigPath());
    m_configBrowseButton = new QPushButton(tr("浏览…"), page);
    m_configBrowseButton->setObjectName(QStringLiteral("sshConfigBrowseButton"));
    m_configReloadButton = new QPushButton(tr("重新读取"), page);
    m_configReloadButton->setObjectName(QStringLiteral("sshConfigReloadButton"));
    pathRow->addWidget(pathLabel);
    pathRow->addWidget(m_configPathEdit, 1);
    pathRow->addWidget(m_configBrowseButton);
    pathRow->addWidget(m_configReloadButton);
    layout->addLayout(pathRow);

    m_configFilterEdit = new QLineEdit(page);
    m_configFilterEdit->setObjectName(QStringLiteral("sshConfigFilterEdit"));
    m_configFilterEdit->setClearButtonEnabled(true);
    m_configFilterEdit->setPlaceholderText(tr("按 Host 别名、主机或用户名筛选…"));
    layout->addWidget(m_configFilterEdit);

    m_configTree = new QTreeWidget(page);
    m_configTree->setObjectName(QStringLiteral("sshConfigHostTree"));
    m_configTree->setRootIsDecorated(false);
    m_configTree->setAlternatingRowColors(true);
    m_configTree->setUniformRowHeights(true);
    m_configTree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_configTree->setHeaderLabels({
        tr("Host 别名"),
        tr("主机地址"),
        tr("用户"),
        tr("端口"),
        tr("密钥 / 跳板机")
    });
    m_configTree->header()->setStretchLastSection(true);
    m_configTree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_configTree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_configTree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_configTree->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    layout->addWidget(m_configTree, 1);

    auto *toolsRow = new QHBoxLayout();
    toolsRow->setSpacing(6);
    m_selectAllButton = new QPushButton(tr("全选"), page);
    m_selectAllButton->setObjectName(QStringLiteral("sshConfigSelectAllButton"));
    m_clearSelectionButton = new QPushButton(tr("取消全选"), page);
    m_clearSelectionButton->setObjectName(QStringLiteral("sshConfigClearSelectionButton"));
    m_fillManualButton = new QPushButton(tr("填入手动配置"), page);
    m_fillManualButton->setObjectName(QStringLiteral("sshConfigFillManualButton"));
    m_configStatusLabel = new QLabel(page);
    m_configStatusLabel->setObjectName(QStringLiteral("sshConfigStatusLabel"));
    toolsRow->addWidget(m_selectAllButton);
    toolsRow->addWidget(m_clearSelectionButton);
    toolsRow->addWidget(m_fillManualButton);
    toolsRow->addStretch();
    toolsRow->addWidget(m_configStatusLabel);
    layout->addLayout(toolsRow);

    auto *initialRow = new QHBoxLayout();
    initialRow->setSpacing(8);
    auto *initialLabel = new QLabel(tr("默认初始目录"), page);
    m_importInitialPathEdit = new QLineEdit(QStringLiteral("~"), page);
    m_importInitialPathEdit->setObjectName(QStringLiteral("sshImportInitialPathEdit"));
    m_importInitialPathEdit->setPlaceholderText(tr("例如：~、/ 或 /data/images"));
    initialRow->addWidget(initialLabel);
    initialRow->addWidget(m_importInitialPathEdit, 1);
    layout->addLayout(initialRow);

    connect(m_configBrowseButton, &QPushButton::clicked,
            this, &SshServerDialog::onBrowseConfigFile);
    connect(m_configReloadButton, &QPushButton::clicked,
            this, &SshServerDialog::onReloadConfigFile);
    connect(m_configPathEdit, &QLineEdit::returnPressed,
            this, &SshServerDialog::onReloadConfigFile);
    connect(m_configFilterEdit, &QLineEdit::textChanged,
            this, &SshServerDialog::onFilterTextChanged);
    connect(m_configTree, &QTreeWidget::itemChanged,
            this, &SshServerDialog::updateActionState);
    connect(m_configTree, &QTreeWidget::currentItemChanged,
            this, &SshServerDialog::updateActionState);
    connect(m_selectAllButton, &QPushButton::clicked,
            this, &SshServerDialog::onSelectAllConfigHosts);
    connect(m_clearSelectionButton, &QPushButton::clicked,
            this, &SshServerDialog::onClearConfigSelection);
    connect(m_fillManualButton, &QPushButton::clicked,
            this, &SshServerDialog::onFillManualFromSelectedConfig);

    return page;
}

void SshServerDialog::setCurrentTab(TabIndex tab)
{
    if (m_tabWidget) {
        m_tabWidget->setCurrentIndex(static_cast<int>(tab));
    }
}

void SshServerDialog::populateManualFields(const SshServerConfig &config)
{
    m_nameEdit->setText(config.name);
    m_hostEdit->setText(config.host);
    m_portSpin->setValue(qBound(1, config.port, 65535));
    m_usernameEdit->setText(config.username);

    const int authIdx = m_authCombo->findData(static_cast<int>(config.authType));
    m_authCombo->setCurrentIndex(authIdx >= 0 ? authIdx : 0);

    m_keyPathEdit->setText(config.identityFile);
    m_passwordEdit->setText(config.password);
    m_rememberPasswordCheck->setChecked(config.rememberPassword);
    m_proxyJumpEdit->setText(config.proxyJump);
    m_initialPathEdit->setText(config.normalizedInitialPath());
    m_configHostEdit->setText(config.configHost);
    m_manualConfigFilePath = config.configFilePath;

    const bool hasConfigHost = !config.configHost.trimmed().isEmpty();
    m_configHostRowLabel->setVisible(hasConfigHost);
    m_configHostRowWidget->setVisible(hasConfigHost);
}

SshServerConfig SshServerDialog::buildManualConfig() const
{
    SshServerConfig config;
    if (m_mode == Mode::Edit) {
        config.id = m_editingServer.id;
    } else {
        config.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }

    config.name = m_nameEdit->text().trimmed();
    config.host = m_hostEdit->text().trimmed();
    config.port = m_portSpin->value();
    config.username = m_usernameEdit->text().trimmed();
    config.authType = static_cast<SshServerConfig::AuthType>(
        m_authCombo->currentData().toInt());
    config.identityFile = m_keyPathEdit->text().trimmed();
    config.password = m_passwordEdit->text();
    config.rememberPassword = m_rememberPasswordCheck->isChecked();
    config.proxyJump = m_proxyJumpEdit->text().trimmed();
    const QString initial = m_initialPathEdit->text().trimmed();
    config.initialPath = initial.isEmpty()
        ? QStringLiteral("~")
        : SshPath::normalizeRemotePath(initial);
    config.configHost = m_configHostEdit->text().trimmed();
    config.configFilePath = m_manualConfigFilePath;

    if (config.authType == SshServerConfig::AuthType::Auto) {
        config.password.clear();
        config.rememberPassword = false;
    }
    if (config.name.isEmpty()) {
        config.name = config.effectiveDisplayName();
    }
    return config;
}

QList<SshServerConfig> SshServerDialog::buildImportedConfigs() const
{
    QList<SshServerConfig> result;
    if (!m_configTree) {
        return result;
    }

    const QString configPath = m_configPathEdit ? m_configPathEdit->text().trimmed() : QString();
    const QString initialPath = (m_importInitialPathEdit && !m_importInitialPathEdit->text().trimmed().isEmpty())
        ? m_importInitialPathEdit->text().trimmed()
        : QStringLiteral("~");

    for (int i = 0; i < m_configTree->topLevelItemCount(); ++i) {
        const QTreeWidgetItem *item = m_configTree->topLevelItem(i);
        if (!item || item->checkState(0) != Qt::Checked) {
            continue;
        }
        const int entryIdx = item->data(0, Qt::UserRole).toInt();
        if (entryIdx < 0 || entryIdx >= m_parsedEntries.size()) {
            continue;
        }
        SshServerConfig cfg = SshConfigParser::toServerConfig(
            m_parsedEntries.at(entryIdx), initialPath, configPath);
        if (cfg.isValid()) {
            result.append(std::move(cfg));
        }
    }
    return result;
}

void SshServerDialog::loadSshConfigFile(const QString &filePath)
{
    if (!m_configPathEdit || !m_configTree) {
        return;
    }

    const QString targetPath = filePath.trimmed().isEmpty()
        ? SshConfigParser::defaultConfigPath()
        : filePath.trimmed();
    m_configPathEdit->setText(targetPath);

    QString parseError;
    m_parsedEntries = SshConfigParser::parseFile(targetPath, &parseError);
    populateConfigTree();

    if (!parseError.isEmpty()) {
        m_configStatusLabel->setText(parseError);
    } else if (m_parsedEntries.isEmpty()) {
        m_configStatusLabel->setText(tr("未找到可导入的 Host 配置"));
    } else {
        m_configStatusLabel->setText(tr("共发现 %1 个 Host 配置").arg(m_parsedEntries.size()));
    }
    updateActionState();
}

void SshServerDialog::populateConfigTree()
{
    if (!m_configTree) {
        return;
    }

    QSet<QString> existingKeys;
    if (m_sshService) {
        for (const SshServerConfig &existing : m_sshService->servers()) {
            if (!existing.configHost.isEmpty()) {
                existingKeys.insert(existing.configHost.toLower());
            }
            if (!existing.name.isEmpty()) {
                existingKeys.insert(existing.name.toLower());
            }
        }
    }

    const QSignalBlocker blocker(m_configTree);
    m_configTree->clear();

    for (int i = 0; i < m_parsedEntries.size(); ++i) {
        const SshConfigEntry &entry = m_parsedEntries.at(i);
        const bool alreadyAdded = existingKeys.contains(entry.alias.toLower());
        const QString aliasDisplay = alreadyAdded
            ? tr("%1（已添加）").arg(entry.alias)
            : entry.alias;

        QStringList extraParts;
        if (!entry.identityFile.isEmpty()) {
            extraParts.append(QFileInfo(entry.identityFile).fileName());
        }
        if (!entry.proxyJump.isEmpty()) {
            extraParts.append(tr("跳板: %1").arg(entry.proxyJump));
        } else if (!entry.proxyCommand.isEmpty()) {
            extraParts.append(tr("ProxyCommand"));
        }

        auto *item = new QTreeWidgetItem(m_configTree);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        item->setCheckState(0, Qt::Unchecked);
        item->setText(0, aliasDisplay);
        item->setText(1, entry.hostName);
        item->setText(2, entry.user);
        item->setText(3, QString::number(entry.port));
        item->setText(4, extraParts.join(QStringLiteral(" · ")));
        item->setData(0, Qt::UserRole, i);

        QStringList tipLines;
        tipLines << QStringLiteral("Host: %1").arg(entry.alias);
        tipLines << QStringLiteral("HostName: %1").arg(entry.hostName);
        if (!entry.user.isEmpty()) {
            tipLines << QStringLiteral("User: %1").arg(entry.user);
        }
        tipLines << QStringLiteral("Port: %1").arg(entry.port);
        if (!entry.identityFile.isEmpty()) {
            tipLines << QStringLiteral("IdentityFile: %1").arg(entry.identityFile);
        }
        if (!entry.proxyJump.isEmpty()) {
            tipLines << QStringLiteral("ProxyJump: %1").arg(entry.proxyJump);
        }
        if (!entry.proxyCommand.isEmpty()) {
            tipLines << QStringLiteral("ProxyCommand: %1").arg(entry.proxyCommand);
        }
        const QString tip = tipLines.join(QLatin1Char('\n'));
        for (int c = 0; c < 5; ++c) {
            item->setToolTip(c, tip);
        }
    }

    applyConfigFilter();
}

void SshServerDialog::applyConfigFilter()
{
    if (!m_configTree) {
        return;
    }

    const QString query = m_configFilterEdit ? m_configFilterEdit->text().trimmed() : QString();
    for (int i = 0; i < m_configTree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = m_configTree->topLevelItem(i);
        if (!item) {
            continue;
        }
        if (query.isEmpty()) {
            item->setHidden(false);
            continue;
        }
        const bool matches =
            item->text(0).contains(query, Qt::CaseInsensitive) ||
            item->text(1).contains(query, Qt::CaseInsensitive) ||
            item->text(2).contains(query, Qt::CaseInsensitive);
        item->setHidden(!matches);
    }
}

void SshServerDialog::onAuthTypeChanged()
{
    const auto authType = static_cast<SshServerConfig::AuthType>(
        m_authCombo->currentData().toInt());

    const bool showKey = (authType == SshServerConfig::AuthType::KeyFile);
    const bool showPassword = (authType == SshServerConfig::AuthType::Password ||
                               authType == SshServerConfig::AuthType::KeyFile);

    m_keyRowLabel->setVisible(showKey);
    m_keyRowWidget->setVisible(showKey);
    m_passwordRowLabel->setVisible(showPassword);
    m_passwordRowWidget->setVisible(showPassword);

    if (authType == SshServerConfig::AuthType::KeyFile) {
        m_passwordRowLabel->setText(tr("私钥口令"));
        m_passwordEdit->setPlaceholderText(tr("可选，无密码私钥可留空"));
        m_rememberPasswordCheck->setText(tr("记住口令"));
    } else {
        m_passwordRowLabel->setText(tr("密码"));
        m_passwordEdit->setPlaceholderText(tr("输入 SSH 登录密码"));
        m_rememberPasswordCheck->setText(tr("记住密码"));
    }

    updateActionState();
}

void SshServerDialog::onBrowseKeyFile()
{
    const QString defaultDir = QDir(QDir::homePath()).filePath(QStringLiteral(".ssh"));
    const QString selected = QFileDialog::getOpenFileName(
        this,
        tr("选择 SSH 私钥文件"),
        QDir(defaultDir).exists() ? defaultDir : QDir::homePath());
    if (!selected.isEmpty()) {
        m_keyPathEdit->setText(selected);
    }
}

void SshServerDialog::onTestConnection()
{
    const SshServerConfig config = buildManualConfig();
    if (!config.isValid()) {
        m_testStatusLabel->setText(tr("请先填写有效的主机地址与认证信息"));
        return;
    }

    cancelOngoingTest();

    m_testButton->setEnabled(false);
    m_testStatusLabel->setText(tr("正在测试连接…"));

    auto backend = m_sshService ? m_sshService->backend() : std::make_shared<SshBackend>();
    m_testCancelToken = std::make_shared<std::atomic_bool>(false);
    auto cancelToken = m_testCancelToken;

    QFuture<TestResult> future = QtConcurrent::run([backend, config, cancelToken]() {
        TestResult res;
        res.ok = backend->testConnection(config, &res.resolvedPath, &res.error, cancelToken);
        return res;
    });

    m_testWatcher = new QFutureWatcher<TestResult>(this);
    connect(m_testWatcher, &QFutureWatcher<TestResult>::finished, this, [this]() {
        if (!m_testWatcher) {
            return;
        }
        const TestResult res = m_testWatcher->result();
        m_testWatcher->deleteLater();
        m_testWatcher = nullptr;
        m_testCancelToken.reset();

        if (res.ok) {
            m_testStatusLabel->setText(
                tr("✓ 连接成功（目录：%1）").arg(res.resolvedPath));
        } else {
            m_testStatusLabel->setText(
                tr("✗ 连接失败：%1").arg(res.error));
        }
        updateActionState();
    });
    m_testWatcher->setFuture(future);
}

void SshServerDialog::onBrowseConfigFile()
{
    const QString current = m_configPathEdit ? m_configPathEdit->text().trimmed() : QString();
    const QString startDir = current.isEmpty()
        ? QDir(QDir::homePath()).filePath(QStringLiteral(".ssh"))
        : QFileInfo(SshConfigParser::expandTilde(current)).absolutePath();
    const QString selected = QFileDialog::getOpenFileName(
        this,
        tr("选择 SSH 配置文件"),
        QDir(startDir).exists() ? startDir : QDir::homePath());
    if (!selected.isEmpty()) {
        loadSshConfigFile(selected);
    }
}

void SshServerDialog::onReloadConfigFile()
{
    if (m_configPathEdit) {
        loadSshConfigFile(m_configPathEdit->text());
    }
}

void SshServerDialog::onFilterTextChanged(const QString & /*text*/)
{
    applyConfigFilter();
}

void SshServerDialog::onSelectAllConfigHosts()
{
    if (!m_configTree) {
        return;
    }
    const QSignalBlocker blocker(m_configTree);
    for (int i = 0; i < m_configTree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = m_configTree->topLevelItem(i);
        if (item && !item->isHidden()) {
            item->setCheckState(0, Qt::Checked);
        }
    }
    updateActionState();
}

void SshServerDialog::onClearConfigSelection()
{
    if (!m_configTree) {
        return;
    }
    const QSignalBlocker blocker(m_configTree);
    for (int i = 0; i < m_configTree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = m_configTree->topLevelItem(i);
        if (item) {
            item->setCheckState(0, Qt::Unchecked);
        }
    }
    updateActionState();
}

void SshServerDialog::onFillManualFromSelectedConfig()
{
    if (!m_configTree || !m_tabWidget) {
        return;
    }

    QTreeWidgetItem *item = m_configTree->currentItem();
    if (!item) {
        for (int i = 0; i < m_configTree->topLevelItemCount(); ++i) {
            QTreeWidgetItem *candidate = m_configTree->topLevelItem(i);
            if (candidate && candidate->checkState(0) == Qt::Checked) {
                item = candidate;
                break;
            }
        }
    }
    if (!item) {
        return;
    }

    const int idx = item->data(0, Qt::UserRole).toInt();
    if (idx < 0 || idx >= m_parsedEntries.size()) {
        return;
    }

    const QString initialPath = (m_importInitialPathEdit && !m_importInitialPathEdit->text().trimmed().isEmpty())
        ? m_importInitialPathEdit->text().trimmed()
        : QStringLiteral("~");
    const SshServerConfig cfg = SshConfigParser::toServerConfig(
        m_parsedEntries.at(idx),
        initialPath,
        m_configPathEdit ? m_configPathEdit->text().trimmed() : QString());

    populateManualFields(cfg);
    onAuthTypeChanged();
    m_tabWidget->setCurrentIndex(ManualTab);
    updateActionState();
}

void SshServerDialog::onConfirmClicked()
{
    cancelOngoingTest();

    if (m_mode == Mode::Add && m_tabWidget && m_tabWidget->currentIndex() == ImportTab) {
        const QList<SshServerConfig> imported = buildImportedConfigs();
        if (imported.isEmpty()) {
            return;
        }
        m_resultServers = imported;
        accept();
        return;
    }

    const SshServerConfig manual = buildManualConfig();
    if (!manual.isValid()) {
        return;
    }
    m_resultServers = {manual};
    accept();
}

void SshServerDialog::updateActionState()
{
    const bool manualValid = buildManualConfig().isValid();
    if (m_testButton) {
        m_testButton->setEnabled(manualValid && m_testWatcher == nullptr);
    }

    const bool onImportTab = (m_mode == Mode::Add &&
                              m_tabWidget &&
                              m_tabWidget->currentIndex() == ImportTab);
    if (onImportTab) {
        int checkedCount = 0;
        if (m_configTree) {
            for (int i = 0; i < m_configTree->topLevelItemCount(); ++i) {
                if (m_configTree->topLevelItem(i)->checkState(0) == Qt::Checked) {
                    ++checkedCount;
                }
            }
        }
        m_confirmButton->setText(checkedCount > 0
                                     ? tr("导入 (%1)").arg(checkedCount)
                                     : tr("导入"));
        m_confirmButton->setEnabled(checkedCount > 0);
        if (m_fillManualButton) {
            m_fillManualButton->setEnabled(
                m_configTree && (m_configTree->currentItem() != nullptr || checkedCount > 0));
        }
    } else {
        m_confirmButton->setText(m_mode == Mode::Edit ? tr("保存") : tr("添加"));
        m_confirmButton->setEnabled(manualValid);
    }
}

void SshServerDialog::cancelOngoingTest()
{
    if (m_testCancelToken) {
        m_testCancelToken->store(true, std::memory_order_relaxed);
    }
    if (m_testWatcher) {
        m_testWatcher->disconnect(this);
        m_testWatcher->deleteLater();
        m_testWatcher = nullptr;
    }
    m_testCancelToken.reset();
}
