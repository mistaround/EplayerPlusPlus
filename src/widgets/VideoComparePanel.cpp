#include "VideoComparePanel.h"

#include <QAudioOutput>
#include <QComboBox>
#include <QFileInfo>
#include <QGridLayout>
#include <QLabel>
#include <QMediaPlayer>
#include <QPushButton>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSlider>
#include <QStyle>
#include <QToolButton>
#include <QTimer>
#include <QUrl>
#include <QVideoWidget>

#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
QString trackTitle(const QString &folder, const QString &path)
{
    const QString name = QFileInfo(folder).fileName();
    return QStringLiteral("%1 · %2").arg(name.isEmpty() ? folder : name, QFileInfo(path).fileName());
}

QString playbackTime(qint64 ms)
{
    const qint64 seconds = ms / 1000;
    const QString minutes = QStringLiteral("%1:%2").arg(seconds / 60 % 60, 2, 10, QLatin1Char('0'))
        .arg(seconds % 60, 2, 10, QLatin1Char('0'));
    return seconds >= 3600 ? QString::number(seconds / 3600) + QLatin1Char(':') + minutes : minutes;
}
}

VideoComparePanel::VideoComparePanel(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("videoComparePanel"));
    setFocusPolicy(Qt::StrongFocus);
    auto *layout = new QVBoxLayout(this);
    auto *canvas = new QWidget(this);
    m_grid = new QGridLayout(canvas);
    m_grid->setContentsMargins(0, 0, 0, 0);
    m_empty = new QLabel(tr("从视频列表双击打开视频"), canvas);
    m_empty->setAlignment(Qt::AlignCenter);
    m_grid->addWidget(m_empty, 0, 0);
    layout->addWidget(canvas, 1);

    auto *controls = new QHBoxLayout;
    m_play = new QPushButton(tr("播放"), this);
    m_play->setObjectName(QStringLiteral("videoPlayButton"));
    m_timeline = new QSlider(Qt::Horizontal, this);
    m_timeline->setObjectName(QStringLiteral("videoTimeline"));
    m_timeline->setAccessibleName(tr("视频进度"));
    m_timeline->setTracking(false);
    m_timeline->setSingleStep(1000);
    m_timeline->setPageStep(5000);
    m_time = new QLabel(this);
    m_audioTrack = new QComboBox(this);
    m_audioTrack->setAccessibleName(tr("音频来源"));
    m_audioTrack->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_audioTrack->setMinimumContentsLength(9);
    m_audioTrack->addItem(tr("静音"));
    m_volume = new QSlider(Qt::Horizontal, this);
    m_volume->setAccessibleName(tr("音量"));
    m_volume->setRange(0, 100);
    m_volume->setValue(75);
    m_volume->setFixedWidth(74);
    m_fullScreen = new QPushButton(tr("全屏"), this);
    m_fullScreen->setToolTip(tr("全屏（F11）"));
    for (QWidget *control : QList<QWidget *>{m_play, m_timeline, m_time, m_audioTrack, m_volume, m_fullScreen}) {
        controls->addWidget(control, control == m_timeline ? 1 : 0);
    }
    layout->addLayout(controls);

    m_timer = new QTimer(this);
    m_timer->setInterval(100);
    connect(m_timer, &QTimer::timeout, this, &VideoComparePanel::tick);
    connect(m_play, &QPushButton::clicked, this, &VideoComparePanel::togglePlayback);
    connect(m_fullScreen, &QPushButton::clicked, this, &VideoComparePanel::fullScreenRequested);
    connect(m_timeline, &QSlider::valueChanged, this, &VideoComparePanel::seek);
    connect(m_timeline, &QSlider::sliderMoved, this, [this](int position) {
        m_time->setText(playbackTime(position) + QStringLiteral(" / ") + playbackTime(duration()));
    });
    connect(m_audioTrack, &QComboBox::currentIndexChanged, this, &VideoComparePanel::updateAudio);
    connect(m_volume, &QSlider::valueChanged, this, &VideoComparePanel::updateAudio);

    auto *playShortcut = new QShortcut(QKeySequence(Qt::Key_Space), this);
    playShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(playShortcut, &QShortcut::activated, this, &VideoComparePanel::togglePlayback);
    for (int key : {Qt::Key_Left, Qt::Key_Right}) {
        auto *shortcut = new QShortcut(QKeySequence(key), this);
        shortcut->setContext(Qt::WidgetWithChildrenShortcut);
        connect(shortcut, &QShortcut::activated, this, [this, key] {
            seek(groupPosition() + (key == Qt::Key_Left ? -5000 : 5000));
        });
    }
    updateControls();
}

