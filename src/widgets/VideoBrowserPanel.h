#ifndef VIDEOBROWSERPANEL_H
#define VIDEOBROWSERPANEL_H

#include <QStringList>
#include <QWidget>

class QHBoxLayout;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QMediaPlayer;
class QScrollArea;
class QTimer;
class QVideoFrame;

class VideoBrowserPanel : public QWidget
{
    Q_OBJECT

public:
    explicit VideoBrowserPanel(QWidget *parent = nullptr);
    void addFolder(const QString &path);
    void setActive(bool active);
    QString adjacentVideo(const QString &folder, const QString &path, int step) const;
    void revealVideo(const QString &folder, const QString &path);

signals:
    void videoSelected(const QString &folder, const QString &path);
    void folderRemoved(const QString &folder);

private:
    struct Column {
        QString folder;
        QWidget *widget;
        QListWidget *list;
        QStringList paths;
    };

    void loadNextPoster();
    void finishPoster(const QVideoFrame &frame);
    void resetSampler();
    void removeFolder(QWidget *column);

    QList<Column> m_columns;
    QScrollArea *m_scroll;
    QHBoxLayout *m_layout;
    QLabel *m_status;
    QMediaPlayer *m_sampler;
    QTimer *m_posterTimer;
    QTimer *m_timeout;
    QListWidgetItem *m_poster = nullptr;
    bool m_active = false;
};

#endif
