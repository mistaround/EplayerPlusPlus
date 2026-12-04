#include "VideoComparePanel.h"
#include "VideoBrowserPanel.h"

#include <QAudioOutput>
#include <QComboBox>
#include <QFileInfo>
#include <QGridLayout>
#include <QLabel>
#include <QMediaPlayer>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QSettings>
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
#include <utility>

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

class VideoViewport : public QScrollArea
{
public:
    explicit VideoViewport(QWidget *parent)
        : QScrollArea(parent), m_video(new QVideoWidget)
    {
        setFrameShape(QFrame::NoFrame);
        setAlignment(Qt::AlignCenter);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setBackgroundRole(QPalette::Shadow);
        setWidget(m_video);
        m_video->setMinimumSize(0, 0);
    }

    QVideoWidget *video() const { return m_video; }

    void setZoom(int percent)
    {
        m_zoom = percent;
        resizeVideo();
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QScrollArea::resizeEvent(event);
        resizeVideo();
    }

private:
    void resizeVideo()
    {
        m_video->resize(viewport()->size() * (m_zoom / 100.0));
        horizontalScrollBar()->setValue(horizontalScrollBar()->maximum() / 2);
        verticalScrollBar()->setValue(verticalScrollBar()->maximum() / 2);
    }

    QVideoWidget *m_video;
    int m_zoom = 100;
};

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
    m_audioTrack->setObjectName(QStringLiteral("videoAudioSource"));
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
    m_fullScreen->setObjectName(QStringLiteral("videoFullScreen"));
    m_fullScreen->setToolTip(tr("全屏（F11）"));
    for (QWidget *control : QList<QWidget *>{m_play, m_timeline, m_time, m_audioTrack, m_volume}) {
        controls->addWidget(control, control == m_timeline ? 1 : 0);
    }
    layout->addLayout(controls);

    auto *options = new QHBoxLayout;
    m_previous = new QPushButton(tr("上一个"), this);
    m_previous->setObjectName(QStringLiteral("previousVideo"));
    m_previous->setToolTip(tr("上一个（↑）"));
    m_next = new QPushButton(tr("下一个"), this);
    m_next->setObjectName(QStringLiteral("nextVideo"));
    m_next->setToolTip(tr("下一个（↓）"));
    m_speed = new QComboBox(this);
    m_speed->setObjectName(QStringLiteral("videoPlaybackSpeed"));
    m_speed->setAccessibleName(tr("播放倍速"));
    for (qreal rate : {0.25, 0.5, 0.75, 1.0, 1.25, 1.5, 2.0, 3.0, 4.0}) {
        m_speed->addItem(QStringLiteral("%1×").arg(rate), rate);
    }
    m_speed->setCurrentIndex(m_speed->findData(m_rate));
    m_zoom = new QComboBox(this);
    m_zoom->setObjectName(QStringLiteral("videoZoom"));
    m_zoom->setAccessibleName(tr("画面缩放"));
    for (int percent : {50, 75, 100, 125, 150, 200, 300, 400}) {
        m_zoom->addItem(QStringLiteral("%1%").arg(percent), percent);
    }
    m_zoom->setCurrentIndex(m_zoom->findData(100));
    m_names = new QPushButton(tr("名称标注"), this);
    m_names->setObjectName(QStringLiteral("videoNames"));
    m_names->setCheckable(true);
    m_names->setChecked(QSettings().value(QStringLiteral("video/show_names"), true).toBool());
    options->addWidget(m_previous);
    options->addWidget(m_next);
    options->addSpacing(8);
    options->addWidget(new QLabel(tr("倍速"), this));
    options->addWidget(m_speed);
    options->addWidget(new QLabel(tr("缩放"), this));
    options->addWidget(m_zoom);
    options->addStretch();
    options->addWidget(m_names);
    options->addWidget(m_fullScreen);
    layout->addLayout(options);

    m_timer = new QTimer(this);
    m_timer->setInterval(100);
    m_scrubTimer = new QTimer(this);
    m_scrubTimer->setSingleShot(true);
    m_scrubTimer->setInterval(45);
    connect(m_timer, &QTimer::timeout, this, &VideoComparePanel::tick);
    connect(m_scrubTimer, &QTimer::timeout, this, [this] { seek(m_timeline->sliderPosition()); });
    connect(m_play, &QPushButton::clicked, this, &VideoComparePanel::togglePlayback);
    connect(m_fullScreen, &QPushButton::clicked, this, &VideoComparePanel::fullScreenRequested);
    connect(m_previous, &QPushButton::clicked, this, [this] { emit navigationRequested(-1); });
    connect(m_next, &QPushButton::clicked, this, [this] { emit navigationRequested(1); });
    connect(m_timeline, &QSlider::valueChanged, this, [this](int position) {
        if (!m_timeline->isSliderDown() && position != m_position) {
            seek(position);
        }
    });
    connect(m_timeline, &QSlider::sliderPressed, this, [this] {
        const bool wasPlaying = m_clock.isValid();
        pause();
        m_resumeAfterScrub = wasPlaying;
    });
    connect(m_timeline, &QSlider::sliderMoved, this, [this](int position) {
        m_time->setText(playbackTime(position) + QStringLiteral(" / ") + playbackTime(duration()));
        if (!m_scrubTimer->isActive()) {
            m_scrubTimer->start();
        }
    });
    connect(m_timeline, &QSlider::sliderReleased, this, [this] {
        m_scrubTimer->stop();
        const bool resume = m_resumeAfterScrub;
        m_resumeAfterScrub = false;
        seek(m_timeline->sliderPosition());
        if (resume && m_position < duration()) {
            startPlayback();
        }
    });
    connect(m_audioTrack, &QComboBox::currentIndexChanged, this, &VideoComparePanel::updateAudio);
    connect(m_volume, &QSlider::valueChanged, this, &VideoComparePanel::updateAudio);
    connect(m_speed, &QComboBox::currentIndexChanged, this, [this] {
        m_position = groupPosition();
        if (m_clock.isValid()) {
            m_clock.restart();
            m_lastSync.restart();
        }
        m_rate = m_speed->currentData().toDouble();
        for (const auto &track : m_tracks) {
            track.player->setPlaybackRate(m_rate);
        }
    });
    connect(m_zoom, &QComboBox::currentIndexChanged, this, [this] {
        for (const auto &track : m_tracks) {
            track.viewport->setZoom(m_zoom->currentData().toInt());
        }
    });
    connect(m_names, &QPushButton::toggled, this, [this](bool visible) {
        QSettings().setValue(QStringLiteral("video/show_names"), visible);
        for (const auto &track : m_tracks) {
            track.title->setVisible(visible);
        }
    });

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
    auto *title = new QLabel(card);
    title->setObjectName(QStringLiteral("videoTitle"));
    title->setTextFormat(Qt::PlainText);
    title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    title->setVisible(m_names->isChecked());
    auto *header = new QHBoxLayout;
    header->addWidget(title, 1);
    auto *solo = new QToolButton(card);
    solo->setObjectName(QStringLiteral("soloVideoButton"));
    solo->setText(tr("单路全屏"));
    header->addWidget(solo);
    auto *remove = new QToolButton(card);
    remove->setIcon(style()->standardIcon(QStyle::SP_TitleBarCloseButton));
    remove->setToolTip(tr("移除此视频"));
    remove->setAccessibleName(tr("移除此视频"));
    remove->setObjectName(QStringLiteral("removeVideoButton"));
    header->addWidget(remove);
    layout->addLayout(header);
    auto *viewport = new VideoViewport(card);
    viewport->setZoom(m_zoom->currentData().toInt());
    layout->addWidget(viewport, 1);
    auto *status = new QLabel(card);
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    layout->addWidget(status);
    auto *player = new QMediaPlayer(card);
    auto *audio = new QAudioOutput(card);
    audio->setMuted(true);
    player->setAudioOutput(audio);
    player->setVideoOutput(viewport->video());
    player->setPlaybackRate(m_rate);
    m_tracks.append({folder, path, card, title, status, viewport, solo, player, audio});
    connect(remove, &QToolButton::clicked, this, [this, player] {
        for (const auto &track : std::as_const(m_tracks)) {
            if (track.player == player) {
                const QString folder = track.folder;
                const QString path = track.path;
                removeTracks(folder, path);
                return;
            }
        }
    });
    connect(solo, &QToolButton::clicked, this, [this, player] {
        if (m_solo == player) {
            emit fullScreenRequested();
        } else {
            setSoloTrack(player);
            emit singleVideoFullScreenRequested();
        }
    });

    connect(player, &QMediaPlayer::durationChanged, this, &VideoComparePanel::updateControls);
    connect(player, &QMediaPlayer::seekableChanged, this, &VideoComparePanel::updateControls);
    connect(player, &QMediaPlayer::mediaStatusChanged, this, [this, player, status](QMediaPlayer::MediaStatus state) {
        if (state == QMediaPlayer::LoadedMedia) {
            status->hide();
            player->setPosition(qMin(groupPosition(), player->duration()));
            if (m_playOnLoad && duration() > 0) {
                startPlayback();
            } else if ((!m_solo || player == m_solo) && m_clock.isValid()) {
                tick();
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
    loadTrack(int(m_tracks.size()) - 1, path);
    updateAudio();
    updateControls();
}

void VideoComparePanel::loadTrack(int index, const QString &path)
{
    auto &track = m_tracks[index];
    track.path = path;
    const QString title = trackTitle(track.folder, path);
    track.title->setText(title);
    track.title->setToolTip(path);
    track.status->setText(tr("正在加载…"));
    track.status->show();
    m_audioTrack->setItemText(index + 1, title);
    track.player->setSource(QUrl::fromLocalFile(path));
}

void VideoComparePanel::navigate(VideoBrowserPanel &browser, int step)
{
    QStringList destinations;
    QSet<QString> foldersAtBoundary;
    for (const auto &track : std::as_const(m_tracks)) {
        const QString path = isActive(track) ? browser.adjacentVideo(track.folder, track.path, step) : QString{};
        destinations.append(path);
        if (path.isEmpty()) {
            foldersAtBoundary.insert(track.folder);
        }
    }

    bool changed = false;
    const bool resume = m_clock.isValid();
    for (int i = 0; i < m_tracks.size(); ++i) {
        auto &track = m_tracks[i];
        const QString &path = destinations[i];
        if (path.isEmpty() || (!m_solo && foldersAtBoundary.contains(track.folder))) {
            continue;
        }
        if (!changed) {
            pause();
            changed = true;
        }
        const auto other = std::find_if(m_tracks.cbegin(), m_tracks.cend(), [&](const Track &entry) {
            return entry.folder == track.folder && entry.path == path;
        });
        if (m_solo && other != m_tracks.cend()) {
            setSoloTrack(other->player);
            browser.revealVideo(track.folder, path);
            break;
        }
        loadTrack(i, path);
        browser.revealVideo(track.folder, path);
    }
    if (!changed) {
        return;
    }

    seek(0);
    if (resume) {
        if (duration() > 0) {
            startPlayback();
        } else {
            m_playOnLoad = true;
        }
    }
}

void VideoComparePanel::setSoloTrack(QMediaPlayer *player)
{
    const qint64 position = groupPosition();
    m_solo = player;
    for (const auto &track : std::as_const(m_tracks)) {
        if (!isActive(track)) {
            track.player->pause();
        }
    }
    rebuildGrid();
    updateAudio();
    seek(position);
    if (m_clock.isValid()) {
        tick();
    }
}

bool VideoComparePanel::isActive(const Track &track) const
{
    return !m_solo || m_solo == track.player;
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
        if (m_solo == track.player) {
            m_solo = nullptr;
            emit fullScreenRequested();
        }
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
    const int columns = m_solo ? 1 : qMax(1, int(std::ceil(std::sqrt(m_tracks.size()))));
    int cell = 0;
    for (const auto &track : std::as_const(m_tracks)) {
        const bool active = isActive(track);
        track.card->setVisible(active);
        track.soloButton->setText(m_solo == track.player ? tr("返回对比") : tr("单路全屏"));
        if (active) {
            m_grid->addWidget(track.card, cell / columns, cell % columns);
            ++cell;
        }
    }
}

qint64 VideoComparePanel::duration() const
{
    qint64 end = 0;
    for (const auto &track : m_tracks) {
        if (isActive(track) && track.player->error() == QMediaPlayer::NoError) {
            end = qMax(end, track.player->duration());
        }
    }
    return end;
}

qint64 VideoComparePanel::groupPosition() const
{
    return qMin(duration(), m_position + (m_clock.isValid() ? qRound64(m_clock.elapsed() * m_rate) : 0));
}

void VideoComparePanel::pause()
{
    m_position = groupPosition();
    m_clock.invalidate();
    m_timer->stop();
    m_scrubTimer->stop();
    m_resumeAfterScrub = false;
    m_playOnLoad = false;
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
    startPlayback();
}

void VideoComparePanel::startPlayback()
{
    m_playOnLoad = false;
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
        if (isActive(track) && track.player->isSeekable()) {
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
        if (!isActive(track) || player->error() != QMediaPlayer::NoError || player->duration() <= 0) {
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
    m_previous->setEnabled(!m_tracks.isEmpty());
    m_next->setEnabled(!m_tracks.isEmpty());
    m_play->setText(m_clock.isValid() ? tr("暂停") : tr("播放"));
}

void VideoComparePanel::updateAudio()
{
    m_audioTrack->setEnabled(!m_solo);
    for (int i = 0; i < m_tracks.size(); ++i) {
        const auto &track = m_tracks[i];
        const bool audible = m_solo ? track.player == m_solo && m_audioTrack->currentIndex() != 0
                                    : m_audioTrack->currentIndex() == i + 1;
        track.audio->setMuted(!audible);
        track.audio->setVolume(m_volume->value() / 100.0f);
    }
}

void VideoComparePanel::setFullScreenControls(bool fullScreen)
{
    m_fullScreen->setText(fullScreen ? tr("退出全屏") : tr("全屏"));
    if (!fullScreen && m_solo) {
        setSoloTrack(nullptr);
    }
}
