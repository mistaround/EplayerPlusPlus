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

class VideoComparePanel : public QWidget
{
    Q_OBJECT

public:
    explicit VideoComparePanel(QWidget *parent = nullptr);
    void addVideo(const QString &folder, const QString &path);
    void removeFolder(const QString &folder);
    void pause();
    void setFullScreenControls(bool fullScreen);

signals:
    void fullScreenRequested();

private:
    struct Track {
        QString folder;
        QString path;
        QWidget *card;
        QMediaPlayer *player;
        QAudioOutput *audio;
    };

    void removeTracks(const QString &folder, const QString &path = {});
    void rebuildGrid();
    void updateControls();
    void updateAudio();
    void togglePlayback();
    void seek(qint64 position);
    void tick();
    qint64 groupPosition() const;
    qint64 duration() const;

    QList<Track> m_tracks;
    QGridLayout *m_grid;
    QLabel *m_empty;
    QPushButton *m_play;
    QPushButton *m_fullScreen;
    QSlider *m_timeline;
    QLabel *m_time;
    QComboBox *m_audioTrack;
    QSlider *m_volume;
    QTimer *m_timer;
    QElapsedTimer m_clock;
    QElapsedTimer m_lastSync;
    qint64 m_position = 0;
};

#endif