void VideoComparePanel::addVideo(const QString &folder, const QString &path)
{
    if (std::any_of(m_tracks.cbegin(), m_tracks.cend(), [&](const Track &track) {
            return track.folder == folder && track.path == path;
        })) {
        return;
    }
    pause();

    auto *card = new QWidget(this);
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *title = new QLabel(trackTitle(folder, path), card);
    title->setObjectName(QStringLiteral("videoTitle"));
    title->setTextFormat(Qt::PlainText);
    title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    title->setToolTip(path);
    auto *header = new QHBoxLayout;
    header->addWidget(title, 1);
    auto *remove = new QToolButton(card);
    remove->setIcon(style()->standardIcon(QStyle::SP_TitleBarCloseButton));
    remove->setToolTip(tr("移除此视频"));
    remove->setAccessibleName(tr("移除 %1").arg(QFileInfo(path).fileName()));
    remove->setObjectName(QStringLiteral("removeVideoButton"));
    header->addWidget(remove);
    layout->addLayout(header);
    connect(remove, &QToolButton::clicked, this, [this, folder, path] {
        removeTracks(folder, path);
    });
    auto *video = new QVideoWidget(card);
    video->setMinimumSize(0, 0);
    layout->addWidget(video, 1);
    auto *status = new QLabel(tr("正在加载…"), card);
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    layout->addWidget(status);
    auto *player = new QMediaPlayer(card);
    auto *audio = new QAudioOutput(card);
    audio->setMuted(true);
    player->setAudioOutput(audio);
    player->setVideoOutput(video);
    m_tracks.append({folder, path, card, player, audio});

    connect(player, &QMediaPlayer::durationChanged, this, &VideoComparePanel::updateControls);
    connect(player, &QMediaPlayer::seekableChanged, this, &VideoComparePanel::updateControls);
    connect(player, &QMediaPlayer::mediaStatusChanged, this, [this, player, status](QMediaPlayer::MediaStatus state) {
        if (state == QMediaPlayer::LoadedMedia) {
            status->hide();
            player->setPosition(qMin(groupPosition(), player->duration()));
            if (m_clock.isValid() && groupPosition() < player->duration()) {
                player->play();
            }
        }
        updateControls();
    });
    connect(player, &QMediaPlayer::errorOccurred, this, [this, status](QMediaPlayer::Error error, const QString &message) {
        if (error != QMediaPlayer::NoError) {
            status->setText(tr("无法播放：%1").arg(message));
            status->show();
            updateControls();
        }
    });

    m_audioTrack->addItem(trackTitle(folder, path));
    if (m_tracks.size() == 1) {
        m_audioTrack->setCurrentIndex(1);
    }
    rebuildGrid();
    player->setSource(QUrl::fromLocalFile(path));
    updateAudio();
    updateControls();
}

void VideoComparePanel::removeFolder(const QString &folder)
{
    removeTracks(folder);
}

void VideoComparePanel::removeTracks(const QString &folder, const QString &path)
{
    bool removed = false;
    for (int i = m_tracks.size() - 1; i >= 0; --i) {
        const auto &candidate = m_tracks[i];
        if (candidate.folder != folder || (!path.isEmpty() && candidate.path != path)) {
            continue;
        }
        if (!removed) {
            pause();
            removed = true;
        }
        const Track track = m_tracks.takeAt(i);
        m_audioTrack->removeItem(i + 1);
        track.player->stop();
        track.card->hide();
        track.card->deleteLater();
    }
    if (!removed) {
        return;
    }
    updateAudio();
    rebuildGrid();
    seek(m_position);
}

