#ifndef VIDEOBROWSERPANEL_H
#define VIDEOBROWSERPANEL_H

#include <QWidget>

class QLabel;
class QMediaPlayer;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;
class QVideoFrame;

class VideoBrowserPanel : public QWidget
{
    Q_OBJECT

public:
    explicit VideoBrowserPanel(QWidget *parent = nullptr);
    void addFolder(const QString &path);
    void setActive(bool active);

signals:
    void videoSelected(const QString &folder, const QString &path);
    void folderRemoved(const QString &folder);

private:
    void loadNextPoster();
    void finishPoster(const QVideoFrame &frame);
    void removeFolder(QTreeWidgetItem *root);

    QTreeWidget *m_tree;
    QLabel *m_status;
    QMediaPlayer *m_sampler;
    QTimer *m_posterTimer;
    QTimer *m_timeout;
    QTreeWidgetItem *m_poster = nullptr;
    quint64 m_nextScanId = 0;
    bool m_active = false;
};

#endif
