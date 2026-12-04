#include "VideoBrowserPanel.h"
#include "utils/FileUtils.h"

#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QLabel>
#include <QListWidget>
#include <QMediaPlayer>
#include <QScrollArea>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVideoFrame>
#include <QVideoSink>
#include <QtConcurrentRun>

#include <algorithm>

namespace
{
constexpr int pathRole = Qt::UserRole;
constexpr int posterDoneRole = Qt::UserRole + 1;
}

VideoBrowserPanel::VideoBrowserPanel(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("videoBrowserPanel"));
    auto *layout = new QVBoxLayout(this);
    m_scroll = new QScrollArea(this);
    m_scroll->setObjectName(QStringLiteral("videoFolderColumns"));
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidgetResizable(true);
    m_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *container = new QWidget(m_scroll);
    m_layout = new QHBoxLayout(container);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(8);
    m_scroll->setWidget(container);
    layout->addWidget(m_scroll, 1);
    m_status = new QLabel(tr("在左侧添加本地文件夹，再双击视频"), this);
    m_status->setWordWrap(true);
    layout->addWidget(m_status);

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
    for (const auto &column : m_columns) {
        if (column.folder == folder) {
            m_scroll->ensureWidgetVisible(column.widget);
            return;
        }
    }

    auto *widget = new QWidget(m_scroll->widget());
    widget->setMinimumWidth(150);
    auto *columnLayout = new QVBoxLayout(widget);
    columnLayout->setContentsMargins(0, 0, 0, 0);
    auto *header = new QHBoxLayout;
    auto *title = new QLabel(directory.fileName().isEmpty() ? folder : directory.fileName(), widget);
    title->setTextFormat(Qt::PlainText);
    title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    title->setToolTip(folder);
    header->addWidget(title, 1);
    auto *remove = new QToolButton(widget);
    remove->setIcon(style()->standardIcon(QStyle::SP_TitleBarCloseButton));
    remove->setToolTip(tr("从视频对比中移除文件夹"));
    header->addWidget(remove);
    columnLayout->addLayout(header);

    auto *list = new QListWidget(widget);
    list->setObjectName(QStringLiteral("videoFolderList"));
    list->setIconSize(QSize(76, 44));
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->addItem(tr("正在扫描…"));
    columnLayout->addWidget(list, 1);
    m_layout->addWidget(widget, 1);
    m_columns.append({folder, widget, list, {}});
    m_status->setText(tr("双击视频，加入并排对比"));

    connect(remove, &QToolButton::clicked, this, [this, widget] { removeFolder(widget); });
    connect(list, &QListWidget::itemActivated, this, [this, folder](QListWidgetItem *item) {
        const QString path = item->data(pathRole).toString();
        if (!path.isEmpty()) {
            emit videoSelected(folder, path);
        }
    });

    auto *watcher = new QFutureWatcher<QStringList>(list);
    connect(watcher, &QFutureWatcher<QStringList>::finished, list, [this, watcher, list] {
        const QStringList paths = watcher->result();
        watcher->deleteLater();
        auto column = std::find_if(m_columns.begin(), m_columns.end(), [list](const Column &entry) {
            return entry.list == list;
        });
        if (column == m_columns.end()) {
            return;
        }
        column->paths = paths;
        list->clear();
        const QIcon playIcon = style()->standardIcon(QStyle::SP_MediaPlay);
        for (const auto &video : paths) {
            auto *item = new QListWidgetItem(playIcon, QFileInfo(video).fileName(), list);
            item->setData(pathRole, video);
            item->setToolTip(video);
        }
        if (paths.isEmpty()) {
            list->addItem(tr("没有 MP4 或 M4V 视频"));
        }
    });
    watcher->setFuture(QtConcurrent::run([folder] {
        return FileUtils::scanForImages(folder, true, {QStringLiteral("mp4"), QStringLiteral("m4v")});
    }));
}

QString VideoBrowserPanel::adjacentVideo(const QString &folder, const QString &path, int step) const
{
    for (const auto &column : m_columns) {
        if (column.folder == folder) {
            const auto row = column.paths.indexOf(path);
            return row >= 0 ? column.paths.value(row + step) : QString{};
        }
    }
    return {};
}

void VideoBrowserPanel::revealVideo(const QString &folder, const QString &path)
{
    for (const auto &column : m_columns) {
        if (column.folder == folder) {
            const auto row = column.paths.indexOf(path);
            if (row >= 0) {
                column.list->setCurrentRow(int(row));
                column.list->scrollToItem(column.list->item(int(row)));
            }
            return;
        }
    }
}

void VideoBrowserPanel::setActive(bool active)
{
    m_active = active;
    if (active) {
        m_posterTimer->start();
    } else {
        m_posterTimer->stop();
        resetSampler();
    }
}

void VideoBrowserPanel::loadNextPoster()
{
    if (!m_active || m_poster || !m_scroll->isVisible()) {
        return;
    }
    auto *viewport = m_scroll->viewport();
    for (const auto &column : m_columns) {
        const QRect rect(column.widget->mapTo(viewport, QPoint()), column.widget->size());
        if (!viewport->rect().intersects(rect)) {
            continue;
        }
        auto *list = column.list;
        auto *first = list->itemAt(1, 0);
        for (int row = first ? list->row(first) : 0; row < list->count(); ++row) {
            auto *item = list->item(row);
            const QRect itemRect = list->visualItemRect(item);
            if (itemRect.top() >= list->viewport()->height()) {
                break;
            }
            const QString path = item->data(pathRole).toString();
            if (itemRect.bottom() >= 0 && !path.isEmpty() && !item->data(posterDoneRole).toBool()) {
                m_poster = item;
                m_timeout->start();
                m_sampler->setSource(QUrl::fromLocalFile(path));
                m_sampler->play();
                return;
            }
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
    item->setData(posterDoneRole, true);
    const QImage image = frame.toImage();
    if (!image.isNull()) {
        item->setIcon(QPixmap::fromImage(image.scaled(item->listWidget()->iconSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
    }
    const qint64 duration = m_sampler->duration();
    if (duration > 0) {
        const qint64 seconds = duration / 1000;
        item->setText(QStringLiteral("%1   %2:%3")
            .arg(item->text()).arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0')));
    }
    QTimer::singleShot(0, this, [this] {
        if (!m_poster) {
            resetSampler();
        }
    });
}

void VideoBrowserPanel::resetSampler()
{
    m_poster = nullptr;
    m_timeout->stop();
    m_sampler->setSource({});
}

void VideoBrowserPanel::removeFolder(QWidget *widget)
{
    const auto column = std::find_if(m_columns.begin(), m_columns.end(), [widget](const Column &entry) {
        return entry.widget == widget;
    });
    if (column == m_columns.end()) {
        return;
    }
    if (m_poster && m_poster->listWidget() == column->list) {
        resetSampler();
    }
    const QString folder = column->folder;
    m_columns.erase(column);
    m_layout->removeWidget(widget);
    widget->hide();
    widget->deleteLater();
    emit folderRemoved(folder);
}
