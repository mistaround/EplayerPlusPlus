#include "UpdateDialog.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QTimer>
#include <QVBoxLayout>

#ifdef Q_OS_WIN
#include <QtCore/qt_windows.h>
#include <shellapi.h>
#endif

namespace
{
const QUrl releasesPage(QStringLiteral("https://github.com/yqwu905/EplayerPlusPlus/releases"));

#ifdef Q_OS_WIN
bool isInstalledCopy()
{
    const QString currentDir = QFileInfo(QCoreApplication::applicationDirPath()).canonicalFilePath();
    if (currentDir.isEmpty()) {
        return false;
    }

    // AppId of the existing Inno Setup package. The path distinguishes an
    // installed copy from a portable ZIP running alongside it.
    const QString uninstallKey = QStringLiteral(
        "\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\"
        "{E09282BF-72E4-428D-9293-D7AE12C21753}_is1");
    for (const auto &root : {QStringLiteral("HKEY_LOCAL_MACHINE"), QStringLiteral("HKEY_CURRENT_USER")}) {
        for (const auto format : {QSettings::Registry64Format, QSettings::Registry32Format}) {
            const QSettings registry(root + uninstallKey, format);
            for (const auto &key : {QStringLiteral("InstallLocation"), QStringLiteral("Inno Setup: App Path")}) {
                const QString recorded = registry.value(key).toString();
                if (!recorded.isEmpty() &&
                    QFileInfo(recorded).canonicalFilePath().compare(currentDir, Qt::CaseInsensitive) == 0) {
                    return true;
                }
            }
        }
    }
    return false;
}
#endif

UpdatePackage packageForThisApp()
{
    if (QSysInfo::buildCpuArchitecture() != QStringLiteral("x86_64")) {
        return UpdatePackage::Unsupported;
    }
#if defined(Q_OS_WIN)
    return isInstalledCopy() ? UpdatePackage::WindowsInstaller : UpdatePackage::WindowsPortable;
#elif defined(Q_OS_MACOS)
    return UpdatePackage::Mac;
#elif defined(Q_OS_LINUX)
    return UpdatePackage::Linux;
#else
    return UpdatePackage::Unsupported;
#endif
}
}

UpdateDialog::UpdateDialog(QWidget *parent)
    : QDialog(parent)
    , m_package(packageForThisApp())
{
    setObjectName(QStringLiteral("updateDialog"));
    setWindowTitle(tr("关于图像对比"));
    resize(560, 175);

    auto *layout = new QVBoxLayout(this);
    auto *heading = new QLabel(tr("图像对比 v%1").arg(QCoreApplication::applicationVersion()), this);
    heading->setTextFormat(Qt::PlainText);
    auto font = heading->font();
    font.setBold(true);
    font.setPointSize(font.pointSize() + 3);
    heading->setFont(font);
    layout->addWidget(heading);
    m_status = new QLabel(tr("更新来源：EplayerPlusPlus 的 GitHub 正式发布"), this);
    m_status->setObjectName(QStringLiteral("updateStatus"));
    m_status->setTextFormat(Qt::PlainText);
    m_status->setWordWrap(true);
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_status);

    m_notes = new QPlainTextEdit(this);
    m_notes->setReadOnly(true);
    m_notes->setAccessibleName(tr("发布说明"));
    m_notes->hide();
    layout->addWidget(m_notes, 1);
    layout->addStretch();

    m_progress = new QProgressBar(this);
    m_progress->setAccessibleName(tr("下载进度"));
    m_progress->setRange(0, 100);
    m_progress->hide();
    layout->addWidget(m_progress);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    buttons->button(QDialogButtonBox::Close)->setText(tr("关闭"));
    m_check = buttons->addButton(tr("检查更新"), QDialogButtonBox::ActionRole);
    m_check->setObjectName(QStringLiteral("checkUpdateButton"));
    m_download = buttons->addButton(tr("下载更新"), QDialogButtonBox::ActionRole);
    m_cancel = buttons->addButton(tr("取消操作"), QDialogButtonBox::ActionRole);
    m_install = buttons->addButton(tr("退出并安装"), QDialogButtonBox::ActionRole);
    m_openRelease = buttons->addButton(tr("发布页面"), QDialogButtonBox::ActionRole);
    layout->addWidget(buttons);
    m_download->hide();
    m_install->hide();
    m_cancel->hide();

    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_check, &QPushButton::clicked, this, &UpdateDialog::check);
    connect(m_download, &QPushButton::clicked, this, &UpdateDialog::download);
    connect(m_install, &QPushButton::clicked, this, &UpdateDialog::install);
    connect(m_openRelease, &QPushButton::clicked, this, [this] {
        QDesktopServices::openUrl(m_release.page.isEmpty() ? releasesPage : m_release.page);
    });
    connect(m_cancel, &QPushButton::clicked, this, [this] {
        m_updater.cancel();
        m_installerDir.reset();
        m_status->setText(tr("操作已取消。"));
        m_progress->hide();
        setBusy(false);
    });

    connect(&m_updater, &ReleaseUpdater::checked, this, &UpdateDialog::showRelease);
    connect(&m_updater, &ReleaseUpdater::progress, this, [this](qint64 received, qint64 total) {
        m_progress->setValue(int(received * 100 / total));
    });
    connect(&m_updater, &ReleaseUpdater::downloaded, this, [this] {
        m_progress->setValue(100);
        setBusy(false);
        if (m_package == UpdatePackage::WindowsInstaller) {
            m_status->setText(tr("下载并校验完成。点「退出并安装」启动安装器。"));
            m_install->show();
        } else {
            m_status->setText(tr("下载并校验完成。文件已保存到 %1").arg(QDir::toNativeSeparators(m_destination)));
        }
    });
    connect(&m_updater, &ReleaseUpdater::failed, this, [this](const QString &error) {
        m_status->setText(error);
        m_progress->hide();
        m_installerDir.reset();
        setBusy(false);
    });
}

