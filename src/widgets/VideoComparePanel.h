#ifndef VIDEOCOMPAREPANEL_H
#define VIDEOCOMPAREPANEL_H

#include <QElapsedTimer>
#include <QList>
#include <QWidget>

class QAudioOutput;
class QComboBox;
class QGridLayout;
class QLabel;
class QMediaPlayer;
class QPushButton;
class QSlider;
class QTimer;
class QToolButton;
class VideoBrowserPanel;
class VideoViewport;

class VideoComparePanel : public QWidget
{
    Q_OBJECT

public:
    explicit VideoComparePanel(QWidget *parent = nullptr);
    void addVideo(const QString &folder, const QString &path);
    void removeFolder(const QString &folder);
    void navigate(VideoBrowserPanel &browser, int step);
    void pause();
    void setFullScreenControls(bool fullScreen);

signals:
    void fullScreenRequested();
    void singleVideoFullScreenRequested();
    void navigationRequested(int step);

private:
    struct Track {
        QString folder;
        QString path;
        QWidget *card;
        QLabel *title;
        QLabel *status;
        VideoViewport *viewport;
        QToolButton *soloButton;
        QMediaPlayer *player;
        QAudioOutput *audio;
    };

    void loadTrack(int index, const QString &path);
    void removeTracks(const QString &folder, const QString &path = {});
    void rebuildGrid();
    void setSoloTrack(QMediaPlayer *player);
    bool isActive(const Track &track) const;
    void updateControls();
    void updateAudio();
    void togglePlayback();
    void startPlayback();
    void seek(qint64 position);
    void tick();
    qint64 groupPosition() const;
    qint64 duration() const;

    QList<Track> m_tracks;
    QGridLayout *m_grid;
    QLabel *m_empty;
    QPushButton *m_play;
    QPushButton *m_fullScreen;
    QPushButton *m_previous;
    QPushButton *m_next;
    QPushButton *m_names;
    QSlider *m_timeline;
    QLabel *m_time;
    QComboBox *m_audioTrack;
    QSlider *m_volume;
    QComboBox *m_speed;
    QComboBox *m_zoom;
    QTimer *m_timer;
    QTimer *m_scrubTimer;
    QMediaPlayer *m_solo = nullptr;
    QElapsedTimer m_clock;
    QElapsedTimer m_lastSync;
    qint64 m_position = 0;
    qreal m_rate = 1.0;
    bool m_resumeAfterScrub = false;
    bool m_playOnLoad = false;
};

#endif
