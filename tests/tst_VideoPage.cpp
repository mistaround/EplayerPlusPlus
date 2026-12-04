#include <QtTest>
#include <QAudioOutput>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMediaPlayer>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QSlider>
#include <QTabBar>
#include <QTemporaryDir>
#include <QToolButton>
#include <QLabel>
#include <QListWidget>
#include <QStyleOptionSlider>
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
        auto *play = comparison->findChild<QPushButton *>(QStringLiteral("videoPlayButton"));
        auto *timeline = comparison->findChild<QSlider *>(QStringLiteral("videoTimeline"));
        auto *audio = comparison->findChild<QComboBox *>(QStringLiteral("videoAudioSource"));
        auto *speed = comparison->findChild<QComboBox *>(QStringLiteral("videoPlaybackSpeed"));
        auto *zoom = comparison->findChild<QComboBox *>(QStringLiteral("videoZoom"));
        auto *names = comparison->findChild<QPushButton *>(QStringLiteral("videoNames"));
        auto *previous = comparison->findChild<QPushButton *>(QStringLiteral("previousVideo"));
        auto *next = comparison->findChild<QPushButton *>(QStringLiteral("nextVideo"));
        auto *fullScreen = comparison->findChild<QPushButton *>(QStringLiteral("videoFullScreen"));
        QVERIFY(play && timeline && audio && speed && zoom && names && previous && next && fullScreen);

        emit folders->addToCompareRequested(temp.path());
        QCOMPARE(session->folders(), QStringList{temp.path()});
        tabs->setCurrentIndex(1);
        QVERIFY(comparison->isVisible());
        for (const QString &name : {QStringLiteral("left"), QStringLiteral("right")}) {
            QVERIFY(QDir(temp.path()).mkdir(name));
            const QString folder = QDir(temp.path()).filePath(name);
            for (const QString &clip : {QStringLiteral("01.mp4"), QStringLiteral("02.mp4")}) {
                QVERIFY(QFile::copy(sample, QDir(folder).filePath(clip)));
            }
            emit folders->addToCompareRequested(folder);
        }
        QCOMPARE(session->folders(), QStringList{temp.path()});
        const auto columns = browser->findChildren<QListWidget *>(QStringLiteral("videoFolderList"));
        QCOMPARE(columns.size(), 2);
        QTRY_VERIFY(columns[0]->mapTo(browser, QPoint()).x() < columns[1]->mapTo(browser, QPoint()).x());
        for (auto *column : columns) {
            QTRY_COMPARE(column->count(), 2);
            QTRY_VERIFY(column->item(0)->text().endsWith(QStringLiteral("0:05")));
        }
        for (auto *column : columns) {
            emit column->itemActivated(column->item(0));
        }
        emit columns[0]->itemActivated(columns[0]->item(0));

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

        speed->setCurrentIndex(speed->findData(2.0));
        for (auto *player : players) {
            QCOMPARE(player->playbackRate(), 2.0);
        }
        speed->setCurrentIndex(speed->findData(1.0));

        // Drag the actual handle and keep the button pressed while checking the decoded frames.
        QStyleOptionSlider option;
        option.initFrom(timeline);
        option.orientation = Qt::Horizontal;
        option.minimum = timeline->minimum();
        option.maximum = timeline->maximum();
        option.sliderPosition = timeline->sliderPosition();
        option.sliderValue = timeline->value();
        const QRect handle = timeline->style()->subControlRect(QStyle::CC_Slider, &option, QStyle::SC_SliderHandle, timeline);
        const QPoint grab = handle.center();
        const QPoint target(timeline->width() * 2 / 3, grab.y());
        QTest::mousePress(timeline, Qt::LeftButton, Qt::NoModifier, grab);
        QVERIFY(timeline->isSliderDown());
        QTest::mouseMove(timeline, target);
        QTRY_VERIFY(timeline->sliderPosition() >= 2500);
        const int draggedPosition = timeline->sliderPosition();
        for (auto *player : players) {
            QTRY_COMPARE(player->playbackState(), QMediaPlayer::PausedState);
            QTRY_VERIFY(qAbs(player->position() - draggedPosition) < 250);
        }
        for (auto *video : videos) {
            QTRY_VERIFY(qAbs(video->videoSink()->videoFrame().startTime() / 1000 - draggedPosition) < 350);
        }
        QTest::mouseRelease(timeline, Qt::LeftButton, Qt::NoModifier, target);
        for (auto *player : players) {
            QTRY_COMPARE(player->playbackState(), QMediaPlayer::PlayingState);
        }
        play->click();
        timeline->setValue(1200);
        for (auto *player : players) {
            QTRY_VERIFY(qAbs(player->position() - 1200) < 250);
        }

        const auto titles = comparison->findChildren<QLabel *>(QStringLiteral("videoTitle"));
        QCOMPARE(titles.size(), 2);
        names->click();
        QVERIFY(titles[0]->isHidden());
        names->click();
        QVERIFY(titles[0]->isVisible());
        zoom->setCurrentIndex(zoom->findData(200));
        QTRY_VERIFY(videos[0]->width() > videos[0]->parentWidget()->width());
        zoom->setCurrentIndex(zoom->findData(100));
        QTRY_COMPARE(videos[0]->width(), videos[0]->parentWidget()->width());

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

        fullScreen->click();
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

        const auto solo = comparison->findChildren<QToolButton *>(QStringLiteral("soloVideoButton"));
        QCOMPARE(solo.size(), 2);
        play->click();
        solo[0]->click();
        QTRY_VERIFY(window.isFullScreen());
        QVERIFY(videos[0]->isVisible());
        QVERIFY(!videos[1]->isVisible());
        QTRY_COMPARE(players[1]->playbackState(), QMediaPlayer::PausedState);
        QTRY_COMPARE(players[0]->playbackState(), QMediaPlayer::PlayingState);
        QVERIFY(!players[0]->audioOutput()->isMuted());
        QVERIFY(players[1]->audioOutput()->isMuted());
        solo[0]->click();
        QTRY_VERIFY(!window.isFullScreen());
        QTRY_VERIFY(videos[1]->isVisible());
        QVERIFY(players[0]->audioOutput()->isMuted());
        QVERIFY(!players[1]->audioOutput()->isMuted());
        play->click();

        next->click();
        for (auto *player : players) {
            QTRY_COMPARE(QFileInfo(player->source().toLocalFile()).fileName(), QStringLiteral("02.mp4"));
        }
        next->click();
        QCOMPARE(QFileInfo(players[0]->source().toLocalFile()).fileName(), QStringLiteral("02.mp4"));
        previous->click();
        for (auto *player : players) {
            QTRY_COMPARE(QFileInfo(player->source().toLocalFile()).fileName(), QStringLiteral("01.mp4"));
        }

        const auto removeButtons = comparison->findChildren<QToolButton *>(QStringLiteral("removeVideoButton"));
        QCOMPARE(removeButtons.size(), 2);
        removeButtons.first()->click();
        QTRY_COMPARE(comparison->findChildren<QMediaPlayer *>().size(), 1);
        QCOMPARE(audio->count(), 2);
    }
};

QTEST_MAIN(tst_VideoPage)
#include "tst_VideoPage.moc"
