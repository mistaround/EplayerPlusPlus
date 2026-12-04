#include <QtTest>
#include <QAudioOutput>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QMediaPlayer>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QSlider>
#include <QTabBar>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTreeWidget>
#include <QVideoFrame>
#include <QVideoSink>
#include <QVideoWidget>

#include "app/MainWindow.h"
#include "models/CompareSession.h"
#include "widgets/FolderPanel.h"
#include "widgets/VideoBrowserPanel.h"
#include "widgets/VideoComparePanel.h"

class tst_VideoPage : public QObject
{
    Q_OBJECT

private slots:
    void localVideosCanBeComparedIndependently()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        QCoreApplication::setOrganizationName(QStringLiteral("ImageCompareTests"));
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, temp.path());
        const QString sample = QFINDTESTDATA("fixtures/video-sample.mp4");
        QVERIFY(!sample.isEmpty());

        MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *folders = window.findChild<FolderPanel *>();
        auto *session = window.findChild<CompareSession *>();
        auto *tabs = window.findChild<QTabBar *>(QStringLiteral("compareModeTabs"));
        auto *comparison = window.findChild<VideoComparePanel *>();
        auto *browser = window.findChild<VideoBrowserPanel *>();
        QVERIFY(folders && session && tabs && comparison && browser);
        auto *list = browser->findChild<QTreeWidget *>();
        auto *play = comparison->findChild<QPushButton *>(QStringLiteral("videoPlayButton"));
        auto *timeline = comparison->findChild<QSlider *>(QStringLiteral("videoTimeline"));
        auto *audio = comparison->findChild<QComboBox *>();
        QVERIFY(list && play && timeline && audio);

        emit folders->addToCompareRequested(temp.path());
        QCOMPARE(session->folders(), QStringList{temp.path()});
        tabs->setCurrentIndex(1);
        QVERIFY(comparison->isVisible());
        QVERIFY(QDir(temp.path()).mkdir(QStringLiteral("videos")));
        const QString folder = QDir(temp.path()).filePath(QStringLiteral("videos"));
        for (const QString &name : {QStringLiteral("left.mp4"), QStringLiteral("right.mp4")}) {
            QVERIFY(QFile::copy(sample, QDir(folder).filePath(name)));
        }
        emit folders->addToCompareRequested(folder);
        QCOMPARE(session->folders(), QStringList{temp.path()});
        QCOMPARE(list->topLevelItemCount(), 1);
        auto *root = list->topLevelItem(0);
        QTRY_COMPARE(root->childCount(), 2);
        for (int i = 0; i < 2; ++i) {
            auto *item = root->child(i);
            QTRY_VERIFY(item->text(0).endsWith(QStringLiteral("0:05")));
            emit list->itemActivated(item, 0);
        }
        emit list->itemActivated(root->child(0), 0);

        const auto players = comparison->findChildren<QMediaPlayer *>();
        const auto videos = comparison->findChildren<QVideoWidget *>();
        QCOMPARE(players.size(), 2);
        QCOMPARE(videos.size(), 2);
        for (auto *player : players) {
            QTRY_VERIFY_WITH_TIMEOUT(player->duration() >= 4000, 10000);
            QTRY_VERIFY(player->isSeekable());
        }
        QVERIFY(play->isEnabled());
        play->click();
        for (auto *video : videos) {
            QTRY_VERIFY_WITH_TIMEOUT(video->videoSink()->videoFrame().isValid(), 10000);
        }
        QTRY_VERIFY(timeline->value() >= 200);

        play->click();
        for (auto *player : players) {
            QTRY_COMPARE(player->playbackState(), QMediaPlayer::PausedState);
        }
        timeline->setValue(2300);
        for (auto *player : players) {
            QTRY_VERIFY(qAbs(player->position() - 2300) < 350);
        }

        audio->setCurrentIndex(2);
        QVERIFY(players[0]->audioOutput()->isMuted());
        QVERIFY(!players[1]->audioOutput()->isMuted());
        play->click();
        tabs->setCurrentIndex(0);
        for (auto *player : players) {
            QTRY_COMPARE(player->playbackState(), QMediaPlayer::PausedState);
        }
        const int pausedPosition = timeline->value();
        tabs->setCurrentIndex(1);
        QCOMPARE(timeline->value(), pausedPosition);

        emit comparison->fullScreenRequested();
        QTRY_VERIFY(window.isFullScreen());
        QTRY_COMPARE(window.size(), window.screen()->size());
        QTRY_VERIFY(window.isActiveWindow());
        QTRY_VERIFY(window.focusWidget() &&
                    (window.focusWidget() == comparison || comparison->isAncestorOf(window.focusWidget())));
        QVERIFY(play->isVisible());
        QVERIFY(!browser->isVisible());
        QTest::keyClick(window.focusWidget(), Qt::Key_Escape);
        QTRY_VERIFY(!window.isFullScreen());
        QVERIFY(browser->isVisible());

        const auto removeButtons = comparison->findChildren<QToolButton *>(QStringLiteral("removeVideoButton"));
        QCOMPARE(removeButtons.size(), 2);
        removeButtons.first()->click();
        QTRY_COMPARE(comparison->findChildren<QMediaPlayer *>().size(), 1);
        QCOMPARE(audio->count(), 2);
    }
};

QTEST_MAIN(tst_VideoPage)
#include "tst_VideoPage.moc"