UpdateDialog::~UpdateDialog()
{
    m_updater.cancel();
}

void UpdateDialog::setBusy(bool busy)
{
    m_check->setEnabled(!busy);
    m_download->setEnabled(!busy);
    m_cancel->setVisible(busy);
}

void UpdateDialog::check()
{
    m_release = {};
    m_installerDir.reset();
    m_download->hide();
    m_install->hide();
    m_progress->hide();
    m_notes->hide();
    m_status->setText(tr("正在检查正式版…"));
    setBusy(true);
    m_updater.check(QCoreApplication::applicationVersion(), m_package);
}

void UpdateDialog::showRelease(const UpdateRelease &release)
{
    m_release = release;
    setBusy(false);
    if (!release.newer) {
        m_status->setText(tr("当前已是最新版本。"));
        return;
    }
    m_status->setText(release.asset ? tr("发现新版本 v%1。").arg(release.version)
        : tr("发现新版本 v%1。发布页面提供了完整的下载列表。").arg(release.version));
    m_notes->setPlainText(release.notes.isEmpty() ? tr("发布页面可查看详细说明。") : release.notes);
    m_notes->show();
    resize(width(), qMax(height(), 380));
    m_download->setVisible(release.asset.has_value());
}

void UpdateDialog::download()
{
    if (!m_release.asset) {
        return;
    }
    m_install->hide();
    const auto &asset = *m_release.asset;
    if (m_package == UpdatePackage::WindowsInstaller) {
        m_installerDir = std::make_unique<QTemporaryDir>();
        if (!m_installerDir->isValid()) {
            m_status->setText(tr("无法创建安装器的临时目录。"));
            return;
        }
        m_destination = m_installerDir->filePath(asset.name);
    } else {
        const auto downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        m_destination = QFileDialog::getSaveFileName(this, tr("保存更新包"), QDir(downloads).filePath(asset.name));
        if (m_destination.isEmpty()) {
            return;
        }
    }

    m_progress->setValue(0);
    m_progress->show();
    m_status->setText(tr("正在下载 %1…").arg(asset.name));
    setBusy(true);
    m_updater.download(asset, m_destination);
}

void UpdateDialog::install()
{
#ifdef Q_OS_WIN
    if (!m_installerDir || !m_release.asset ||
        !ReleaseUpdater::verifyFile(m_destination, *m_release.asset)) {
        m_status->setText(tr("安装器校验失败，请重新下载。"));
        m_install->hide();
        return;
    }
    const auto file = QDir::toNativeSeparators(m_destination).toStdWString();
    const auto directory = QDir::toNativeSeparators(m_installerDir->path()).toStdWString();
    const auto result = ShellExecuteW(nullptr, L"open", file.c_str(), nullptr, directory.c_str(), SW_SHOWNORMAL);
    if (reinterpret_cast<qintptr>(result) <= 32) {
        m_status->setText(tr("安装器未启动，可以重试。"));
        return;
    }

    m_installerDir->setAutoRemove(false);
    accept();
    QTimer::singleShot(0, QCoreApplication::instance(), [] { QCoreApplication::quit(); });
#endif
}
