#include "VideoBrowserPanel.h"
#include "utils/FileUtils.h"

#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QLabel>
#include <QMediaPlayer>
#include <QMenu>
#include <QScrollBar>
#include <QStyle>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QVideoSink>
#include <QVideoFrame>
#include <QPixmap>
#include <QtConcurrentRun>

namespace
{
constexpr int pathRole = Qt::UserRole;
constexpr int posterDoneRole = Qt::UserRole + 1;
constexpr int scanIdRole = Qt::UserRole + 2;
}

VideoBrowserPanel::VideoBrowserPanel(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("videoBrowserPanel"));
    auto *layout = new QVBoxLayout(this);
    m_status = new QLabel(tr("在左侧添加本地文件夹，再双击 MP4 视频"), this);
    m_status->setWordWrap(true);
    m_status->setTextFormat(Qt::PlainText);
    layout->addWidget(m_status);
    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("videoFolderList"));
    m_tree->setHeaderHidden(true);
    m_tree->setIconSize(QSize(76, 44));
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    layout->addWidget(m_tree, 1);
    connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item, int) {
        if (item->parent() && !item->data(0, pathRole).toString().isEmpty()) {
            emit videoSelected(item->parent()->data(0, pathRole).toString(), item->data(0, pathRole).toString());
        }
    });
    connect(m_tree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &position) {
        auto *root = m_tree->itemAt(position);
        if (!root) {
            return;
        }
        if (root->parent()) {
            root = root->parent();
        }
        QMenu menu(this);
        auto *remove = menu.addAction(tr("从视频对比中移除文件夹"));
        if (menu.exec(m_tree->viewport()->mapToGlobal(position)) == remove) {
            removeFolder(root);
        }
    });

    m_sampler = new QMediaPlayer(this);
    auto *sink = new QVideoSink(this);
    m_sampler->setVideoSink(sink);
    connect(sink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &frame) {
        if (frame.isValid()) {
            finishPoster(frame);
        }
    });
    m_timeout = new QTimer(this);
    m_timeout->setSingleShot(true);
    m_timeout->setInterval(3000);
    connect(m_timeout, &QTimer::timeout, this, [this] { finishPoster({}); });
    connect(m_sampler, &QMediaPlayer::errorOccurred, this, [this] {
        // Release the failed source after the backend has finished dispatching the error.
        if (m_poster) {
            m_timeout->start(0);
        }
    });
    m_posterTimer = new QTimer(this);
    m_posterTimer->setInterval(200);
    connect(m_posterTimer, &QTimer::timeout, this, &VideoBrowserPanel::loadNextPoster);
}

void VideoBrowserPanel::addFolder(const QString &path)
{
    const QFileInfo directory(path);
    if (!directory.isDir()) {
        m_status->setText(tr("视频对比目前支持本地文件夹"));
        return;
    }
    const QString folder = QDir::cleanPath(directory.absoluteFilePath());
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        auto *existing = m_tree->topLevelItem(i);
        if (existing->data(0, pathRole).toString() == folder) {
            m_tree->scrollToItem(existing);
            return;
        }
    }
    auto *root = new QTreeWidgetItem(m_tree, {directory.fileName().isEmpty() ? folder : directory.fileName()});
    root->setData(0, pathRole, folder);
    root->setToolTip(0, folder);
    new QTreeWidgetItem(root, {tr("正在扫描…")});
    root->setExpanded(true);
    m_status->setText(tr("双击视频，加入并排对比"));

    const quint64 scanId = ++m_nextScanId;
    root->setData(0, scanIdRole, scanId);
    auto *watcher = new QFutureWatcher<QStringList>(this);
    connect(watcher, &QFutureWatcher<QStringList>::finished, this, [this, watcher, folder, scanId] {
        const QStringList paths = watcher->result();
        watcher->deleteLater();
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            auto *item = m_tree->topLevelItem(i);
            if (item->data(0, pathRole).toString() != folder ||
                item->data(0, scanIdRole).toULongLong() != scanId) {
                continue;
            }
            qDeleteAll(item->takeChildren());
            const QIcon playIcon = style()->standardIcon(QStyle::SP_MediaPlay);
            for (const auto &video : paths) {
                auto *child = new QTreeWidgetItem(item, {QFileInfo(video).fileName()});
                child->setData(0, pathRole, video);
                child->setToolTip(0, video);
                child->setIcon(0, playIcon);
            }
            if (paths.isEmpty()) {
                new QTreeWidgetItem(item, {tr("没有 MP4 视频")});
            }
            break;
        }
    });
    watcher->setFuture(QtConcurrent::run([folder] {
        return FileUtils::scanForImages(folder, true, {QStringLiteral("mp4"), QStringLiteral("m4v")});
    }));
}

void VideoBrowserPanel::setActive(bool active)
{
    m_active = active;
    if (active) {
        m_posterTimer->start();
    } else {
        m_posterTimer->stop();
        m_timeout->stop();
        m_poster = nullptr;
        m_sampler->setSource({});
    }
}

void VideoBrowserPanel::loadNextPoster()
{
    if (!m_active || m_poster || !m_tree->isVisible()) {
        return;
    }
    for (auto *item = m_tree->itemAt(m_tree->viewport()->width() / 2, 0); item; item = m_tree->itemBelow(item)) {
        if (m_tree->visualItemRect(item).top() >= m_tree->viewport()->height()) {
            break;
        }
        if (!item->parent() || item->data(0, posterDoneRole).toBool()) {
            continue;
        }
        const QString path = item->data(0, pathRole).toString();
        if (!path.isEmpty()) {
            m_poster = item;
            m_timeout->start();
            m_sampler->setSource(QUrl::fromLocalFile(path));
            m_sampler->play();
            return;
        }
    }
}

void VideoBrowserPanel::finishPoster(const QVideoFrame &frame)
{
    if (!m_poster) {
        return;
    }
    auto *item = m_poster;
    m_poster = nullptr;
    m_timeout->stop();
    item->setData(0, posterDoneRole, true);
    const QImage image = frame.toImage();
    if (!image.isNull()) {
        item->setIcon(0, QPixmap::fromImage(image.scaled(m_tree->iconSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
    }
    const qint64 duration = m_sampler->duration();
    if (duration > 0) {
        const qint64 seconds = duration / 1000;
        item->setText(0, QStringLiteral("%1   %2:%3")
            .arg(item->text(0)).arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0')));
    }
    QTimer::singleShot(0, this, [this] {
        if (!m_poster) {
            m_sampler->setSource({});
        }
    });
}

void VideoBrowserPanel::removeFolder(QTreeWidgetItem *root)
{
    if (m_poster && m_poster->parent() == root) {
        m_poster = nullptr;
        m_timeout->stop();
        m_sampler->setSource({});
    }
    const QString folder = root->data(0, pathRole).toString();
    delete root;
    emit folderRemoved(folder);
}