void VideoComparePanel::rebuildGrid()
{
    while (auto *item = m_grid->takeAt(0)) {
        delete item;
    }
    m_empty->setVisible(m_tracks.isEmpty());
    if (m_tracks.isEmpty()) {
        m_grid->addWidget(m_empty, 0, 0);
    }
    const int columns = qMax(1, int(std::ceil(std::sqrt(m_tracks.size()))));
    for (int i = 0; i < m_tracks.size(); ++i) {
        m_grid->addWidget(m_tracks[i].card, i / columns, i % columns);
    }
}

qint64 VideoComparePanel::duration() const
{
    qint64 end = 0;
    for (const auto &track : m_tracks) {
        if (track.player->error() == QMediaPlayer::NoError) {
            end = qMax(end, track.player->duration());
        }
    }
    return end;
}

qint64 VideoComparePanel::groupPosition() const
{
    return qMin(duration(), m_position + (m_clock.isValid() ? m_clock.elapsed() : 0));
}

void VideoComparePanel::pause()
{
    m_position = groupPosition();
    m_clock.invalidate();
    m_timer->stop();
    for (const auto &track : m_tracks) {
        track.player->pause();
    }
    updateControls();
}

void VideoComparePanel::togglePlayback()
{
    if (m_clock.isValid()) {
        pause();
        return;
    }
    if (duration() <= 0) {
        return;
    }
    if (m_position >= duration()) {
        m_position = 0;
    }
    m_clock.start();
    seek(m_position);
    m_timer->start();
    tick();
}

void VideoComparePanel::seek(qint64 position)
{
    m_position = qBound(qint64(0), position, duration());
    if (m_clock.isValid()) {
        m_clock.restart();
        m_lastSync.start();
    }
    for (const auto &track : m_tracks) {
        if (track.player->isSeekable()) {
            track.player->setPosition(qMin(m_position, track.player->duration()));
        }
    }
    updateControls();
}

void VideoComparePanel::tick()
{
    const qint64 position = groupPosition();
    if (position >= duration()) {
        pause();
        return;
    }
    // Seeking on every tick can starve a slow decoder. Only correct significant drift periodically.
    const bool checkDrift = m_lastSync.hasExpired(1000);
    if (checkDrift) {
        m_lastSync.restart();
    }
    for (const auto &track : m_tracks) {
        auto *player = track.player;
        if (player->error() != QMediaPlayer::NoError || player->duration() <= 0) {
            continue;
        }
        if (position >= player->duration() || player->mediaStatus() == QMediaPlayer::EndOfMedia) {
            player->pause();
        } else {
            if (checkDrift && player->mediaStatus() == QMediaPlayer::BufferedMedia &&
                player->isSeekable() && qAbs(player->position() - position) > 250) {
                player->setPosition(position);
            }
            if (player->playbackState() != QMediaPlayer::PlayingState) {
                player->play();
            }
        }
    }
    updateControls();
}

void VideoComparePanel::updateControls()
{
    const qint64 end = duration();
    const QSignalBlocker block(m_timeline);
    m_timeline->setRange(0, int(qMin(end, qint64(std::numeric_limits<int>::max()))));
    if (!m_timeline->isSliderDown()) {
        m_timeline->setValue(int(qMin(groupPosition(), qint64(m_timeline->maximum()))));
        m_time->setText(playbackTime(groupPosition()) + QStringLiteral(" / ") + playbackTime(end));
    }
    m_timeline->setEnabled(end > 0);
    m_play->setEnabled(end > 0);
    m_play->setText(m_clock.isValid() ? tr("暂停") : tr("播放"));
}

void VideoComparePanel::updateAudio()
{
    for (int i = 0; i < m_tracks.size(); ++i) {
        m_tracks[i].audio->setMuted(m_audioTrack->currentIndex() != i + 1);
        m_tracks[i].audio->setVolume(m_volume->value() / 100.0f);
    }
}

void VideoComparePanel::setFullScreenControls(bool fullScreen)
{
    m_fullScreen->setText(fullScreen ? tr("退出全屏") : tr("全屏"));
}
